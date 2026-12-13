#include "proto_task.h"
#include "kestrel/task.h"
#include "merlin/frame.h"
#include "uart_rx.h"
#include "merlin/cobs.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

static uint8_t rx_acc[MEC_COBS_MAX_ENC(MEC_FRAME_MAX_LEN)];
static size_t rx_len = 0;
static bool rx_discard = false;
static size_t too_long = 0;
static void handle_frame(const uint8_t * buf, size_t len) {
(void) buf;
(void) len;
}


void proto_task(void * arg) {
    uint8_t chunk[64];
    for(;;) {
        uart_rx_wait(KESTREL_WAIT_FOREVER);
        size_t n = uart_rx_read(chunk, sizeof(chunk));

        for(size_t i = 0; i < n; i++) {
            uint8_t byte = chunk[i];

            if(byte == 0x00) {
                if(!rx_discard && rx_len > 0) {
                    handle_frame(rx_acc, rx_len);
                }
                rx_len = 0;
                rx_discard = false;
            }
                 else if(rx_discard) {
                    continue;
                }
                else if(rx_len == sizeof(rx_acc)) {
                    too_long++;
                    rx_discard = true;
                    rx_len = 0;
                } else {
                    rx_acc[rx_len++] = byte;
                 }

        }
    }
}
