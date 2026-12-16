#include "link_state.h"
#include "merlin/frame.h"
#include <stdbool.h>
static volatile bool fresh = true;

uint8_t link_state_flags(void) {
    if(fresh) {
        return MEC_FLAG_FRESH;
    }
    return 0;
}
void link_state_hello_done(void) {
    fresh = false;
}
