// SPDX-License-Identifier: MIT
#ifndef MERLIN_EVENTS_H
#define MERLIN_EVENTS_H
#include <stdint.h>
#include <stdbool.h>
#include <stdbool.h>
/* Event bits, protocol.md §10.2. IRQ line asserted iff (events & event_mask) != 0. */
#define MEC_EVENT_EC_BOOT        (1U << 0) /* EC application started; cleared by HELLO or IRQ_ACK */
#define MEC_EVENT_GPIO           (1U << 1) /* summary of gpio_pending; auto-clears */
#define MEC_EVENT_ADC_DATA       (1U << 2) /* ADC stream >= threshold; auto-clears */
#define MEC_EVENT_ADC_OVERRUN    (1U << 3) /* ADC block dropped; IRQ_ACK */
#define MEC_EVENT_WDT_PRETIMEOUT (1U << 4) /* watchdog pretimeout; IRQ_ACK */
#define MEC_EVENT_FW_DONE        (1U << 5) /* reserved for async FW ops; IRQ_ACK */
#define MEC_EVENT_ERROR          (1U << 6) /* internal error, see GET_STATS; IRQ_ACK */

#define MEC_EVENT_ALL            0x7FU             /* bits 7..31 reserved */
#define MEC_EVENT_MASK_BOOT      MEC_EVENT_EC_BOOT /* event_mask after EC boot */
#define MEC_EVENT_UNMASKABLE     MEC_EVENT_EC_BOOT /* IRQ_SET_MASK cannot clear it */
/* Cleared only by IRQ_ACK (the others clear themselves) */
#define MEC_EVENT_ACKABLE                                                                       \
    (MEC_EVENT_EC_BOOT | MEC_EVENT_ADC_OVERRUN | MEC_EVENT_WDT_PRETIMEOUT | MEC_EVENT_FW_DONE | \
     MEC_EVENT_ERROR)

void events_set(uint32_t bits);
void events_clear(uint32_t bits);
bool events_pending(void);
void events_init(void);
void events_get(uint32_t *ev, uint32_t *mask);
uint32_t events_set_mask(uint32_t mask);
void events_ack(uint32_t bits);
bool events_take_notify(void);
#endif /* MERLIN_EVENTS_H */
