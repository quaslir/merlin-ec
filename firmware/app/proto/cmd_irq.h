#ifndef CMD_IRQ_MERLIN_H
#define CMD_IRQ_MERLIN_H
#include <stdint.h>
#include "merlin/frame.h"

/* IRQ_STATUS (0x20) response, also IRQ_ACK response. protocol.md §12.4 */
#define IRQ_STATUS_RESP_LEN        12U
#define IRQ_STATUS_OFF_EVENTS      0U /* u32 */
#define IRQ_STATUS_OFF_GPIO        4U /* u32 gpio_pending */
#define IRQ_STATUS_OFF_MASK        8U /* u32 event_mask */

/* IRQ_ACK (0x21) request */
#define IRQ_ACK_REQ_LEN            8U
#define IRQ_ACK_REQ_OFF_EVENTS     0U /* u32, write-1-to-clear */
#define IRQ_ACK_REQ_OFF_GPIO       4U /* u32, write-1-to-clear */

/* IRQ_SET_MASK (0x22) */
#define IRQ_SET_MASK_REQ_LEN       4U
#define IRQ_SET_MASK_REQ_OFF_MASK  0U /* u32 */
#define IRQ_SET_MASK_RESP_LEN      4U
#define IRQ_SET_MASK_RESP_OFF_MASK 0U /* u32, as stored */

uint8_t cmd_irq_status(const mec_frame_t *req, mec_frame_t *resp);
uint8_t cmd_irq_ack(const mec_frame_t *req, mec_frame_t *resp);
uint8_t cmd_irq_set_mask(const mec_frame_t *req, mec_frame_t *resp);
void irq_build_notify(mec_frame_t *frame);
#endif
