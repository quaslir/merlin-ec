#include "cmd_gpio.h"
#include "merlin/bytes.h"
#include "merlin/status.h"
#include "system/gpio_lines.h"
#include <stdint.h>
#include <string.h>

uint8_t cmd_gpio_get(const mec_frame_t *req, mec_frame_t *resp)
{
    uint32_t mask = mec_get_u32_le(req->payload + GPIO_GET_REQ_OFF_MASK);

    mask &= gpio_lines_valid_mask();

    uint32_t values = gpio_lines_read(mask);

    mec_put_u32_le(resp->payload + GPIO_GET_RESP_OFF_VALUES, values);
    mec_put_u32_le(resp->payload + GPIO_GET_RESP_OFF_MASK, mask);
    resp->len = GPIO_GET_RESP_LEN;

    return MEC_STATUS_OK;
}
uint8_t cmd_gpio_set(const mec_frame_t *req, mec_frame_t *resp)
{
    (void)resp;
    uint32_t mask = mec_get_u32_le(req->payload + GPIO_SET_REQ_OFF_MASK);
    uint32_t values = mec_get_u32_le(req->payload + GPIO_SET_REQ_OFF_VALUES);

    return gpio_lines_write(mask, values);
}

uint8_t cmd_gpio_set_config(const mec_frame_t *req, mec_frame_t *resp)
{
    (void)resp;
    uint8_t config = req->payload[GPIO_SET_CONFIG_REQ_OFF_CONFIG];
    uint8_t line = req->payload[GPIO_SET_CONFIG_REQ_OFF_LINE];
    uint8_t value = req->payload[GPIO_SET_CONFIG_REQ_OFF_VALUE];

    return gpio_lines_configure(line, config, value);
}

uint8_t cmd_gpio_get_info(const mec_frame_t *req, mec_frame_t *resp)
{
    uint8_t line = req->payload[GPIO_GET_INFO_REQ_OFF_LINE];

    gpio_line_info_t info;

    if (!gpio_lines_get_info(line, &info))
        return MEC_STATUS_INVALID_PARAM;

    resp->payload[GPIO_GET_INFO_RESP_OFF_LINE] = line;
    resp->payload[GPIO_GET_INFO_RESP_OFF_CAPS] = info.caps;
    resp->payload[GPIO_GET_INFO_RESP_OFF_CONFIG] = info.config;
    resp->payload[GPIO_GET_INFO_RESP_OFF_IRQ] = info.irq_type;
    memcpy(resp->payload + GPIO_GET_INFO_RESP_OFF_NAME, info.name, GPIO_LINE_NAME_LEN);
    resp->len = GPIO_GET_INFO_RESP_LEN;

    return MEC_STATUS_OK;
}

uint8_t cmd_gpio_irq_set_type(const mec_frame_t *req, mec_frame_t *resp)
{
    (void)resp;
    uint8_t line = req->payload[GPIO_IRQ_SET_TYPE_REQ_OFF_LINE];
    uint8_t type = req->payload[GPIO_IRQ_SET_TYPE_REQ_OFF_TYPE];

    return gpio_lines_set_irq_type(line, type);
}

uint8_t cmd_gpio_irq_set_mask(const mec_frame_t *req, mec_frame_t *resp)
{
    uint32_t mask = mec_get_u32_le(req->payload + GPIO_IRQ_SET_MASK_REQ_OFF_MASK);
    uint32_t enable = mec_get_u32_le(req->payload + GPIO_IRQ_SET_MASK_REQ_OFF_ENABLE);
    uint32_t enabled;
    uint8_t res = gpio_lines_set_irq_mask(mask, enable, &enabled);

    if (res != MEC_STATUS_OK) {
        return res;
    }

    resp->len = GPIO_IRQ_SET_MASK_RESP_LEN;
    mec_put_u32_le(resp->payload + GPIO_IRQ_SET_MASK_RESP_OFF_ENABLED, enabled);

    return MEC_STATUS_OK;
}
