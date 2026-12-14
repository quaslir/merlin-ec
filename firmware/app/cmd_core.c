#include "cmd_core.h"
#include "merlin/bytes.h"
#include "merlin/frame.h"
#include "merlin/status.h"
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


uint8_t cmd_ping(const mec_frame_t* req, mec_frame_t* resp) {

memcpy(resp->payload, req->payload, req->len);
resp->len = req->len;
return MEC_STATUS_OK;
}

uint8_t cmd_get_features(const mec_frame_t* req, mec_frame_t* resp) {
(void) req;
mec_put_u64_le(resp->payload, FEAT_OFF_FEATURES);
mec_put_u16_le(resp->payload + FEAT_OFF_FRAME_MAX, MEC_FRAME_MAX_LEN);
mec_put_u16_le(resp->payload + FEAT_OFF_PAYLOAD_MAX, MEC_FRAME_MAX_PAYLOAD);
resp->payload[FEAT_OFF_GPIO_LINES] = 0;
resp->payload[FEAT_OFF_ADC_CHANNELS] = 0;
resp->payload[FEAT_OFF_DAC_CHANNELS] = 0;
resp->payload[FEAT_OFF_RESERVED] = 0; // reserved

resp->len = FEAT_RESP_LEN;

return MEC_STATUS_OK;

}
