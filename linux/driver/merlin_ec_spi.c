// SPDX-License-Identifier: GPL-2.0-only
#include <linux/crc32.h>
#include <linux/delay.h>
#include <linux/jiffies.h>
#include <linux/string.h>
#include <linux/unaligned.h>
#include "merlin_ec.h"

static int merlin_ec_encode(struct merlin_ec *ec, u8 command, const void *data,
			    size_t len)
{
	if (len > MEC_PAYLOAD_MAX) {
		return -EMSGSIZE;
	}

	ec->tx_buf[MEC_OFF_SOF] = MEC_SOF_REQ;
	ec->tx_buf[MEC_OFF_VER] = MEC_PROTO_MAJOR;
	ec->tx_buf[MEC_OFF_CMD] = command;
	ec->tx_buf[MEC_OFF_SEQ] = ec->seq;
	ec->tx_buf[MEC_OFF_STATUS] = 0;
	ec->tx_buf[MEC_OFF_FLAGS] = 0;
	put_unaligned_le16(len, ec->tx_buf + MEC_OFF_LEN);

	if (len != 0) {
		memcpy(ec->tx_buf + MEC_OFF_PAYLOAD, data, len);
	}

	u32 crc = ~crc32_le(~0, ec->tx_buf, MEC_HDR_LEN + len);
	put_unaligned_le32(crc, ec->tx_buf + MEC_OFF_PAYLOAD + len);
	return MEC_HDR_LEN + len + MEC_CRC_LEN;
}

static int merlin_ec_decode(struct merlin_ec *ec, size_t n)
{
	if (n < MEC_HDR_LEN + MEC_CRC_LEN)
		return -EPROTO;
	u8 sof = ec->rx_buf[MEC_OFF_SOF];
	if (sof != MEC_SOF_RESP)
		return -EPROTO;
	u8 ver = ec->rx_buf[MEC_OFF_VER];
	if (ver != MEC_PROTO_MAJOR)
		return -EPROTO;
	u16 len = get_unaligned_le16(ec->rx_buf + MEC_OFF_LEN);
	if (len > MEC_PAYLOAD_MAX)
		return -EPROTO;
	if (MEC_HDR_LEN + len + MEC_CRC_LEN > n)
		return -EPROTO;
	u32 crc = get_unaligned_le32(ec->rx_buf + MEC_OFF_PAYLOAD + len);
	if (crc != ~crc32_le(~0, ec->rx_buf, MEC_HDR_LEN + len))
		return -EBADMSG;

	return len;
}

int merlin_ec_transact(struct merlin_ec *ec, u8 command, const void *data,
		       size_t len, void *resp, size_t resp_max)
{
	mutex_lock(&ec->lock);
	ec->seq++;
	int ret = merlin_ec_encode(ec, command, data, len);
	if (ret < 0) {
		goto out;
	}
	ret = spi_write(ec->spi, ec->tx_buf, ret);
	if (ret < 0) {
		goto out;
	}

	unsigned long deadline = jiffies + msecs_to_jiffies(MEC_DEADLINE_MS);
	for (;;) {
		usleep_range(200, 400);
		ret = spi_read(ec->spi, ec->rx_buf, MEC_FRAME_MAX);
		if (ret < 0) {
			goto out;
		}
		dev_info(&ec->spi->dev, "rx: %*ph\n", 16, ec->rx_buf);
		ret = merlin_ec_decode(ec, MEC_FRAME_MAX);
		if (ret < 0) {
			goto out;
		}

		if (ec->rx_buf[MEC_OFF_STATUS] != MEC_STATUS_IN_PROGRESS)
			break;

		if (time_after(jiffies, deadline)) {
			ret = -ETIMEDOUT;
			goto out;
		}
	}

	if (ec->rx_buf[MEC_OFF_CMD] != ec->tx_buf[MEC_OFF_CMD]) {
		ret = -EPROTO;
		goto out;
	}
	if (ec->rx_buf[MEC_OFF_SEQ] != ec->tx_buf[MEC_OFF_SEQ]) {
		ret = -EPROTO;
		goto out;
	}

	if (ec->rx_buf[MEC_OFF_STATUS] != MEC_STATUS_OK) {
		ret = -EIO;
		goto out;
	}

	if (ret > resp_max) {
		ret = -EMSGSIZE;
		goto out;
	} else {
		memcpy(resp, ec->rx_buf + MEC_OFF_PAYLOAD, ret);
	}

out:
	mutex_unlock(&ec->lock);
	return ret;
}
