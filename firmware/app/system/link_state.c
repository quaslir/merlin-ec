#include "link_state.h"
#include "merlin/frame.h"
#include "merlin/events.h"
#include <stdbool.h>
#include <stdint.h>
static volatile bool fresh = true;

uint8_t link_state_flags(void)
{
    uint8_t flags = 0;

    if (fresh) {
        flags |= MEC_FLAG_FRESH;
    }
    if (events_pending()) {
        flags |= MEC_FLAG_EVT;
    }

    return flags;
}
void link_state_hello_done(void)
{
    fresh = false;
}
