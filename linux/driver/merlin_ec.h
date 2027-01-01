/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef MERLIN_EC_H
#define MERLIN_EC_H

#include <linux/cache.h>
#include <linux/mutex.h>
#include <linux/spi/spi.h>
#include <linux/types.h>
#include <linux/bits.h>
#include <linux/gpio/driver.h>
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

#define MEC_CMD_GET_FEATURES 0x03
#define MEC_FEAT_RESP_LEN 16
#define MEC_FEAT_OFF_FEATURES 0 /* u64 LE */
#define MEC_FEAT_OFF_GPIO_LINES 12 /* u8 */

#define MEC_FEAT_GPIO BIT_ULL(0)
#define MEC_FEAT_GPIO_IRQ BIT_ULL(1)
#define MEC_FEAT_IRQ_LINE BIT_ULL(2)
#define MEC_FEAT_STATS BIT_ULL(10)
#define MEC_FEAT_MAX_GPIO_LINES 32

#define MEC_CMD_GPIO_GET 0x12
#define MEC_CMD_GPIO_SET 0x13

#define MEC_GPIO_GET_REQ_LEN 4 /* u32 mask */
#define MEC_GPIO_GET_RESP_LEN 8 /* u32 values, u32 mask */
#define MEC_GPIO_SET_REQ_LEN 8
#define MEC_GPIO_SET_OFF_MASK 0
#define MEC_GPIO_SET_OFF_VALUES 4

#define MEC_CMD_GPIO_GET_INFO 0x10
#define MEC_CMD_GPIO_SET_CONFIG 0x11

#define MEC_GPIO_INFO_REQ_LEN 1 /* u8 line */
#define MEC_GPIO_INFO_RESP_LEN 20
#define MEC_GPIO_INFO_OFF_CONFIG 2

#define MEC_GPIO_CFG_REQ_LEN 3
#define MEC_GPIO_CFG_OFF_LINE 0
#define MEC_GPIO_CFG_OFF_CONFIG 1
#define MEC_GPIO_CFG_OFF_VALUE 2

#define MEC_GPIO_CFG_OUTPUT BIT(0)

#define MEC_CMD_GPIO_IRQ_SET_TYPE 0x14
#define MEC_CMD_GPIO_IRQ_SET_MASK 0x15
#define MEC_CMD_IRQ_STATUS 0x20
#define MEC_CMD_IRQ_ACK 0x21
#define MEC_CMD_IRQ_SET_MASK 0x22

/* GPIO_IRQ_SET_TYPE: u8 line, u8 type; empty response */
#define MEC_GPIO_IRQ_TYPE_REQ_LEN 2
#define MEC_GPIO_IRQ_TYPE_OFF_LINE 0
#define MEC_GPIO_IRQ_TYPE_OFF_TYPE 1

#define MEC_GPIO_IRQ_NONE 0
#define MEC_GPIO_IRQ_RISING 1
#define MEC_GPIO_IRQ_FALLING 2
#define MEC_GPIO_IRQ_BOTH 3

/* GPIO_IRQ_SET_MASK: u32 mask, u32 enable; response u32 enabled */
#define MEC_GPIO_IRQ_MASK_REQ_LEN 8
#define MEC_GPIO_IRQ_MASK_RESP_LEN 4
#define MEC_GPIO_IRQ_MASK_OFF_MASK 0
#define MEC_GPIO_IRQ_MASK_OFF_ENABLE 4

/* IRQ_STATUS: empty request; IRQ_ACK has the same response */
#define MEC_IRQ_STATUS_RESP_LEN 12
#define MEC_IRQ_STATUS_OFF_EVENTS 0
#define MEC_IRQ_STATUS_OFF_GPIO 4
#define MEC_IRQ_STATUS_OFF_EVENT_MASK 8

/* IRQ_ACK: u32 events, u32 gpio */
#define MEC_IRQ_ACK_REQ_LEN 8
#define MEC_IRQ_ACK_OFF_EVENTS 0
#define MEC_IRQ_ACK_OFF_GPIO 4

/* IRQ_SET_MASK: u32 event_mask; response u32 event_mask */
#define MEC_IRQ_SET_MASK_LEN 4

#define MEC_EVENT_EC_BOOT BIT(0)
#define MEC_EVENT_GPIO BIT(1)

struct merlin_ec {
	struct spi_device *spi;
	struct mutex lock;
	u8 seq;
	struct gpio_chip gc;
	u32 irq_enabled;
	u32 irq_type_changed;
	u8 irq_type[MEC_FEAT_MAX_GPIO_LINES];
	struct mutex irq_lock;
	u8 tx_buf[MEC_FRAME_MAX] ____cacheline_aligned;
	u8 rx_buf[MEC_FRAME_MAX] ____cacheline_aligned;
	u64 features;
	u8 gpio_lines;
};

int merlin_ec_transact(struct merlin_ec *ec, u8 command, const void *data,
		       size_t len, void *resp, size_t resp_max);

int merlin_ec_gpio_init(struct merlin_ec *ec);
void merlin_ec_irq_setup(struct merlin_ec *ec);
int merlin_ec_irq_start(struct merlin_ec *ec);
static inline int merlin_ec_request(struct merlin_ec *ec, u8 command,
				    const void *data, size_t len, void *resp,
				    size_t resp_len)
{
	int ret = merlin_ec_transact(ec, command, data, len, resp, resp_len);
	if (ret < 0) {
		return ret;
	}

	return ret == resp_len ? 0 : -EPROTO;
}
#endif
