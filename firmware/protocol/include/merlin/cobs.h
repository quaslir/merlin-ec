#ifndef COBS_MERLIN_H
#define COBS_MERLIN_H
#include <stddef.h>
#include <stdint.h>

/*
 * Consistent Overhead Byte Stuffing (COBS) used to delimit frames on the
 * wire. Encoded data contains no 0x00 bytes, so 0x00 can mark frame ends.
 *
 * Neither function handles the 0x00 delimiter itself: the encoder does not
 * append it, and the decoder expects input with the delimiter stripped.
 */

/* Worst-case encoded size of n input bytes (one overhead byte per 254). */
#define MEC_COBS_MAX_ENC(n) ((n) + (n) / 254U + 1U)

/* Error codes (always negative, so they cannot be mistaken for a length). */
typedef enum {
    MEC_COBS_ERR_INVAL = -1, /* NULL out, or NULL in with n > 0            */
    MEC_COBS_ERR_NOSPC = -2, /* output does not fit in cap bytes           */
    MEC_COBS_ERR_ZERO = -3,  /* decode: 0x00 found inside encoded data     */
    MEC_COBS_ERR_TRUNC = -4  /* decode: a code byte points past the input  */
} mec_cobs_err;

/*
 * COBS-encode in[0 .. n) into out[0 .. cap). Size out with
 * MEC_COBS_MAX_ENC(n) to never get MEC_COBS_ERR_NOSPC.
 * Empty input (n == 0) encodes to the single byte 0x01.
 *
 * Returns the number of bytes written (>= 1), or a negative mec_cobs_err.
 */
int mec_cobs_encode(const uint8_t *in, size_t n, uint8_t *out, size_t cap);

/*
 * Decode the COBS data in[0 .. n), without its trailing 0x00 delimiter,
 * into out[0 .. cap). The decoded size is always smaller than n, so
 * cap == n is always enough.
 *
 * Returns the number of decoded bytes, or a negative mec_cobs_err.
 * On error, out may hold partially decoded data.
 */
int mec_cobs_decode(const uint8_t *in, size_t n, uint8_t *out, size_t cap);

#endif
