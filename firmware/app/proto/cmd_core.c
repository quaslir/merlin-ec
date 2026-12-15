#include "cmd_core.h"
#include "system/boot_id.h"
#include "kestrel/time.h"
#include "merlin/bytes.h"
#include "merlin/frame.h"
#include "merlin/status.h"
#include "merlin/version.h"
#include "system/reset_cause.h"
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define FEAT_OFF_FEATURES     0U
#define FEAT_OFF_FRAME_MAX    8U
#define FEAT_OFF_PAYLOAD_MAX  10U
#define FEAT_OFF_GPIO_LINES   12U
#define FEAT_OFF_ADC_CHANNELS 13U
#define FEAT_OFF_DAC_CHANNELS 14U
#define FEAT_OFF_RESERVED     15U
#define FEAT_RESP_LEN         16U

/* GET_VERSION response layout, protocol.md §12.2 */
#define VER_OFF_PROTO_MAJOR   0U
#define VER_OFF_PROTO_MINOR   1U
#define VER_OFF_IMAGE         2U
#define VER_OFF_SLOT          3U
#define VER_OFF_FW_MAJOR      4U
#define VER_OFF_FW_MINOR      5U
#define VER_OFF_FW_PATCH      6U  /* u16 */
#define VER_OFF_BOOT_ID       8U  /* u32 */
#define VER_OFF_UPTIME_MS     12U /* u32 */
#define VER_OFF_RESET_CAUSE   16U
#define VER_OFF_RESERVED      17U /* 3 bytes */
#define VER_OFF_BUILD_ID      20U
#define VER_BUILD_ID_LEN      24U
#define VER_RESP_LEN          44U

#define VER_IMAGE_BOOTLOADER  0U
#define VER_IMAGE_APP         1U

uint8_t cmd_ping(const mec_frame_t *req, mec_frame_t *resp)
{
    memcpy(resp->payload, req->payload, req->len);
    resp->len = req->len;
    return MEC_STATUS_OK;
}

uint8_t cmd_get_features(const mec_frame_t *req, mec_frame_t *resp)
{
    (void)req;
    mec_put_u64_le(resp->payload + FEAT_OFF_FEATURES, FEAT_OFF_FEATURES);
    mec_put_u16_le(resp->payload + FEAT_OFF_FRAME_MAX, MEC_FRAME_MAX_LEN);
    mec_put_u16_le(resp->payload + FEAT_OFF_PAYLOAD_MAX, MEC_FRAME_MAX_PAYLOAD);
    resp->payload[FEAT_OFF_GPIO_LINES] = 0;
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
