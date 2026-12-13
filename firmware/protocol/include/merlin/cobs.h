#ifndef COBS_MERLIN_H
#define COBS_MERLIN_H
#include <stddef.h>
#include <stdint.h>

#define MEC_COBS_MAX_ENC(n) ((n) + (n) / 254U + 1U)

typedef enum {
MEC_COBS_ERR_INVAL = -1,
MEC_COBS_ERR_NOSPC = -2,
MEC_COBS_ERR_ZERO = -3,
MEC_COBS_ERR_TRUNC = -4
} mec_cobs_err;

int mec_cobs_encode(const uint8_t* in, uint64_t n, uint8_t* out, size_t cap);
int mec_cobs_decode(const uint8_t* in, uint64_t n, uint8_t* out, size_t cap);

#endif
