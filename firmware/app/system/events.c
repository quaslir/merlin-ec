#include "merlin/events.h"
#include "board/board.h"
#include "gpio.h"
#include "kestrel/critical.h"
#include <stdint.h>
#include <stdbool.h>

static volatile uint32_t events, event_mask;
static volatile bool irq_active = false;
static volatile bool notify_pending = false;
static void irq_update(void)
{
    bool active = (events & event_mask) != 0;
    if ((events & event_mask) != 0) {
        gpio_put(BOARD_EC_IRQ_PORT, BOARD_EC_IRQ_PIN, 0);
    } else {
        gpio_put(BOARD_EC_IRQ_PORT, BOARD_EC_IRQ_PIN, 1);
    }

    if(active && !irq_active) {
        notify_pending = true;
    }

           irq_active = active;
}

void events_set(uint32_t bits)
{
    bits &= MEC_EVENT_ALL;
    KESTREL_CRITICAL
    {
        events |= bits;
        irq_update();
    }
}

void events_clear(uint32_t bits)
{
    bits &= MEC_EVENT_ALL;
    KESTREL_CRITICAL
    {
        events &= ~bits;
        irq_update();
    }
}

bool events_pending(void)
{
    return (events & event_mask) != 0;
}

void events_init(void)
{
    events = 0;
    event_mask = MEC_EVENT_MASK_BOOT;

    gpio_enable_port(BOARD_EC_IRQ_PORT);

    gpio_put(BOARD_EC_IRQ_PORT, BOARD_EC_IRQ_PIN, 1);
    gpio_set_mode(BOARD_EC_IRQ_PORT, BOARD_EC_IRQ_PIN, GPIO_MODE_OUTPUT);

    events_set(MEC_EVENT_EC_BOOT);
}

void events_get(uint32_t *ev, uint32_t *mask)
{
    KESTREL_CRITICAL
    {
        *ev = events;
        *mask = event_mask;
    }
}

uint32_t events_set_mask(uint32_t mask)
{
    uint32_t stored;
    KESTREL_CRITICAL
    {
        event_mask = mask | MEC_EVENT_UNMASKABLE;
        irq_update();
        stored = event_mask;
    }
    return stored;
}

void events_ack(uint32_t bits)
{
    bits &= MEC_EVENT_ACKABLE;
    events_clear(bits);
}

bool events_take_notify(void) {
    bool notify_pending_prev;
    KESTREL_CRITICAL {
        notify_pending_prev = notify_pending;
        notify_pending = false;
    }

    return notify_pending_prev;
}
