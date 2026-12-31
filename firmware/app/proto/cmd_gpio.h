#ifndef CMD_GPIO_MERLIN_H
#define CMD_GPIO_MERLIN_H
#include <stdint.h>
#include "merlin/frame.h"

/* GPIO_GET, protocol.md §12.3 */
#define GPIO_GET_REQ_LEN                   4U
#define GPIO_GET_REQ_OFF_MASK              0U
#define GPIO_GET_RESP_LEN                  8U
#define GPIO_GET_RESP_OFF_VALUES           0U
#define GPIO_GET_RESP_OFF_MASK             4U

/* GPIO_SET, response is empty */
#define GPIO_SET_REQ_LEN                   8U
#define GPIO_SET_REQ_OFF_MASK              0U
#define GPIO_SET_REQ_OFF_VALUES            4U

/* GPIO_SET_CONFIG, response is empty */
#define GPIO_SET_CONFIG_REQ_LEN            3U
#define GPIO_SET_CONFIG_REQ_OFF_LINE       0U
#define GPIO_SET_CONFIG_REQ_OFF_CONFIG     1U
#define GPIO_SET_CONFIG_REQ_OFF_VALUE      2U

/* GPIO_GET_INFO, protocol.md §12.3 */
#define GPIO_GET_INFO_REQ_LEN              1U
#define GPIO_GET_INFO_REQ_OFF_LINE         0U
#define GPIO_GET_INFO_RESP_LEN             20U
#define GPIO_GET_INFO_RESP_OFF_LINE        0U
#define GPIO_GET_INFO_RESP_OFF_CAPS        1U
#define GPIO_GET_INFO_RESP_OFF_CONFIG      2U
#define GPIO_GET_INFO_RESP_OFF_IRQ         3U /* irq_type, 0 = none */
#define GPIO_GET_INFO_RESP_OFF_NAME        4U /* 16 bytes, NUL-padded */

/* GPIO_IRQ_SET_TYPE, response is empty */
#define GPIO_IRQ_SET_TYPE_REQ_LEN          2U
#define GPIO_IRQ_SET_TYPE_REQ_OFF_LINE     0U
#define GPIO_IRQ_SET_TYPE_REQ_OFF_TYPE     1U

/* GPIO_IRQ_SET_MASK */
#define GPIO_IRQ_SET_MASK_REQ_LEN          8U
#define GPIO_IRQ_SET_MASK_REQ_OFF_MASK     0U
#define GPIO_IRQ_SET_MASK_REQ_OFF_ENABLE   4U
#define GPIO_IRQ_SET_MASK_RESP_LEN         4U
#define GPIO_IRQ_SET_MASK_RESP_OFF_ENABLED 0U

uint8_t cmd_gpio_get(const mec_frame_t *req, mec_frame_t *resp);
uint8_t cmd_gpio_set(const mec_frame_t *req, mec_frame_t *resp);
uint8_t cmd_gpio_set_config(const mec_frame_t *req, mec_frame_t *resp);
uint8_t cmd_gpio_get_info(const mec_frame_t *req, mec_frame_t *resp);
uint8_t cmd_gpio_irq_set_type(const mec_frame_t *req, mec_frame_t *resp);
uint8_t cmd_gpio_irq_set_mask(const mec_frame_t *req, mec_frame_t *resp);
#endif
