#include "merlin/bytes.h"
#include "merlin/events.h"
#include "merlin/frame.h"
#include "merlin/status.h"
#include "proto/commands.h"
#include "system/gpio_lines.h"
#include "system/link_state.h"
#include "cmd_irq.h"
#include <stdint.h>

static void fill_status(mec_frame_t *resp)
{
    uint32_t events, mask;
    events_get(&events, &mask);
    resp->len = IRQ_STATUS_RESP_LEN;
    mec_put_u32_le(resp->payload + IRQ_STATUS_OFF_EVENTS, events);
    mec_put_u32_le(resp->payload + IRQ_STATUS_OFF_GPIO, gpio_lines_irq_pending());
    mec_put_u32_le(resp->payload + IRQ_STATUS_OFF_MASK, mask);
}

uint8_t cmd_irq_status(const mec_frame_t *req, mec_frame_t *resp)
{
    (void)req;
    fill_status(resp);
    return MEC_STATUS_OK;
}

uint8_t cmd_irq_ack(const mec_frame_t *req, mec_frame_t *resp)
{
    uint32_t gpio = mec_get_u32_le(req->payload + IRQ_ACK_REQ_OFF_GPIO);
    uint32_t events = mec_get_u32_le(req->payload + IRQ_ACK_REQ_OFF_EVENTS);

    events_ack(events);

    gpio_lines_irq_ack(gpio);

    fill_status(resp);

    return MEC_STATUS_OK;
}

uint8_t cmd_irq_set_mask(const mec_frame_t *req, mec_frame_t *resp)
{
    uint32_t mask = mec_get_u32_le(req->payload + IRQ_SET_MASK_REQ_OFF_MASK);

    if (mask & ~MEC_EVENT_ALL) {
        return MEC_STATUS_INVALID_PARAM;
    }

    uint32_t stored = events_set_mask(mask);
    resp->len = IRQ_SET_MASK_RESP_LEN;
    mec_put_u32_le(resp->payload + IRQ_SET_MASK_RESP_OFF_MASK, stored);

    return MEC_STATUS_OK;
}

void irq_build_notify(mec_frame_t *frame) {
    frame->sof = MEC_FRAME_SOF_RESP;
    frame->cmd = MEC_CMD_EVENT_NOTIFY;
    frame->seq = 0;
    frame->status = MEC_STATUS_OK;
    frame->flags = link_state_flags() | MEC_FLAG_ASYNC;
    fill_status(frame);
}
