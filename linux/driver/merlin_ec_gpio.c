// SPDX-License-Identifier: GPL-2.0-only
#include "merlin_ec.h"
#include <linux/module.h>
#include <linux/unaligned.h>
static int merlin_ec_gpio_get(struct gpio_chip *gc, unsigned int offset)
{
	struct merlin_ec *ec = gpiochip_get_data(gc);
	u8 payload[MEC_GPIO_GET_REQ_LEN];
	u8 response_buffer[MEC_GPIO_GET_RESP_LEN];

	put_unaligned_le32(BIT(offset), payload);

	int ret = merlin_ec_request(ec, MEC_CMD_GPIO_GET, payload,
				    MEC_GPIO_GET_REQ_LEN, response_buffer,
				    MEC_GPIO_GET_RESP_LEN);

	if (ret) {
		return ret;
	}

	u32 values = get_unaligned_le32(response_buffer);

	return !!(values & BIT(offset));
}

static int merlin_ec_gpio_set(struct gpio_chip *gc, unsigned int offset,
			      int value)
{
	struct merlin_ec *ec = gpiochip_get_data(gc);
	u8 payload[MEC_GPIO_SET_REQ_LEN];
	put_unaligned_le32(BIT(offset), payload + MEC_GPIO_SET_OFF_MASK);
	put_unaligned_le32(value != 0 ? BIT(offset) : 0,
			   payload + MEC_GPIO_SET_OFF_VALUES);
	return merlin_ec_transact(ec, MEC_CMD_GPIO_SET, payload,
				  MEC_GPIO_SET_REQ_LEN, NULL, 0);
}

static int merlin_ec_gpio_get_direction(struct gpio_chip *gc,
					unsigned int offset)
{
	struct merlin_ec *ec = gpiochip_get_data(gc);
	u8 payload = offset;
	u8 response_buffer[MEC_GPIO_INFO_RESP_LEN];

	int ret = merlin_ec_request(ec, MEC_CMD_GPIO_GET_INFO, &payload,
				    sizeof(payload), response_buffer,
				    MEC_GPIO_INFO_RESP_LEN);
	if (ret) {
		return ret;
	}

	u8 gpio_info = response_buffer[MEC_GPIO_INFO_OFF_CONFIG];

	return gpio_info & MEC_GPIO_CFG_OUTPUT ? GPIO_LINE_DIRECTION_OUT :
						 GPIO_LINE_DIRECTION_IN;
}

static int merlin_ec_gpio_direction_input(struct gpio_chip *gc,
					  unsigned int offset)
{
	struct merlin_ec *ec = gpiochip_get_data(gc);
	u8 payload[MEC_GPIO_CFG_REQ_LEN];
	payload[0] = offset;
	payload[1] = 0;
	payload[2] = 0;

	int ret = merlin_ec_request(ec, MEC_CMD_GPIO_SET_CONFIG, payload,
				    MEC_GPIO_CFG_REQ_LEN, NULL, 0);

	return ret;
}

static int merlin_ec_gpio_direction_output(struct gpio_chip *gc,
					   unsigned int offset, int value)
{
	struct merlin_ec *ec = gpiochip_get_data(gc);

	u8 payload[MEC_GPIO_CFG_REQ_LEN];
	payload[0] = offset;
	payload[1] = MEC_GPIO_CFG_OUTPUT;
	payload[2] = !!value;

	int ret = merlin_ec_request(ec, MEC_CMD_GPIO_SET_CONFIG, payload,
				    MEC_GPIO_CFG_REQ_LEN, NULL, 0);

	return ret;
}

int merlin_ec_gpio_init(struct merlin_ec *ec)
{
	ec->gc.label = "merlin-ec";
	ec->gc.parent = &ec->spi->dev;
	ec->gc.owner = THIS_MODULE;
	ec->gc.base = -1;
	ec->gc.ngpio = ec->gpio_lines;
	ec->gc.can_sleep = true;
	ec->gc.get = merlin_ec_gpio_get;
	ec->gc.set = merlin_ec_gpio_set;
	ec->gc.get_direction = merlin_ec_gpio_get_direction;
	ec->gc.direction_input = merlin_ec_gpio_direction_input;
	ec->gc.direction_output = merlin_ec_gpio_direction_output;

	bool irqs = ec->spi->irq > 0 && ec->features & MEC_FEAT_GPIO_IRQ;

	if (irqs) {
		merlin_ec_irq_setup(ec);
	}

	int ret = devm_gpiochip_add_data(&ec->spi->dev, &ec->gc, ec);

	if (ret) {
		return ret;
	}

	return irqs ? merlin_ec_irq_start(ec) : 0;
}
