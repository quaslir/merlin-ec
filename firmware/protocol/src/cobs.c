#include "merlin/cobs.h"
#include <stddef.h>

int mec_cobs_encode(const uint8_t *in, size_t n, uint8_t *out, size_t cap)
{
    if ((!in && n > 0) || !out) {
        return MEC_COBS_ERR_INVAL;
    }
    if (cap < 1) {
        return MEC_COBS_ERR_NOSPC;
    }
    size_t code_pos = 0;
    size_t out_pos = 1;
    uint8_t code = 1;

    for (size_t i = 0; i < n; i++) {
        uint8_t byte = in[i];
        if (byte == 0) {
            out[code_pos] = code;
            if (out_pos >= cap) {
                return MEC_COBS_ERR_NOSPC;
            }
            code_pos = out_pos;

            out_pos++;
            code = 1;
        } else {
            if (out_pos >= cap) {
                return MEC_COBS_ERR_NOSPC;
            }
            out[out_pos] = byte;

            out_pos++;
            code++;
            if (code == 0xFF && i < n - 1) {
                out[code_pos] = code;
                if (out_pos >= cap) {
                    return MEC_COBS_ERR_NOSPC;
                }
                code_pos = out_pos;

                out_pos++;
                code = 1;
            }
        }
    }

    out[code_pos] = code;
    return out_pos;
}
int mec_cobs_decode(const uint8_t *in, size_t n, uint8_t *out, size_t cap)
{
    if ((!in && n > 0) || !out) {
        return MEC_COBS_ERR_INVAL;
    }

    size_t i = 0;
    size_t out_pos = 0;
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
            if (out_pos >= cap) {
                return MEC_COBS_ERR_NOSPC;
            }
            out[out_pos] = in[i];
            i++;
            out_pos++;
        }
        if (code != 0xFF && i < n) {
            if (out_pos >= cap) {
                return MEC_COBS_ERR_NOSPC;
            }
            out[out_pos] = 0;
            out_pos++;
        }
    }

    return out_pos;
}
