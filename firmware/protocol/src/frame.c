#include "merlin/frame.h"
#include "merlin/crc32.h"
#include <stddef.h>
#include <string.h>
static void put_le16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

static uint16_t get_le16(const uint8_t *p)
{
    return (uint16_t)(p[0] | (p[1] << 8));
}

static void put_le32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

static uint32_t get_le32(const uint8_t *p)
{
    return (uint32_t)(p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24));
}

int mec_frame_encode(const mec_frame_t *frame, uint8_t *buf, size_t cap)
{
    if (!frame || !buf) {
        return MEC_FRAME_ERR_INVAL;
    }
    if (frame->len > MEC_FRAME_MAX_PAYLOAD) {
        return MEC_FRAME_ERR_LEN;
    }
    if (cap < MEC_FRAME_HDR_LEN + frame->len + MEC_FRAME_CRC_LEN) {
        return MEC_FRAME_ERR_NOSPC;
    }
    buf[MEC_FRAME_OFF_VER] = MEC_PROTO_MAJOR;
    buf[MEC_FRAME_OFF_SOF] = frame->sof;
    buf[MEC_FRAME_OFF_CMD] = frame->cmd;
    buf[MEC_FRAME_OFF_SEQ] = frame->seq;
    buf[MEC_FRAME_OFF_STATUS] = frame->status;
    buf[MEC_FRAME_OFF_FLAGS] = frame->flags;
    put_le16(buf + MEC_FRAME_OFF_LEN, frame->len);
    memcpy(&buf[MEC_FRAME_OFF_PAYLOAD], frame->payload, frame->len);
    uint32_t crc = mec_crc32(buf, MEC_FRAME_HDR_LEN + frame->len);
    put_le32(buf + MEC_FRAME_OFF_PAYLOAD + frame->len, crc);
    return MEC_FRAME_HDR_LEN + frame->len + MEC_FRAME_CRC_LEN;
}
int mec_frame_decode(const uint8_t *buf, uint64_t n, uint8_t exp_sof, mec_frame_t *frame)
{
    if (!buf || !frame) {
        return MEC_FRAME_ERR_INVAL;
    }
    if (n < MEC_FRAME_HDR_LEN + MEC_FRAME_CRC_LEN) {
        return MEC_FRAME_ERR_SHORT;
    }
    if (buf[MEC_FRAME_OFF_SOF] != exp_sof) {
        return MEC_FRAME_ERR_SOF;
    }
    if (buf[MEC_FRAME_OFF_VER] != MEC_PROTO_MAJOR) {
        return MEC_FRAME_ERR_VER;
    }
    uint16_t len = get_le16(buf + MEC_FRAME_OFF_LEN);
    if (len > MEC_FRAME_MAX_PAYLOAD) {
        return MEC_FRAME_ERR_LEN;
    }
    if (n < MEC_FRAME_HDR_LEN + len + MEC_FRAME_CRC_LEN) {
        return MEC_FRAME_ERR_SHORT;
    }

    uint32_t crc32_rx = get_le32(buf + MEC_FRAME_OFF_PAYLOAD + len);
    if (crc32_rx != mec_crc32(buf, MEC_FRAME_HDR_LEN + len)) {
        return MEC_FRAME_ERR_CRC;
    }
    frame->sof = buf[MEC_FRAME_OFF_SOF];
    frame->cmd = buf[MEC_FRAME_OFF_CMD];
    frame->seq = buf[MEC_FRAME_OFF_SEQ];
    frame->status = buf[MEC_FRAME_OFF_STATUS];
    frame->flags = buf[MEC_FRAME_OFF_FLAGS];
    frame->len = len;

    memcpy(frame->payload, &buf[MEC_FRAME_OFF_PAYLOAD], len);
    return MEC_FRAME_OK;
}
