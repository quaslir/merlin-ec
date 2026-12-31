// SPDX-License-Identifier: GPL-2.0-only
#include <linux/mod_devicetable.h>
#include <linux/module.h>
#include <linux/unaligned.h>
#include <linux/string.h>
#include "merlin_ec.h"

int merlin_ec_hello(struct merlin_ec *ec)
{
	u8 payload[MEC_HELLO_REQ_LEN];
	payload[0] = MEC_PROTO_MAJOR;
	memset(payload + 1, 0, MEC_HELLO_REQ_LEN - 1);
	u8 response_buffer[MEC_HELLO_RESP_LEN];
	int ret = merlin_ec_transact(ec, MEC_CMD_HELLO, payload,
				     MEC_HELLO_REQ_LEN, response_buffer,
				     MEC_HELLO_RESP_LEN);
	if (ret < 0) {
		return ret;
	}
	if (ret != MEC_HELLO_RESP_LEN) {
		return -EPROTO;
	}
	dev_info(&ec->spi->dev, "protocol %u.%u, boot_id %#010x\n",
		 response_buffer[MEC_HELLO_OFF_MAJOR],
		 response_buffer[MEC_HELLO_OFF_MINOR],
		 get_unaligned_le32(response_buffer + MEC_HELLO_OFF_BOOTID));

	return 0;
}

static int merlin_ec_probe(struct spi_device *spi)
{
	spi->mode = SPI_MODE_0;
	spi->bits_per_word = 8;
	int ret = spi_setup(spi);
	if (ret != 0) {
		return dev_err_probe(&spi->dev, ret, "spi setup failed\n");
	}
	struct merlin_ec *ec = devm_kzalloc(&spi->dev, sizeof(*ec), GFP_KERNEL);
	if (!ec) {
		return -ENOMEM;
	}
	ec->spi = spi;
	mutex_init(&ec->lock);
	spi_set_drvdata(spi, ec);
	ret = merlin_ec_hello(ec);
	if (ret) {
		return dev_err_probe(&spi->dev, ret, "HELLO failed\n");
	}
	return 0;
}

static void merlin_ec_remove(struct spi_device *spi)
{
	dev_info(&spi->dev, "spi remove\n");
}
static const struct of_device_id merlin_ec_of_match[] = {
	{ .compatible = "quaslir,merlin-ec" },
	{}
};

MODULE_DEVICE_TABLE(of, merlin_ec_of_match);
static struct spi_driver merlin_ec_driver = {
	.driver = { .name = "merlin_ec", .of_match_table = merlin_ec_of_match },
	.probe = merlin_ec_probe,
	.remove = merlin_ec_remove
};
module_spi_driver(merlin_ec_driver);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Daniil");
MODULE_DESCRIPTION("Merlin embedded controller driver");
