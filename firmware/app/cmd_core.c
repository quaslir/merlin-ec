#include "cmd_core.h"
#include "merlin/status.h"
#include <stdint.h>
#include <string.h>
uint8_t cmd_ping(const mec_frame_t* req, mec_frame_t* resp) {
memcpy(resp->payload, req->payload, req->len);
resp->len = req->len;
return MEC_STATUS_OK;
}
