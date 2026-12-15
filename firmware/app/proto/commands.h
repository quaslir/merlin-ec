/* SPDX-License-Identifier: MIT */
/* Command IDs, protocol.md §12.1. Shared by firmware, host tool and driver. */
#ifndef MERLIN_COMMANDS_H
#define MERLIN_COMMANDS_H

/* 0x00 reserved: IDLE placeholder, never a valid request */

/* 0x01-0x0F core */
#define MEC_CMD_GET_VERSION        0x01U
#define MEC_CMD_HELLO              0x02U
#define MEC_CMD_GET_FEATURES       0x03U
#define MEC_CMD_PING               0x04U
#define MEC_CMD_GET_STATS          0x05U

/* 0x10-0x1F GPIO */
#define MEC_CMD_GPIO_GET_INFO      0x10U
#define MEC_CMD_GPIO_SET_CONFIG    0x11U
#define MEC_CMD_GPIO_GET           0x12U
#define MEC_CMD_GPIO_SET           0x13U
#define MEC_CMD_GPIO_IRQ_SET_TYPE  0x14U
#define MEC_CMD_GPIO_IRQ_SET_MASK  0x15U

/* 0x20-0x2F IRQ / events */
#define MEC_CMD_IRQ_STATUS         0x20U
#define MEC_CMD_IRQ_ACK            0x21U
#define MEC_CMD_IRQ_SET_MASK       0x22U
#define MEC_CMD_EVENT_NOTIFY       0x2FU /* EC -> host, UART only */

/* 0x30 WDT, 0x40 ADC, 0x50 DAC, 0x60 FW: added with their stages */
/* 0xF0-0xFF debug, not for production drivers */

#endif /* MERLIN_COMMANDS_H */
