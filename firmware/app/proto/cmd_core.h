#ifndef CMD_CORE_MERLIN_H
#define CMD_CORE_MERLIN_H

#include "merlin/frame.h"
#include <stdint.h>

#define FEAT_OFF_FEATURES          0U
#define FEAT_OFF_FRAME_MAX         8U
#define FEAT_OFF_PAYLOAD_MAX       10U
#define FEAT_OFF_GPIO_LINES        12U
#define FEAT_OFF_ADC_CHANNELS      13U
#define FEAT_OFF_DAC_CHANNELS      14U
#define FEAT_OFF_RESERVED          15U
#define FEAT_RESP_LEN              16U

/* GET_VERSION response layout, protocol.md §12.2 */
#define VER_OFF_PROTO_MAJOR        0U
#define VER_OFF_PROTO_MINOR        1U
#define VER_OFF_IMAGE              2U
#define VER_OFF_SLOT               3U
#define VER_OFF_FW_MAJOR           4U
#define VER_OFF_FW_MINOR           5U
#define VER_OFF_FW_PATCH           6U  /* u16 */
#define VER_OFF_BOOT_ID            8U  /* u32 */
#define VER_OFF_UPTIME_MS          12U /* u32 */
#define VER_OFF_RESET_CAUSE        16U
#define VER_OFF_RESERVED           17U /* 3 bytes */
#define VER_OFF_BUILD_ID           20U
#define VER_BUILD_ID_LEN           24U
#define VER_RESP_LEN               44U

#define VER_IMAGE_BOOTLOADER       0U
#define VER_IMAGE_APP              1U

#define HELLO_REQ_OFF_HOST_MAJOR   0U
#define HELLO_REQ_OFF_HOST_MINOR   1U
#define HELLO_REQ_OFF_HOST_FLAGS   2U /* u16, reserved, 0 */

/* HELLO response layout */
#define HELLO_RESP_OFF_PROTO_MAJOR 0U
#define HELLO_RESP_OFF_PROTO_MINOR 1U
#define HELLO_RESP_OFF_RESERVED    2U /* u16, 0 */
#define HELLO_RESP_OFF_BOOT_ID     4U /* u32 */

/* GET_FEATURES feature bits, protocol.md §12.2 */
#define MEC_FEAT_GPIO              (1ULL << 0) /* commands 0x10-0x13 */
#define MEC_FEAT_GPIO_IRQ          (1ULL << 1) /* commands 0x14-0x15 */
#define MEC_FEAT_IRQ_LINE          (1ULL << 2) /* IRQ line wired and driven */

uint8_t cmd_ping(const mec_frame_t *req, mec_frame_t *resp);
uint8_t cmd_get_features(const mec_frame_t *req, mec_frame_t *resp);
uint8_t cmd_get_version(const mec_frame_t *req, mec_frame_t *resp);
uint8_t cmd_hello(const mec_frame_t *req, mec_frame_t *resp);
#endif
