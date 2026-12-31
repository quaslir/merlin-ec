// SPDX-License-Identifier: GPL-2.0-only
#include <linux/module.h>
#include <linux/mod_devicetable.h>
#include <linux/spi/spi.h>
#include <linux/mutex.h>
#include <linux/unaligned.h>
#include <linux/string.h>
#include <linux/crc32.h>
#include <stddef.h>
/* Frame layout, protocol.md §5.1 */
#define MEC_SOF_REQ     0x5A
#define MEC_SOF_RESP    0xA5
#define MEC_PROTO_MAJOR 1
#define MEC_HDR_LEN     8
#define MEC_CRC_LEN     4
#define MEC_FRAME_MAX   256
#define MEC_PAYLOAD_MAX (MEC_FRAME_MAX - MEC_HDR_LEN - MEC_CRC_LEN)

#define MEC_OFF_SOF     0
#define MEC_OFF_VER     1
#define MEC_OFF_CMD     2
#define MEC_OFF_SEQ     3
#define MEC_OFF_STATUS  4
#define MEC_OFF_FLAGS   5
#define MEC_OFF_LEN     6
#define MEC_OFF_PAYLOAD 8

#define MEC_CMD_PING    0x04


struct merlin_ec {
	struct spi_device *spi;
	struct mutex lock;
	u8 seq;
	u8 tx_buf[MEC_FRAME_MAX] ____cacheline_aligned;
	u8 rx_buf[MEC_FRAME_MAX] ____cacheline_aligned;

};


static int merlin_ec_encode(struct merlin_ec* ec, u8 command, const void * data, size_t len) {
if(len > MEC_PAYLOAD_MAX) {
    return -EMSGSIZE;
}

ec->tx_buf[MEC_OFF_SOF] = MEC_SOF_REQ;
ec->tx_buf[MEC_OFF_VER] = MEC_PROTO_MAJOR;
ec->tx_buf[MEC_OFF_CMD] = command;
ec->tx_buf[MEC_OFF_SEQ] = ec->seq;
ec->tx_buf[MEC_OFF_STATUS] = 0;
ec->tx_buf[MEC_OFF_FLAGS] = 0;
put_unaligned_le16(len, ec->tx_buf + MEC_OFF_LEN);

if(len != 0) {
    memcpy(ec->tx_buf + MEC_OFF_PAYLOAD, data, len);
}

 u32 crc = ~crc32_le(~0, ec->tx_buf, MEC_HDR_LEN + len);
 put_unaligned_le32(crc, ec->tx_buf + MEC_OFF_PAYLOAD + len);
    return MEC_HDR_LEN + len + MEC_CRC_LEN;
}


static int merlin_ec_decode(struct merlin_ec* ec, size_t n) {
    if(n < MEC_HDR_LEN + MEC_CRC_LEN) return -EPROTO;
    u8 sof = ec->rx_buf[MEC_OFF_SOF];
    if(sof != MEC_SOF_RESP) return -EPROTO;
    u8 ver = ec->rx_buf[MEC_OFF_VER];
    if(ver != MEC_PROTO_MAJOR) return -EPROTO;
    u16 len = get_unaligned_le16(ec->rx_buf + MEC_OFF_LEN);
    if(len > MEC_PAYLOAD_MAX) return -EPROTO;
    if(MEC_HDR_LEN + len + MEC_CRC_LEN > n) return -EPROTO;
    u32 crc = get_unaligned_le32(ec->rx_buf + MEC_OFF_PAYLOAD + len);
    if(crc != ~crc32_le(~0, ec->rx_buf, MEC_HDR_LEN +  len)) return -EBADMSG;

    return len;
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
	int len = merlin_ec_encode(ec, MEC_CMD_PING, NULL, 0);
	if(len < 0) return len;
	dev_info(&spi->dev, "ping: %*ph\n", len, ec->tx_buf);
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
