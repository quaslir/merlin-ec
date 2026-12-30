// SPDX-License-Identifier: GPL-2.0-only
#include <linux/module.h>
#include <linux/mod_devicetable.h>
#include <linux/spi/spi.h>
#include <linux/mutex.h>
struct merlin_ec {
	struct spi_device *spi;
	struct mutex lock;
	u8 seq;
};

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

	dev_info(&spi->dev, "spi probe\n");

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
