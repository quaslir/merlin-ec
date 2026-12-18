#include "merlin/bytes.h"
#include "merlin/events.h"
#include "merlin/frame.h"
#include "merlin/status.h"
#include "cmd_irq.h"
#include <stdint.h>


static void fill_status(mec_frame_t* resp) {
    uint32_t events, mask;
    events_get(&events, &mask);
    resp->len = IRQ_STATUS_RESP_LEN;
    mec_put_u32_le(resp->payload +  IRQ_STATUS_OFF_EVENTS  , events);
    mec_put_u32_le(resp->payload + IRQ_STATUS_OFF_GPIO, 0);
    mec_put_u32_le(resp->payload + IRQ_STATUS_OFF_MASK, mask);

}


uint8_t cmd_irq_status(const mec_frame_t*req, mec_frame_t* resp) {
    (void) req;
    fill_status(resp);
    return MEC_STATUS_OK;
}

uint8_t cmd_irq_ack(const mec_frame_t*req, mec_frame_t* resp) {
    uint32_t gpio = mec_get_u32_le(req->payload + IRQ_ACK_REQ_OFF_GPIO);
    uint32_t events = mec_get_u32_le(req->payload + IRQ_ACK_REQ_OFF_EVENTS);

    events_ack(events);

    (void) gpio; // Implement later

    fill_status(resp);

    return MEC_STATUS_OK;
}
