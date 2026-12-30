#include "cmd_gpio.h"
#include "merlin/bytes.h"
#include "merlin/status.h"
#include "system/gpio_lines.h"
#include <stdint.h>

uint8_t cmd_gpio_get(const mec_frame_t *req, mec_frame_t *resp) {
    uint32_t mask = mec_get_u32_le(req->payload + GPIO_GET_REQ_OFF_MASK);

    mask &= gpio_lines_valid_mask();

   uint32_t values =  gpio_lines_read(mask);

   mec_put_u32_le(resp->payload + GPIO_GET_RESP_OFF_VALUES, values);
   mec_put_u32_le(resp->payload + GPIO_GET_RESP_OFF_MASK,  mask);
   resp->len = GPIO_GET_RESP_LEN;

   return MEC_STATUS_OK;
}
uint8_t cmd_gpio_set(const mec_frame_t *req, mec_frame_t *resp) {
(void) resp;
uint32_t mask = mec_get_u32_le(req->payload + GPIO_SET_REQ_OFF_MASK);
uint32_t values = mec_get_u32_le(req->payload + GPIO_SET_REQ_OFF_VALUES);

return gpio_lines_write(mask, values);

}
