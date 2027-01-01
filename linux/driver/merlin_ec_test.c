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
struct fake_ec {
	u8 req[MEC_FRAME_MAX];
	struct spi_device *spi;
};

static size_t fake_ec_handle(struct fake_ec *ec, u8 *payload)
{
	switch (ec->req[MEC_OFF_CMD]) {
	case MEC_CMD_HELLO:
		*payload = MEC_PROTO_MAJOR;
		return MEC_HELLO_RESP_LEN;
	case MEC_CMD_GET_FEATURES:
		put_unaligned_le64(MEC_FEAT_GPIO, payload);
		payload[MEC_FEAT_OFF_GPIO_LINES] = 6;
		return MEC_FEAT_RESP_LEN;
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
	struct spi_board_info info = { .modalias = "merlin-ec",
				       .max_speed_hz = 1000000 };
	struct spi_device *spi = spi_new_device(ctlr, &info);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, spi);
	struct fake_ec *fake = spi_controller_get_devdata(ctlr);
	fake->spi = spi;
	return 0;
}

static void merlin_ec_test_exit(struct kunit *test)
{
	if (test->priv) {
		spi_unregister_controller(test->priv);
	}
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

static struct kunit_case merlin_ec_test_cases[] = {
	KUNIT_CASE(merlin_ec_test_driver_registered),
	KUNIT_CASE(merlin_ec_test_probe),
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
