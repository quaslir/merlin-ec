#include "cmd_core.h"
#include "drivers/spi_slave.h"
#include "drivers/uart_rx.h"
#include "merlin/events.h"
#include "proto/proto_task.h"
#include "system/boot_id.h"
#include "kestrel/time.h"
#include "merlin/bytes.h"
#include "merlin/frame.h"
#include "merlin/status.h"
#include "merlin/version.h"
#include "system/gpio_lines.h"
#include "system/link_state.h"
#include "system/reset_cause.h"
#include <stddef.h>
#include <stdint.h>
#include <string.h>

uint8_t cmd_ping(const mec_frame_t *req, mec_frame_t *resp)
{
    memcpy(resp->payload, req->payload, req->len);
    resp->len = req->len;
    return MEC_STATUS_OK;
}

uint8_t cmd_get_features(const mec_frame_t *req, mec_frame_t *resp)
{
    (void)req;
    mec_put_u64_le(resp->payload + FEAT_OFF_FEATURES,
                   MEC_FEAT_GPIO | MEC_FEAT_IRQ_LINE | MEC_FEAT_GPIO_IRQ | MEC_FEAT_STATS);
    mec_put_u16_le(resp->payload + FEAT_OFF_FRAME_MAX, MEC_FRAME_MAX_LEN);
    mec_put_u16_le(resp->payload + FEAT_OFF_PAYLOAD_MAX, MEC_FRAME_MAX_PAYLOAD);
    resp->payload[FEAT_OFF_GPIO_LINES] = gpio_lines_count();
    resp->payload[FEAT_OFF_ADC_CHANNELS] = 0;
    resp->payload[FEAT_OFF_DAC_CHANNELS] = 0;
    resp->payload[FEAT_OFF_RESERVED] = 0; // reserved

    resp->len = FEAT_RESP_LEN;

    return MEC_STATUS_OK;
}

uint8_t cmd_get_version(const mec_frame_t *req, mec_frame_t *resp)
{
    (void)req;
    memset(resp->payload, 0, VER_RESP_LEN);
    resp->payload[VER_OFF_PROTO_MAJOR] = MEC_PROTO_MAJOR;
    resp->payload[VER_OFF_PROTO_MINOR] = MEC_PROTO_MINOR;
    resp->payload[VER_OFF_IMAGE] = VER_IMAGE_APP;
    resp->payload[VER_OFF_SLOT] = 0;
    resp->payload[VER_OFF_FW_MAJOR] = FW_VERSION_MAJOR;
    resp->payload[VER_OFF_FW_MINOR] = FW_VERSION_MINOR;
    resp->payload[VER_OFF_RESET_CAUSE] = reset_cause_get();

    mec_put_u32_le(resp->payload + VER_OFF_BOOT_ID, boot_id_get());
    mec_put_u16_le(resp->payload + VER_OFF_FW_PATCH, FW_VERSION_PATCH);
    mec_put_u32_le(resp->payload + VER_OFF_UPTIME_MS, kestrel_get_ticks());

    size_t build_id = strlen(FW_BUILD_ID);
    if (build_id > VER_BUILD_ID_LEN) {
        build_id = VER_BUILD_ID_LEN;
    }

    memcpy(resp->payload + VER_OFF_BUILD_ID, FW_BUILD_ID, build_id);
    resp->len = VER_RESP_LEN;

    return MEC_STATUS_OK;
}

uint8_t cmd_hello(const mec_frame_t *req, mec_frame_t *resp)
{
    uint8_t host_major = req->payload[HELLO_REQ_OFF_HOST_MAJOR];

    if (host_major != MEC_PROTO_MAJOR) {
        resp->len = 0;
        return MEC_STATUS_NOT_PERMITTED;
    }

    memset(resp->payload, 0, HELLO_RESP_LEN);
    resp->payload[HELLO_RESP_OFF_PROTO_MAJOR] = MEC_PROTO_MAJOR;
    resp->payload[HELLO_RESP_OFF_PROTO_MINOR] = MEC_PROTO_MINOR;
    mec_put_u32_le(resp->payload + HELLO_RESP_OFF_BOOT_ID, boot_id_get());

    resp->len = HELLO_RESP_LEN;

    link_state_hello_done();

    events_clear(MEC_EVENT_EC_BOOT);

    return MEC_STATUS_OK;
}

uint8_t cmd_get_stats(const mec_frame_t *req, mec_frame_t *resp)
{
    (void)req;
    spi_slave_stats_t spi_stats;
    proto_stats_t proto_stats;
    uart_rx_stats_t uart_stats;

    spi_slave_get_stats(&spi_stats);
    proto_task_get_stats(&proto_stats);
    uart_rx_get_stats(&uart_stats);
    memset(resp->payload, 0, STATS_RESP_LEN);

    mec_put_u32_le(resp->payload + STATS_OFF_RX_FRAMES,
                   spi_stats.rx_frames + proto_stats.rx_frames);
    mec_put_u32_le(resp->payload + STATS_OFF_RX_BAD_CRC,
                   spi_stats.rx_bad_crc + proto_stats.rx_bad_crc);
    mec_put_u32_le(resp->payload + STATS_OFF_RX_BAD_FRAME,
                   spi_stats.rx_bad_frame + proto_stats.rx_bad_frame);
    mec_put_u32_le(resp->payload + STATS_OFF_RX_DROPPED_BUSY, spi_stats.rx_dropped_busy);
    mec_put_u32_le(resp->payload + STATS_OFF_CACHE_REPLAYS, spi_stats.cache_replays);
    mec_put_u32_le(resp->payload + STATS_OFF_UART_RX_OVERRUN, uart_stats.rx_overrun);
    mec_put_u32_le(resp->payload + STATS_OFF_ERRORS, proto_stats.tx_errors);

    resp->len = STATS_RESP_LEN;
    return MEC_STATUS_OK;
}
