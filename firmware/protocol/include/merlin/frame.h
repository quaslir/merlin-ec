#ifndef FRAME_MERLIN_H
#define FRAME_MERLIN_H
#include <stdint.h>
/* Start-of-frame bytes (distinct per direction, protocol.md §5) */
#define MEC_FRAME_SOF_REQ      0x5AU   /* host -> EC */
#define MEC_FRAME_SOF_RESP     0xA5U   /* EC -> host */

/* Protocol version carried in the `ver` byte (major only) */
#define MEC_PROTO_MAJOR        1U
#define MEC_PROTO_MINOR        0U      /* reported by GET_VERSION */

/* Sizes */
#define MEC_FRAME_HDR_LEN      8U
#define MEC_FRAME_CRC_LEN      4U
#define MEC_FRAME_MAX_LEN      256U
#define MEC_FRAME_MAX_PAYLOAD  (MEC_FRAME_MAX_LEN - MEC_FRAME_HDR_LEN - MEC_FRAME_CRC_LEN) /* 244 */

/* Header field offsets */
#define MEC_FRAME_OFF_SOF      0U
#define MEC_FRAME_OFF_VER      1U
#define MEC_FRAME_OFF_CMD      2U
#define MEC_FRAME_OFF_SEQ      3U
#define MEC_FRAME_OFF_STATUS   4U
#define MEC_FRAME_OFF_FLAGS    5U
#define MEC_FRAME_OFF_LEN      6U      /* u16, little-endian */
#define MEC_FRAME_OFF_PAYLOAD  8U


typedef struct {
    uint8_t sof;
    uint8_t cmd;
    uint8_t seq;
    uint8_t status;
    uint8_t flags;
    uint16_t len;
    uint8_t payload[MEC_FRAME_MAX_PAYLOAD];
} mec_frame_t;

typedef enum {
MEC_FRAME_OK = 0,
MEC_FRAME_ERR_SHORT = -1,
MEC_FRAME_ERR_SOF = -2,
MEC_FRAME_ERR_VER = -3,
MEC_FRAME_ERR_LEN = -4,
MEC_FRAME_ERR_CRC = -5,
MEC_FRAME_ERR_NOSPC = -6,
MEC_FRAME_ERR_INVAL = -7
} mec_frame_err;

int mec_frame_encode(const mec_frame_t* frame, uint8_t * buf, uint64_t cap);
int mec_frame_decode(const uint8_t* buf, uint64_t n, uint8_t exp_sof, mec_frame_t* frame);
#endif
