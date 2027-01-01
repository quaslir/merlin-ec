// SPDX-License-Identifier: GPL-2.0-only

#include <linux/gpio/driver.h>
#include <linux/irq.h>
#include <linux/mutex.h>
#include <linux/unaligned.h>
#include <linux/interrupt.h>
#include "merlin_ec.h"

struct merlin_ec_irq_line {
	struct gpio_chip *gc;
	struct merlin_ec *ec;
	irq_hw_number_t pin_num;
};

static struct merlin_ec_irq_line merlin_ec_irq_line(struct irq_data *d)
{
	struct merlin_ec_irq_line entry;
	entry.gc = irq_data_get_irq_chip_data(d);
	entry.ec = gpiochip_get_data(entry.gc);
	entry.pin_num = irqd_to_hwirq(d);
	return entry;
}

static void merlin_ec_irq_unmask(struct irq_data *d)
{
	struct merlin_ec_irq_line entry = merlin_ec_irq_line(d);
	gpiochip_enable_irq(entry.gc, entry.pin_num);
	entry.ec->irq_enabled |= BIT(entry.pin_num);
}

static void merlin_ec_irq_mask(struct irq_data *d)
{
	struct merlin_ec_irq_line entry = merlin_ec_irq_line(d);
	entry.ec->irq_enabled &= ~BIT(entry.pin_num);
	gpiochip_disable_irq(entry.gc, entry.pin_num);
}

static int merlin_ec_irq_set_type(struct irq_data *d, unsigned int type)
{
	u8 irq_type;
	switch (type) {
	case IRQ_TYPE_EDGE_RISING:
		irq_type = MEC_GPIO_IRQ_RISING;
		break;
	case IRQ_TYPE_EDGE_FALLING:
		irq_type = MEC_GPIO_IRQ_FALLING;
		break;
	case IRQ_TYPE_EDGE_BOTH:
		irq_type = MEC_GPIO_IRQ_BOTH;
		break;
	default:
		return -EINVAL;
	}

	struct merlin_ec_irq_line entry = merlin_ec_irq_line(d);
	entry.ec->irq_type[entry.pin_num] = irq_type;
	entry.ec->irq_type_changed |= BIT(entry.pin_num);

	return 0;
}

static void merlin_ec_irq_bus_lock(struct irq_data *d)
{
	struct merlin_ec_irq_line entry = merlin_ec_irq_line(d);
	mutex_lock(&entry.ec->irq_lock);
}

static void merlin_ec_irq_bus_sync_unlock(struct irq_data *d)
{
	struct merlin_ec_irq_line entry = merlin_ec_irq_line(d);

	for (uint8_t i = 0; i < entry.ec->gpio_lines; i++) {
		if (BIT(i) & entry.ec->irq_type_changed) {
			u8 payload[MEC_GPIO_IRQ_TYPE_REQ_LEN];
			payload[MEC_GPIO_IRQ_TYPE_OFF_LINE] = i;
			payload[MEC_GPIO_IRQ_TYPE_OFF_TYPE] =
				entry.ec->irq_type[i];
			int ret = merlin_ec_request(
				entry.ec, MEC_CMD_GPIO_IRQ_SET_TYPE, payload,
				MEC_GPIO_IRQ_TYPE_REQ_LEN, NULL, 0);
			if (ret) {
				dev_err(&entry.ec->spi->dev,
					"line %u: set irq type failed: %d\n", i,
					ret);
				continue;
			}

			// clear the bit after successfull transaction

			entry.ec->irq_type_changed &= ~BIT(i);
		}
	}

	u8 payload[MEC_GPIO_IRQ_MASK_REQ_LEN];
	u8 response_buffer[MEC_GPIO_IRQ_MASK_RESP_LEN];
	put_unaligned_le32(GENMASK(entry.ec->gpio_lines - 1, 0),
			   payload + MEC_GPIO_IRQ_MASK_OFF_MASK);
	put_unaligned_le32(entry.ec->irq_enabled,
			   payload + MEC_GPIO_IRQ_MASK_OFF_ENABLE);
	int ret = merlin_ec_request(entry.ec, MEC_CMD_GPIO_IRQ_SET_MASK,
				    payload, MEC_GPIO_IRQ_MASK_REQ_LEN,
				    response_buffer,
				    MEC_GPIO_IRQ_MASK_RESP_LEN);
	if (ret) {
		dev_err(&entry.ec->spi->dev, "set irq mask failed: %d\n", ret);
	}
	mutex_unlock(&entry.ec->irq_lock);
}

static irqreturn_t merlin_ec_irq_thread(int irq, void *data)
{
	struct merlin_ec *ec = data;
	u8 response_buffer[MEC_IRQ_STATUS_RESP_LEN];
	int ret = merlin_ec_request(ec, MEC_CMD_IRQ_STATUS, NULL, 0,
				    response_buffer, MEC_IRQ_STATUS_RESP_LEN);

	if (ret) {
		dev_err_ratelimited(&ec->spi->dev,
				    "read irq status failed: %d\n", ret);
		return IRQ_NONE;
	}
	u32 events =
		get_unaligned_le32(response_buffer + MEC_IRQ_STATUS_OFF_EVENTS);
	unsigned long pending =
		get_unaligned_le32(response_buffer + MEC_IRQ_STATUS_OFF_GPIO);
	if (!events) {
		return IRQ_NONE;
	}

	u8 payload[MEC_IRQ_ACK_REQ_LEN];
	put_unaligned_le32(events, payload + MEC_IRQ_ACK_OFF_EVENTS);
	put_unaligned_le32(pending, payload + MEC_IRQ_ACK_OFF_GPIO);
	ret = merlin_ec_request(ec, MEC_CMD_IRQ_ACK, payload,
				MEC_IRQ_ACK_REQ_LEN, response_buffer,
				MEC_IRQ_STATUS_RESP_LEN);

	if (ret) {
		dev_err_ratelimited(&ec->spi->dev, "irq ack failed: %d\n", ret);
	}

	for (uint8_t i = 0; i < ec->gpio_lines; i++) {
		uint32_t bit = BIT(i);
		if (pending & bit) {
			handle_nested_irq(
				irq_find_mapping(ec->gc.irq.domain, i));
		}
	}

	return IRQ_HANDLED;
}

static const struct irq_chip merlin_ec_irq_chip = {
	.name = "merlin-ec",
	.irq_mask = merlin_ec_irq_mask,
	.irq_unmask = merlin_ec_irq_unmask,
	.irq_set_type = merlin_ec_irq_set_type,
	.irq_bus_lock = merlin_ec_irq_bus_lock,
	.irq_bus_sync_unlock = merlin_ec_irq_bus_sync_unlock,
	.flags = IRQCHIP_IMMUTABLE,
	GPIOCHIP_IRQ_RESOURCE_HELPERS
};

void merlin_ec_irq_setup(struct merlin_ec *ec)
{
	struct gpio_irq_chip *girq = &ec->gc.irq;
	gpio_irq_chip_set_chip(girq, &merlin_ec_irq_chip);
	girq->handler = handle_simple_irq;
	girq->default_type = IRQ_TYPE_NONE;
	girq->threaded = true; // handler sleeps
	mutex_init(&ec->irq_lock);
}

int merlin_ec_irq_start(struct merlin_ec *ec)
{
	int ret = devm_request_threaded_irq(
		&ec->spi->dev, ec->spi->irq, NULL, merlin_ec_irq_thread,
		IRQF_ONESHOT, "merlin-ec",
		ec); // register calling handler when signal appears on the bus
	if (ret) {
		return ret;
	}
	u32 events = MEC_EVENT_EC_BOOT | MEC_EVENT_GPIO;
	u8 payload[MEC_IRQ_SET_MASK_LEN];
	u8 response_buffer[MEC_IRQ_SET_MASK_LEN];
	put_unaligned_le32(events, payload);
	ret = merlin_ec_request(ec, MEC_CMD_IRQ_SET_MASK, payload,
				MEC_IRQ_SET_MASK_LEN, response_buffer,
				MEC_IRQ_SET_MASK_LEN);
	if (ret) {
		return ret;
	}
	return 0;
}
