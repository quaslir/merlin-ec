#include "proto_task.h"
#include "dispatch.h"
#include "kestrel/task.h"
#include "merlin/events.h"
#include "merlin/frame.h"
#include "proto/cmd_irq.h"
#include "uart.h"
#include "drivers/uart_rx.h"
#include "drivers/spi_slave.h"
#include "merlin/cobs.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

static uint8_t rx_acc[MEC_COBS_MAX_ENC(MEC_FRAME_MAX_LEN)];
static uint8_t raw[MEC_FRAME_MAX_LEN];
static mec_frame_t req, resp;
static uint8_t tx_raw[MEC_FRAME_MAX_LEN];
static uint8_t tx_enc[MEC_COBS_MAX_ENC(MEC_FRAME_MAX_LEN)];
static uint32_t bad_cobs = 0;
static uint32_t bad_frame = 0;
static uint32_t bad_crc = 0;
static uint32_t frames_ok = 0;
static uint32_t tx_err = 0;
static size_t rx_len = 0;
static bool rx_discard = false;
static size_t too_long = 0;

static void send_frame(const mec_frame_t *frame)
{
    int n = mec_frame_encode(frame, tx_raw, sizeof(tx_raw));
    if (n < 0) {
        tx_err++;
        return;
    }
    int m = mec_cobs_encode(tx_raw, (size_t)n, tx_enc, sizeof(tx_enc));

    if (m < 0) {
        tx_err++;
        return;
    }

    for (int i = 0; i < m; i++) {
        uart_putc(tx_enc[i]);
    }

    uart_putc((char)0x0);
}

static void handle_frame(const uint8_t *buf, size_t len)
{
    int r = mec_cobs_decode(buf, len, raw, sizeof(raw));
    if (r < 0) {
        bad_cobs++;
        return;
    }
    r = mec_frame_decode(raw, r, MEC_FRAME_SOF_REQ, &req);

    if (r != MEC_FRAME_OK) {
        switch (r) {
        case MEC_FRAME_ERR_CRC:
            bad_crc++;
            break;
        default:
            bad_frame++;
            break;
        }
        return;
    }

    frames_ok++;
    mec_dispatch(&req, &resp);

    send_frame(&resp);
}

void proto_task(void *arg)
{
    (void)arg;
    uint8_t chunk[64];
    for (;;) {
        uart_rx_wait(1);
        size_t n = uart_rx_read(chunk, sizeof(chunk));

        for (size_t i = 0; i < n; i++) {
            uint8_t byte = chunk[i];

            if (byte == 0x00) {
                if (!rx_discard && rx_len > 0) {
                    handle_frame(rx_acc, rx_len);
                }
                rx_len = 0;
                rx_discard = false;
            } else if (rx_discard) {
                continue;
            } else if (rx_len == sizeof(rx_acc)) {
                too_long++;
                rx_discard = true;
                rx_len = 0;
            } else {
                rx_acc[rx_len++] = byte;
            }
        }

        if (spi_slave_take_request(&req)) {
            mec_dispatch(&req, &resp);
            spi_slave_respond(&resp);
        }
        if(events_take_notify()) {
            irq_build_notify(&resp);
            send_frame(&resp);
        }
    }
}

void proto_task_get_stats(proto_stats_t *stats)
{
    stats->rx_bad_crc = bad_crc;
    stats->rx_frames = frames_ok;
    stats->rx_bad_frame = bad_frame + bad_cobs + too_long;
    stats->tx_errors = tx_err;
}
