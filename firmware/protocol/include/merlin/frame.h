#ifndef FRAME_MERLIN_H
#define FRAME_MERLIN_H
#include <stddef.h>
#include <stdint.h>
/* Start-of-frame bytes (distinct per direction, protocol.md §5) */
#define MEC_FRAME_SOF_REQ     0x5AU /* host -> EC */
#define MEC_FRAME_SOF_RESP    0xA5U /* EC -> host */

/* Protocol version carried in the `ver` byte (major only) */
#define MEC_PROTO_MAJOR       1U
#define MEC_PROTO_MINOR       0U /* reported by GET_VERSION */

/* Sizes */
#define MEC_FRAME_HDR_LEN     8U
#define MEC_FRAME_CRC_LEN     4U
#define MEC_FRAME_MAX_LEN     256U
#define MEC_FRAME_MAX_PAYLOAD (MEC_FRAME_MAX_LEN - MEC_FRAME_HDR_LEN - MEC_FRAME_CRC_LEN) /* 244 */

/* Header field offsets */
#define MEC_FRAME_OFF_SOF     0U
#define MEC_FRAME_OFF_VER     1U
#define MEC_FRAME_OFF_CMD     2U
#define MEC_FRAME_OFF_SEQ     3U
#define MEC_FRAME_OFF_STATUS  4U
#define MEC_FRAME_OFF_FLAGS   5U
#define MEC_FRAME_OFF_LEN     6U /* u16, little-endian */
#define MEC_FRAME_OFF_PAYLOAD 8U

#define MEC_PROTO_MAJOR       1U
#define MEC_PROTO_MINOR       0U

/* Response flags */
#define MEC_FLAG_EVT         (1U << 0)
#define MEC_FLAG_FRESH       (1U << 1)
#define MEC_FLAG_BOOTLOADER  (1U << 2)
#define MEC_FLAG_ASYNC       (1U << 3)
#define MEC_FLAG_CACHED      (1U << 4)
/* Request flags */
#define MEC_FLAG_RETRY       (1U << 0)
#define HELLO_RESP_LEN             8U
#define HELLO_REQ_LEN              4U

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

/*
 * Encode `frame` into buf[0 .. cap) as described in protocol.md §5.1:
 * header (ver is always MEC_PROTO_MAJOR), payload, then the CRC-32 (§6)
 * stored little-endian. Only the first 12 + frame->len bytes of buf are
 * written; nothing at or past buf + cap is touched.
 *
 * Returns the number of bytes written (12 + frame->len) on success, or:
 *   MEC_FRAME_ERR_INVAL  frame or buf is NULL
 *   MEC_FRAME_ERR_LEN    frame->len > MEC_FRAME_MAX_PAYLOAD
 *   MEC_FRAME_ERR_NOSPC  cap < 12 + frame->len
 */
int mec_frame_encode(const mec_frame_t *frame, uint8_t *buf, size_t cap);

/*
 * Decode and validate the n bytes at buf. `exp_sof` is the start byte
 * expected for this direction (MEC_FRAME_SOF_REQ or MEC_FRAME_SOF_RESP).
 * Bytes after the CRC (padding) are ignored.
 *
 * The checks run in the order of protocol.md §5.3, and the first one that
 * fails is returned:
 *   MEC_FRAME_ERR_INVAL  buf or frame is NULL
 *   MEC_FRAME_ERR_SOF    rule 1: buf[0] != exp_sof
 *   MEC_FRAME_ERR_VER    rule 2: ver != MEC_PROTO_MAJOR
 *   MEC_FRAME_ERR_LEN    rule 3: len > MEC_FRAME_MAX_PAYLOAD
 *   MEC_FRAME_ERR_SHORT  rule 4: n < 12 + len (once the 8-byte header has
 *                        been received; fewer bytes are also rejected)
 *   MEC_FRAME_ERR_CRC    rule 5: CRC mismatch
 * Returns MEC_FRAME_OK on success; *frame is then filled in.
 */
int mec_frame_decode(const uint8_t *buf, size_t n, uint8_t exp_sof, mec_frame_t *frame);
#endif
