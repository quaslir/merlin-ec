#include "dispatch.h"
#include "commands.h"
#include "cmd_core.h"
#include "merlin/frame.h"
#include "merlin/status.h"
#include "proto/cmd_gpio.h"
#include "proto/cmd_irq.h"
#include "system/link_state.h"
#include <stdint.h>
#include <stddef.h>
static const mec_cmd_entry_t cmd_table[] = {
    { .cmd = MEC_CMD_PING, .min_len = 0, .max_len = MEC_FRAME_MAX_PAYLOAD, .handler = cmd_ping },
    { .cmd = MEC_CMD_GET_FEATURES, .min_len = 0, .max_len = 0, .handler = cmd_get_features },
    { .cmd = MEC_CMD_GET_VERSION, .min_len = 0, .max_len = 0, .handler = cmd_get_version },
    { .cmd = MEC_CMD_HELLO,
      .min_len = HELLO_REQ_LEN,
      .max_len = HELLO_REQ_LEN,
      .handler = cmd_hello },
    { .cmd = MEC_CMD_IRQ_STATUS, .min_len = 0, .max_len = 0, .handler = cmd_irq_status },
    { .cmd = MEC_CMD_IRQ_ACK,
      .min_len = IRQ_ACK_REQ_LEN,
      .max_len = IRQ_ACK_REQ_LEN,
      .handler = cmd_irq_ack },
    { .cmd = MEC_CMD_IRQ_SET_MASK,
      .min_len = IRQ_SET_MASK_REQ_LEN,
      .max_len = IRQ_SET_MASK_REQ_LEN,
      .handler = cmd_irq_set_mask },
    { .cmd = MEC_CMD_GPIO_GET,
      .min_len = GPIO_GET_REQ_LEN,
      .max_len = GPIO_GET_REQ_LEN,
      .handler = cmd_gpio_get },
    { .cmd = MEC_CMD_GPIO_SET,
      .min_len = GPIO_SET_REQ_LEN,
      .max_len = GPIO_SET_REQ_LEN,
      .handler = cmd_gpio_set },
    { .cmd = MEC_CMD_GPIO_SET_CONFIG,
      .min_len = GPIO_SET_CONFIG_REQ_LEN,
      .max_len = GPIO_SET_CONFIG_REQ_LEN,
      .handler = cmd_gpio_set_config },
    { .cmd = MEC_CMD_GPIO_GET_INFO,
      .min_len = GPIO_GET_INFO_REQ_LEN,
      .max_len = GPIO_GET_INFO_REQ_LEN,
      .handler = cmd_gpio_get_info },
    { .cmd = MEC_CMD_GET_STATS, .min_len = 0, .max_len = 0, .handler = cmd_get_stats },
    { .cmd = MEC_CMD_GPIO_IRQ_SET_TYPE,
      .min_len = GPIO_IRQ_SET_TYPE_REQ_LEN,
      .max_len = GPIO_IRQ_SET_TYPE_REQ_LEN,
      .handler = cmd_gpio_irq_set_type },
    { .cmd = MEC_CMD_GPIO_IRQ_SET_MASK,
      .min_len = GPIO_IRQ_SET_MASK_REQ_LEN,
      .max_len = GPIO_IRQ_SET_MASK_REQ_LEN,
      .handler = cmd_gpio_irq_set_mask }
};

#define CMD_COUNT (sizeof(cmd_table) / sizeof(cmd_table[0]))

static const mec_cmd_entry_t *find_cmd(uint8_t cmd)
{
    for (size_t i = 0; i < CMD_COUNT; i++) {
        if (cmd == cmd_table[i].cmd) {
            return &cmd_table[i];
        }
    }
    return NULL;
}

void mec_dispatch(const mec_frame_t *req, mec_frame_t *resp)
{
    resp->flags = link_state_flags();
    resp->sof = MEC_FRAME_SOF_RESP;
    resp->cmd = req->cmd;
    resp->seq = req->seq;
    resp->len = 0;

    const mec_cmd_entry_t *e = find_cmd(req->cmd);
    if (!e) {
        resp->status = MEC_STATUS_INVALID_COMMAND;
        return;
    }
    if (req->len < e->min_len || req->len > e->max_len) {
        resp->status = MEC_STATUS_INVALID_LENGTH;
        return;
    }
    resp->status = e->handler(req, resp);
    if (resp->status != MEC_STATUS_OK) {
        resp->len = 0;
    }

    resp->flags = link_state_flags();
}
