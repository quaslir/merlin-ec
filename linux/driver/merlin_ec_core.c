// SPDX-License-Identifier: GPL-2.0-only
#include <linux/mod_devicetable.h>
#include <linux/module.h>
#include <linux/unaligned.h>
#include <linux/string.h>
#include "merlin_ec.h"

static int merlin_ec_hello(struct merlin_ec *ec)
{
	u8 payload[MEC_HELLO_REQ_LEN];
	payload[0] = MEC_PROTO_MAJOR;
	memset(payload + 1, 0, MEC_HELLO_REQ_LEN - 1);
	u8 response_buffer[MEC_HELLO_RESP_LEN];

	int ret = merlin_ec_request(ec, MEC_CMD_HELLO, payload,
				    MEC_HELLO_REQ_LEN, response_buffer,
				    MEC_HELLO_RESP_LEN);

	if (ret) {
		return ret;
	}

	dev_info(&ec->spi->dev, "protocol %u.%u, boot_id %#010x\n",
		 response_buffer[MEC_HELLO_OFF_MAJOR],
		 response_buffer[MEC_HELLO_OFF_MINOR],
		 get_unaligned_le32(response_buffer + MEC_HELLO_OFF_BOOTID));

	return 0;
}

static int merlin_ec_get_features(struct merlin_ec *ec)
{
	u8 response_buffer[MEC_FEAT_RESP_LEN];
	int ret = merlin_ec_request(ec, MEC_CMD_GET_FEATURES, NULL, 0,
				    response_buffer, MEC_FEAT_RESP_LEN);

	if (ret) {
		return ret;
	}
	u64 features =
		get_unaligned_le64(response_buffer + MEC_FEAT_OFF_FEATURES);
	u8 gpio_lines = response_buffer[MEC_FEAT_OFF_GPIO_LINES];
	if (gpio_lines > MEC_FEAT_MAX_GPIO_LINES) {
		return -EPROTO;
	}
	ec->features = features;
	ec->gpio_lines = gpio_lines;
	dev_info(&ec->spi->dev, "features %#llx, gpio lines %u\n", ec->features,
		 ec->gpio_lines);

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
	mutex_init(&ec->irq_lock);
	spi_set_drvdata(spi, ec);

	ret = merlin_ec_hello(ec);

	if (ret) {
		return dev_err_probe(&spi->dev, ret, "HELLO failed\n");
	}

	ret = merlin_ec_get_features(ec);

	if (ret) {
		return dev_err_probe(&spi->dev, ret, "GET FEATURES failed\n");
	}

	if (ec->features & MEC_FEAT_GPIO) {
		ret = merlin_ec_gpio_init(ec);
		if (ret) {
			return dev_err_probe(&spi->dev, ret,
					     "GPIO init failed\n");
		}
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
static const struct spi_device_id merlin_ec_id[] = { { .name = "merlin-ec" },
						     {} };
MODULE_DEVICE_TABLE(spi, merlin_ec_id);

static struct spi_driver merlin_ec_driver = {
	.driver = { .name = "merlin_ec", .of_match_table = merlin_ec_of_match },
	.probe = merlin_ec_probe,
	.remove = merlin_ec_remove,
	.id_table = merlin_ec_id
};
module_spi_driver(merlin_ec_driver);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Daniil");
MODULE_DESCRIPTION("Merlin embedded controller driver");
