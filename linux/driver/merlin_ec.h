/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef MERLIN_EC_H
#define MERLIN_EC_H

#include <linux/cache.h>
#include <linux/mutex.h>
#include <linux/spi/spi.h>
#include <linux/types.h>
/* Frame layout, protocol.md §5.1 */
#define MEC_SOF_REQ 0x5A
#define MEC_SOF_RESP 0xA5
#define MEC_PROTO_MAJOR 1
#define MEC_HDR_LEN 8
#define MEC_CRC_LEN 4
#define MEC_FRAME_MAX 256
#define MEC_PAYLOAD_MAX (MEC_FRAME_MAX - MEC_HDR_LEN - MEC_CRC_LEN)

#define MEC_OFF_SOF 0
#define MEC_OFF_VER 1
#define MEC_OFF_CMD 2
#define MEC_OFF_SEQ 3
#define MEC_OFF_STATUS 4
#define MEC_OFF_FLAGS 5
#define MEC_OFF_LEN 6
#define MEC_OFF_PAYLOAD 8

#define MEC_CMD_PING 0x04

#define MEC_STATUS_OK 0x00
#define MEC_STATUS_IN_PROGRESS 0x01
#define MEC_DEADLINE_MS 100

#define MEC_CMD_HELLO 0x02
#define MEC_HELLO_REQ_LEN 4 /* major, minor, u16 flags */
#define MEC_HELLO_RESP_LEN 8
#define MEC_HELLO_OFF_MAJOR 0
#define MEC_HELLO_OFF_MINOR 1
#define MEC_HELLO_OFF_BOOTID 4 /* u32 LE */

struct merlin_ec {
	struct spi_device *spi;
	struct mutex lock;
	u8 seq;
	u8 tx_buf[MEC_FRAME_MAX] ____cacheline_aligned;
	u8 rx_buf[MEC_FRAME_MAX] ____cacheline_aligned;
};

int merlin_ec_transact(struct merlin_ec *ec, u8 command, const void *data,
		       size_t len, void *resp, size_t resp_max);
#endif
