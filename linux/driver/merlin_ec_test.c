// SPDX-License-Identifier: GPL-2.0-only
/* KUnit tests, run with tools/kunit.sh */
#include <kunit/test.h>
#include <linux/device/driver.h>
#include <linux/spi/spi.h>
#include <linux/unaligned.h>
#include "merlin_ec.h"
#include <linux/string.h>
#include <linux/crc32.h>
#include <kunit/device.h>
#include <linux/completion.h>
#include <linux/interrupt.h>
#include <linux/irq.h>
#include <linux/irq_sim.h>
#include <linux/irqdomain.h>
struct fake_ec {
	u8 req[MEC_FRAME_MAX];
	struct spi_device *spi;
	struct irq_domain *irq_domain;
	int irq; /* the fake IRQ wire */
	u32 irq_enabled; /* bit n: EC watches line n */
	u32 pending; /* bit n: line n fired */
	u32 event_mask;
	u8 irq_type[MEC_FEAT_MAX_GPIO_LINES];
	u32 outputs;
	u32 levels;
};

static size_t fake_ec_handle(struct fake_ec *ec, u8 *payload)
{
	const u8 *data = ec->req + MEC_OFF_PAYLOAD;
	u32 mask;
	switch (ec->req[MEC_OFF_CMD]) {
	case MEC_CMD_HELLO:
		*payload = MEC_PROTO_MAJOR;
		return MEC_HELLO_RESP_LEN;
	case MEC_CMD_GET_FEATURES:
		put_unaligned_le64(MEC_FEAT_GPIO | MEC_FEAT_GPIO_IRQ, payload);
		payload[MEC_FEAT_OFF_GPIO_LINES] = 6;
		return MEC_FEAT_RESP_LEN;
	case MEC_CMD_GPIO_SET_CONFIG:
		mask = BIT(data[MEC_GPIO_CFG_OFF_LINE]);
		if (data[MEC_GPIO_CFG_OFF_CONFIG] & MEC_GPIO_CFG_OUTPUT) {
			ec->outputs |= mask;
			ec->levels &= ~mask;
			if (data[MEC_GPIO_CFG_OFF_VALUE])
				ec->levels |= mask;
		} else {
			ec->outputs &= ~mask;
		}
		return 0;
	case MEC_CMD_GPIO_GET_INFO:
		payload[0] = data[0];
		if (ec->outputs & BIT(data[0]))
			payload[MEC_GPIO_INFO_OFF_CONFIG] = MEC_GPIO_CFG_OUTPUT;
		return MEC_GPIO_INFO_RESP_LEN;
	case MEC_CMD_GPIO_GET:
		mask = get_unaligned_le32(data);
		put_unaligned_le32(ec->levels & mask, payload);
		put_unaligned_le32(mask, payload + 4);
		return MEC_GPIO_GET_RESP_LEN;
	case MEC_CMD_GPIO_SET:
		mask = get_unaligned_le32(data + MEC_GPIO_SET_OFF_MASK);
		ec->levels &= ~mask;
		ec->levels |= mask & get_unaligned_le32(
					     data + MEC_GPIO_SET_OFF_VALUES);
		return 0;
	case MEC_CMD_GPIO_IRQ_SET_TYPE:
		ec->irq_type[data[MEC_GPIO_IRQ_TYPE_OFF_LINE]] =
			data[MEC_GPIO_IRQ_TYPE_OFF_TYPE];
		return 0;
	case MEC_CMD_GPIO_IRQ_SET_MASK:
		mask = get_unaligned_le32(data + MEC_GPIO_IRQ_MASK_OFF_MASK);
		ec->irq_enabled &= ~mask;
		ec->irq_enabled |=
			mask &
			get_unaligned_le32(data + MEC_GPIO_IRQ_MASK_OFF_ENABLE);
		put_unaligned_le32(ec->irq_enabled, payload);
		return MEC_GPIO_IRQ_MASK_RESP_LEN;
	case MEC_CMD_IRQ_SET_MASK:
		ec->event_mask = get_unaligned_le32(data);
		put_unaligned_le32(ec->event_mask, payload);
		return MEC_IRQ_SET_MASK_LEN;
	case MEC_CMD_IRQ_ACK:
		ec->pending &= ~get_unaligned_le32(data + MEC_IRQ_ACK_OFF_GPIO);
		fallthrough;
	case MEC_CMD_IRQ_STATUS:
		put_unaligned_le32(ec->pending ? MEC_EVENT_GPIO : 0,
				   payload + MEC_IRQ_STATUS_OFF_EVENTS);
		put_unaligned_le32(ec->pending,
				   payload + MEC_IRQ_STATUS_OFF_GPIO);
		put_unaligned_le32(ec->event_mask,
				   payload + MEC_IRQ_STATUS_OFF_EVENT_MASK);
		return MEC_IRQ_STATUS_RESP_LEN;
	default:
		return 0;
	}
}

static int fake_ec_transfer_one(struct spi_controller *ctlr,
				struct spi_device *spi,
				struct spi_transfer *xfer)
{
	struct fake_ec *ec = spi_controller_get_devdata(ctlr);
	if (xfer->tx_buf) {
		memcpy(ec->req, xfer->tx_buf, xfer->len);
	}
	if (xfer->rx_buf) {
		u8 *rx = xfer->rx_buf;
		memset(rx, 0, xfer->len);
		int len = fake_ec_handle(ec, rx + MEC_OFF_PAYLOAD);
		rx[MEC_OFF_SOF] = MEC_SOF_RESP;
		rx[MEC_OFF_VER] = MEC_PROTO_MAJOR;
		rx[MEC_OFF_CMD] = ec->req[MEC_OFF_CMD];
		rx[MEC_OFF_SEQ] = ec->req[MEC_OFF_SEQ];

		put_unaligned_le16(len, rx + MEC_OFF_LEN);
		u32 crc = ~crc32_le(~0, rx, MEC_HDR_LEN + len);
		put_unaligned_le32(crc, rx + MEC_OFF_PAYLOAD + len);
	}

	return 0;
}

static int merlin_ec_test_init(struct kunit *test)
{
	struct device *dev = kunit_device_register(test, "fake-ec");
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, dev);
	struct spi_controller *ctlr =
		spi_alloc_host(dev, sizeof(struct fake_ec));
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, ctlr);
	ctlr->bus_num = -1;
	ctlr->num_chipselect = 1;
	ctlr->transfer_one = fake_ec_transfer_one;
	KUNIT_ASSERT_EQ(test, spi_register_controller(ctlr), 0);
	test->priv = ctlr;
	struct fake_ec *fake = spi_controller_get_devdata(ctlr);

	fake->irq_domain = irq_domain_create_sim(NULL, 1);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, fake->irq_domain);
	fake->irq = irq_create_mapping(fake->irq_domain, 0);
	KUNIT_ASSERT_GT(test, fake->irq, 0);

	struct spi_board_info info = { .modalias = "merlin-ec",
				       .max_speed_hz = 1000000,
				       .irq = fake->irq };
	struct spi_device *spi = spi_new_device(ctlr, &info);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, spi);
	fake->spi = spi;
	return 0;
}

static void merlin_ec_test_exit(struct kunit *test)
{
	if (!test->priv)
		return;

	struct fake_ec *fake = spi_controller_get_devdata(test->priv);
	struct irq_domain *irq_domain = fake->irq_domain;
	int irq = fake->irq;

	/* Removes the driver and frees fake, so the wire goes last. */
	spi_unregister_controller(test->priv);
	if (irq > 0)
		irq_dispose_mapping(irq);
	if (!IS_ERR_OR_NULL(irq_domain))
		irq_domain_remove_sim(irq_domain);
}

/* Example: the driver is built into the test kernel and registered. */
static void merlin_ec_test_driver_registered(struct kunit *test)
{
	KUNIT_EXPECT_NOT_NULL(test, driver_find("merlin_ec", &spi_bus_type));
}

static void merlin_ec_test_probe(struct kunit *test)
{
	struct spi_controller *ctlr = test->priv;
	struct fake_ec *fake = spi_controller_get_devdata(ctlr);

	KUNIT_ASSERT_NOT_NULL(test, fake->spi->dev.driver);

	struct merlin_ec *ec = spi_get_drvdata(fake->spi);

	KUNIT_EXPECT_EQ(test, ec->gpio_lines, 6);
	KUNIT_EXPECT_EQ(test, ec->gc.ngpio, 6);
}

static void merlin_ec_test_gpio_output(struct kunit *test)
{
	struct spi_controller *ctlr = test->priv;
	struct fake_ec *fake = spi_controller_get_devdata(ctlr);

	KUNIT_ASSERT_NOT_NULL(test, fake->spi->dev.driver);

	struct merlin_ec *ec = spi_get_drvdata(fake->spi);

	KUNIT_EXPECT_EQ(test, ec->gc.direction_output(&ec->gc, 0, 1), 0);
	KUNIT_EXPECT_EQ(test, fake->outputs, BIT(0));
	KUNIT_EXPECT_EQ(test, fake->levels, BIT(0));
	KUNIT_EXPECT_EQ(test, ec->gc.get_direction(&ec->gc, 0),
			GPIO_LINE_DIRECTION_OUT);
}

static void merlin_ec_test_gpio_set(struct kunit *test)
{
	struct spi_controller *ctlr = test->priv;
	struct fake_ec *fake = spi_controller_get_devdata(ctlr);

	KUNIT_ASSERT_NOT_NULL(test, fake->spi->dev.driver);

	struct merlin_ec *ec = spi_get_drvdata(fake->spi);

	fake->levels = BIT(3);
	KUNIT_EXPECT_EQ(test, ec->gc.set(&ec->gc, 2, 1), 0);
	KUNIT_EXPECT_EQ(test, fake->levels, BIT(2) | BIT(3));
}

static void merlin_ec_test_gpio_get(struct kunit *test)
{
	struct spi_controller *ctlr = test->priv;
	struct fake_ec *fake = spi_controller_get_devdata(ctlr);

	KUNIT_ASSERT_NOT_NULL(test, fake->spi->dev.driver);

	struct merlin_ec *ec = spi_get_drvdata(fake->spi);

	fake->levels = BIT(5);
	KUNIT_EXPECT_EQ(test, ec->gc.get(&ec->gc, 5), 1);
	KUNIT_EXPECT_EQ(test, ec->gc.get(&ec->gc, 4), 0);
}

struct button {
	struct completion pressed;
	int count;
};

static irqreturn_t button_handler(int irq, void *data)
{
	struct button *button = data;

	button->count++;
	complete(&button->pressed);
	return IRQ_HANDLED;
}

static void merlin_ec_test_gpio_irq(struct kunit *test)
{
	struct spi_controller *ctlr = test->priv;
	struct fake_ec *fake = spi_controller_get_devdata(ctlr);

	KUNIT_ASSERT_NOT_NULL(test, fake->spi->dev.driver);

	struct merlin_ec *ec = spi_get_drvdata(fake->spi);
	struct button button = { .count = 0 };

	init_completion(&button.pressed);
	KUNIT_EXPECT_EQ(test, fake->event_mask,
			MEC_EVENT_EC_BOOT | MEC_EVENT_GPIO);

	/* Like gpiomon: wait for a falling edge on line 1. */
	int irq = ec->gc.to_irq(&ec->gc, 1);

	KUNIT_ASSERT_GT(test, irq, 0);
	KUNIT_ASSERT_EQ(test,
			request_threaded_irq(irq, NULL, button_handler,
					     IRQF_TRIGGER_FALLING |
						     IRQF_ONESHOT,
					     "button", &button),
			0);
	KUNIT_EXPECT_EQ(test, fake->irq_type[1], MEC_GPIO_IRQ_FALLING);
	KUNIT_EXPECT_EQ(test, fake->irq_enabled, BIT(1));

	/* Press the button: the EC sets the pending bit and pulls the wire. */
	fake->pending = BIT(1);
	irq_set_irqchip_state(fake->irq, IRQCHIP_STATE_PENDING, true);
	KUNIT_EXPECT_GT(test, wait_for_completion_timeout(&button.pressed, HZ),
			0);
	synchronize_irq(fake->irq);

	KUNIT_EXPECT_EQ(test, button.count, 1);
	KUNIT_EXPECT_EQ(test, fake->pending, 0);

	free_irq(irq, &button);
	KUNIT_EXPECT_EQ(test, fake->irq_enabled, 0);
}

static struct kunit_case merlin_ec_test_cases[] = {
	KUNIT_CASE(merlin_ec_test_driver_registered),
	KUNIT_CASE(merlin_ec_test_probe),
	KUNIT_CASE(merlin_ec_test_gpio_output),
	KUNIT_CASE(merlin_ec_test_gpio_set),
	KUNIT_CASE(merlin_ec_test_gpio_get),
	KUNIT_CASE(merlin_ec_test_gpio_irq),
	{}
};

static struct kunit_suite merlin_ec_test_suite = {
	.name = "merlin_ec",
	.test_cases = merlin_ec_test_cases,
	.init = merlin_ec_test_init,
	.exit = merlin_ec_test_exit
};
kunit_test_suite(merlin_ec_test_suite);

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("KUnit tests for the Merlin embedded controller driver");
