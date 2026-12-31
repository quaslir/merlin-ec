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

/* GET_STATS response, protocol.md §12.2: u32 counters since boot */
#define STATS_OFF_RX_FRAMES        0U
#define STATS_OFF_RX_BAD_CRC       4U
#define STATS_OFF_RX_BAD_FRAME     8U
#define STATS_OFF_RX_DROPPED_BUSY  12U
#define STATS_OFF_CACHE_REPLAYS    16U
#define STATS_OFF_TX_REARM_LATE    20U
#define STATS_OFF_UART_RX_OVERRUN  24U
#define STATS_OFF_ADC_OVERRUNS     28U
#define STATS_OFF_ERRORS           32U
#define STATS_RESP_LEN             36U

#define MEC_FEAT_STATS             (1ULL << 10) /* command 0x05 */

uint8_t cmd_ping(const mec_frame_t *req, mec_frame_t *resp);
uint8_t cmd_get_features(const mec_frame_t *req, mec_frame_t *resp);
uint8_t cmd_get_version(const mec_frame_t *req, mec_frame_t *resp);
uint8_t cmd_hello(const mec_frame_t *req, mec_frame_t *resp);
uint8_t cmd_get_stats(const mec_frame_t *req, mec_frame_t *resp);
#endif
