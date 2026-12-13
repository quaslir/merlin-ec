#include "merlin/cobs.h"

int mec_cobs_encode(const uint8_t *in, uint64_t n, uint8_t *out, uint64_t cap)
{
    if ((!in && n > 0) || !out) {
        return MEC_COBS_ERR_INVAL;
    }
    if (cap < MEC_COBS_MAX_ENC(n)) {
        return MEC_COBS_ERR_NOSPC;
    }
    uint64_t code_pos = 0;
    uint64_t out_pos = 1;
    uint8_t code = 1;

    for (uint64_t i = 0; i < n; i++) {
        uint8_t byte = in[i];
        if (byte == 0) {
            out[code_pos] = code;
            code_pos = out_pos;
            out_pos++;
            code = 1;
        } else {
            out[out_pos] = byte;

            out_pos++;
            code++;
            if (code == 0xFF && i < n - 1) {
                out[code_pos] = code;
                code_pos = out_pos;
                out_pos++;
                code = 1;
            }
        }
    }

    out[code_pos] = code;
    return out_pos;
}
int mec_cobs_decode(const uint8_t *in, uint64_t n, uint8_t *out, uint64_t cap)
{
    if ((!in && n > 0) || !out) {
        return MEC_COBS_ERR_INVAL;
    }
    if (cap < n) {
        return MEC_COBS_ERR_NOSPC;
    }

    uint64_t i = 0;
    uint64_t out_pos = 0;
    uint8_t code = 0;
    while (i < n) {
        code = in[i++];
        if (code == 0) {
            return MEC_COBS_ERR_ZERO;
        }
        for (uint8_t j = 1; j < code; j++) {
            if (i >= n) {
                return MEC_COBS_ERR_TRUNC;
            }
            if (in[i] == 0) {
                return MEC_COBS_ERR_ZERO;
            }
            out[out_pos] = in[i];
            i++;
            out_pos++;
        }
        if (code != 0xFF && i < n) {
            out[out_pos] = 0;
            out_pos++;
        }
    }

    return out_pos;
}
