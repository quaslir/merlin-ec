// SPDX-License-Identifier: MIT

#include "unity.h"

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "merlin/cobs.h"
#include "merlin/frame.h"

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

// Reference encoder, written from the COBS paper. Produces the canonical
// form: a final 0xFF block that ends exactly at the end of the input is not
// followed by an extra 0x01 code byte. Returns the encoded size.
static size_t ref_encode(const uint8_t *in, size_t n, uint8_t *out)
{
    size_t code_pos = 0;
    size_t o = 1;
    uint8_t code = 1;
    int open = 1;

    for (size_t i = 0; i < n; i++) {
        if (in[i] == 0) {
            out[code_pos] = code;
            code_pos = o++;
            code = 1;
        } else {
            out[o++] = in[i];
            code++;
            if (code == 0xFF) {
                out[code_pos] = code;
                if (i + 1 < n) {
                    code_pos = o++;
                    code = 1;
                } else {
                    open = 0;
                }
            }
        }
    }
    if (open)
        out[code_pos] = code;
    return o;
}

// Run the codec on a copy of the input placed in a heap block of exactly n
// bytes, and give it an output heap block of exactly cap bytes, so
// AddressSanitizer reports any access past either end.
static int encode_exact(const uint8_t *in, size_t n, uint8_t *out, size_t cap)
{
    uint8_t *pi = malloc(n ? n : 1);
    uint8_t *po = malloc(cap ? cap : 1);
    TEST_ASSERT_NOT_NULL(pi);
    TEST_ASSERT_NOT_NULL(po);
    if (n)
        memcpy(pi, in, n);
    int r = mec_cobs_encode(pi, n, po, cap);
    if (r > 0 && out)
        memcpy(out, po, (size_t)r);
    free(pi);
    free(po);
    return r;
}

static int decode_exact(const uint8_t *in, size_t n, uint8_t *out, size_t cap)
{
    uint8_t *pi = malloc(n ? n : 1);
    uint8_t *po = malloc(cap ? cap : 1);
    TEST_ASSERT_NOT_NULL(pi);
    TEST_ASSERT_NOT_NULL(po);
    if (n)
        memcpy(pi, in, n);
    int r = mec_cobs_decode(pi, n, po, cap);
    if (r > 0 && out)
        memcpy(out, po, (size_t)r);
    free(pi);
    free(po);
    return r;
}

// Encode `in` and check the result against `want`, then decode `want` and
// check that it gives back `in`. Buffers are exactly as large as needed.
static void check_both_ways(const uint8_t *in, size_t n, const uint8_t *want, size_t want_n,
                            const char *msg)
{
    static uint8_t got[2048];
    TEST_ASSERT_TRUE(want_n <= sizeof got && n <= sizeof got);

    TEST_ASSERT_EQUAL_INT_MESSAGE((int)want_n, encode_exact(in, n, got, want_n), msg);
    TEST_ASSERT_EQUAL_HEX8_ARRAY_MESSAGE(want, got, want_n, msg);

    TEST_ASSERT_EQUAL_INT_MESSAGE((int)n, decode_exact(want, want_n, got, n), msg);
    if (n)
        TEST_ASSERT_EQUAL_HEX8_ARRAY_MESSAGE(in, got, n, msg);
}

// Deterministic PRNG (xorshift32), so a failing case is reproducible.
static uint32_t rng_state;

static uint32_t rng(void)
{
    uint32_t x = rng_state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return rng_state = x;
}

void setUp(void)
{
    rng_state = 0xC0FFEE01U;
}
void tearDown(void)
{
}

// ---------------------------------------------------------------------------
// Test vectors from protocol.md §15 (frame bytes and their UART encoding,
// delimiter stripped)
// ---------------------------------------------------------------------------

struct vector {
    const char *name;
    uint8_t frame[20];
    size_t frame_n;
    uint8_t cobs[24]; // without the trailing 0x00 delimiter
    size_t cobs_n;
    uint8_t sof;
};

static const struct vector vectors[] = {
    { "1 GET_VERSION request",
      { 0x5A, 0x01, 0x01, 0x01, 0x00, 0x00, 0x00, 0x00, 0xC6, 0xC1, 0x8F, 0xF1 },
      12,
      { 0x05, 0x5A, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x05, 0xC6, 0xC1, 0x8F, 0xF1 },
      13,
      MEC_FRAME_SOF_REQ },
    { "2 IDLE placeholder",
      { 0xA5, 0x01, 0x00, 0x00, 0x02, 0x03, 0x00, 0x00, 0xE7, 0x4B, 0xB7, 0x89 },
      12,
      { 0x03, 0xA5, 0x01, 0x01, 0x03, 0x02, 0x03, 0x01, 0x05, 0xE7, 0x4B, 0xB7, 0x89 },
      13,
      MEC_FRAME_SOF_RESP },
    { "3 GPIO_SET request",
      { 0x5A, 0x01, 0x13, 0x02, 0x00, 0x00, 0x08, 0x00, 0x01, 0x00,
        0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x06, 0x69, 0xE4, 0x74 },
      20,
      { 0x05, 0x5A, 0x01, 0x13, 0x02, 0x01, 0x02, 0x08, 0x02, 0x01, 0x01,
        0x01, 0x02, 0x01, 0x01, 0x01, 0x05, 0x06, 0x69, 0xE4, 0x74 },
      21,
      MEC_FRAME_SOF_REQ },
    { "4 IN_PROGRESS placeholder",
      { 0xA5, 0x01, 0x13, 0x02, 0x01, 0x00, 0x00, 0x00, 0x05, 0x79, 0xC6, 0x66 },
      12,
      { 0x06, 0xA5, 0x01, 0x13, 0x02, 0x01, 0x01, 0x01, 0x05, 0x05, 0x79, 0xC6, 0x66 },
      13,
      MEC_FRAME_SOF_RESP },
    { "5 GPIO_SET response OK",
      { 0xA5, 0x01, 0x13, 0x02, 0x00, 0x00, 0x00, 0x00, 0x60, 0x1E, 0x7A, 0xDE },
      12,
      { 0x05, 0xA5, 0x01, 0x13, 0x02, 0x01, 0x01, 0x01, 0x05, 0x60, 0x1E, 0x7A, 0xDE },
      13,
      MEC_FRAME_SOF_RESP },
    { "6 IRQ_ACK request",
      { 0x5A, 0x01, 0x21, 0x03, 0x00, 0x00, 0x08, 0x00, 0x02, 0x00,
        0x00, 0x00, 0x02, 0x00, 0x00, 0x00, 0x97, 0x98, 0xF0, 0x7F },
      20,
      { 0x05, 0x5A, 0x01, 0x21, 0x03, 0x01, 0x02, 0x08, 0x02, 0x02, 0x01,
        0x01, 0x02, 0x02, 0x01, 0x01, 0x05, 0x97, 0x98, 0xF0, 0x7F },
      21,
      MEC_FRAME_SOF_REQ },
};

#define NUM_VECTORS (sizeof vectors / sizeof vectors[0])

static const struct vector *const gpio_set = &vectors[2];

// ---------------------------------------------------------------------------
// Constants
// ---------------------------------------------------------------------------

// §7.2: one byte of overhead per 254, so a 256-byte frame encodes to at
// most 258 bytes (259 with the delimiter, the receiver's chunk limit).
static void test_max_enc_macro(void)
{
    TEST_ASSERT_EQUAL_UINT(1, MEC_COBS_MAX_ENC(0));
    TEST_ASSERT_EQUAL_UINT(2, MEC_COBS_MAX_ENC(1));
    TEST_ASSERT_EQUAL_UINT(254, MEC_COBS_MAX_ENC(253));
    TEST_ASSERT_EQUAL_UINT(256, MEC_COBS_MAX_ENC(254));
    TEST_ASSERT_EQUAL_UINT(258, MEC_COBS_MAX_ENC(MEC_FRAME_MAX_LEN));
    TEST_ASSERT_TRUE(MEC_COBS_MAX_ENC(MEC_FRAME_MAX_LEN) + 1U <= 259U);
}

static void test_error_codes_are_negative_and_distinct(void)
{
    const int codes[] = { MEC_COBS_ERR_INVAL, MEC_COBS_ERR_NOSPC, MEC_COBS_ERR_ZERO,
                          MEC_COBS_ERR_TRUNC };
    for (size_t i = 0; i < 4; i++) {
        TEST_ASSERT_TRUE(codes[i] < 0);
        for (size_t j = i + 1; j < 4; j++)
            TEST_ASSERT_NOT_EQUAL(codes[i], codes[j]);
    }
}

// ---------------------------------------------------------------------------
// Known encodings
// ---------------------------------------------------------------------------

// Every §15 frame encodes to the UART bytes in the spec and decodes back.
static void test_spec_vectors(void)
{
    for (size_t i = 0; i < NUM_VECTORS; i++) {
        const struct vector *v = &vectors[i];
        check_both_ways(v->frame, v->frame_n, v->cobs, v->cobs_n, v->name);
    }
}

// Small examples from the COBS paper / common reference tables.
static void test_small_examples(void)
{
    static const struct {
        const char *name;
        uint8_t in[8];
        size_t n;
        uint8_t out[8];
        size_t out_n;
    } ex[] = {
        { "empty", { 0 }, 0, { 0x01 }, 1 },
        { "00", { 0x00 }, 1, { 0x01, 0x01 }, 2 },
        { "00 00", { 0x00, 0x00 }, 2, { 0x01, 0x01, 0x01 }, 3 },
        { "00 11 00", { 0x00, 0x11, 0x00 }, 3, { 0x01, 0x02, 0x11, 0x01 }, 4 },
        { "11 22 00 33", { 0x11, 0x22, 0x00, 0x33 }, 4, { 0x03, 0x11, 0x22, 0x02, 0x33 }, 5 },
        { "11 22 33 44", { 0x11, 0x22, 0x33, 0x44 }, 4, { 0x05, 0x11, 0x22, 0x33, 0x44 }, 5 },
        { "11 00 00 00", { 0x11, 0x00, 0x00, 0x00 }, 4, { 0x02, 0x11, 0x01, 0x01, 0x01 }, 5 },
        { "single 01", { 0x01 }, 1, { 0x02, 0x01 }, 2 },
        { "trailing 00", { 0x11, 0x00 }, 2, { 0x02, 0x11, 0x01 }, 3 },
    };

    for (size_t i = 0; i < sizeof ex / sizeof ex[0]; i++)
        check_both_ways(ex[i].in, ex[i].n, ex[i].out, ex[i].out_n, ex[i].name);
}

// The 254-byte block boundary, where most COBS bugs live.
static void test_block_boundaries(void)
{
    uint8_t in[300];
    uint8_t want[310];

    // 01 .. FE (254 non-zero bytes) -> FF 01 .. FE (canonical, no extra 01).
    for (size_t i = 0; i < 254; i++)
        in[i] = (uint8_t)(i + 1);
    want[0] = 0xFF;
    memcpy(want + 1, in, 254);
    check_both_ways(in, 254, want, 255, "01..FE");

    // 00 01 .. FE (255 bytes) -> 01 FF 01 .. FE
    in[0] = 0x00;
    for (size_t i = 1; i < 255; i++)
        in[i] = (uint8_t)i;
    want[0] = 0x01;
    want[1] = 0xFF;
    memcpy(want + 2, in + 1, 254);
    check_both_ways(in, 255, want, 256, "00 01..FE");

    // 01 .. FF (255 non-zero bytes) -> FF 01 .. FE 02 FF
    for (size_t i = 0; i < 255; i++)
        in[i] = (uint8_t)(i + 1);
    want[0] = 0xFF;
    memcpy(want + 1, in, 254);
    want[255] = 0x02;
    want[256] = 0xFF;
    check_both_ways(in, 255, want, 257, "01..FF");

    // 02 .. FF 00 (255 bytes) -> FF 02 .. FF 01 01
    for (size_t i = 0; i < 254; i++)
        in[i] = (uint8_t)(i + 2);
    in[254] = 0x00;
    want[0] = 0xFF;
    memcpy(want + 1, in, 254);
    want[255] = 0x01;
    want[256] = 0x01;
    check_both_ways(in, 255, want, 257, "02..FF 00");

    // 03 .. FF 00 01 (255 bytes) -> FE 03 .. FF 02 01
    for (size_t i = 0; i < 253; i++)
        in[i] = (uint8_t)(i + 3);
    in[253] = 0x00;
    in[254] = 0x01;
    want[0] = 0xFE;
    memcpy(want + 1, in, 253);
    want[254] = 0x02;
    want[255] = 0x01;
    check_both_ways(in, 255, want, 256, "03..FF 00 01");

    // 253 non-zero bytes -> one block with code FE.
    memset(in, 0x55, 253);
    want[0] = 0xFE;
    memset(want + 1, 0x55, 253);
    check_both_ways(in, 253, want, 254, "253 x 55");
}

// §15: a chunk of 300 non-zero bytes. Encodes to FF + 254 bytes, then 2F
// + 46 bytes, which is exactly MEC_COBS_MAX_ENC(300).
static void test_300_nonzero_bytes(void)
{
    uint8_t in[300];
    uint8_t want[MEC_COBS_MAX_ENC(300)];
    for (size_t i = 0; i < sizeof in; i++)
        in[i] = (uint8_t)(i % 255 + 1);

    want[0] = 0xFF;
    memcpy(want + 1, in, 254);
    want[255] = 0x2F;
    memcpy(want + 256, in + 254, 46);

    TEST_ASSERT_EQUAL_UINT(302, sizeof want);
    check_both_ways(in, sizeof in, want, sizeof want, "300 non-zero");
}

// ---------------------------------------------------------------------------
// Encode
// ---------------------------------------------------------------------------

// The encoded data never contains 0x00, so the delimiter is unambiguous.
static void test_encode_output_has_no_zero(void)
{
    uint8_t in[600];
    uint8_t out[MEC_COBS_MAX_ENC(600)];

    for (size_t n = 0; n <= sizeof in; n++) {
        // Mix of all-zero, all-non-zero and random inputs.
        for (size_t i = 0; i < n; i++) {
            switch (n % 3) {
            case 0:
                in[i] = 0x00;
                break;
            case 1:
                in[i] = (uint8_t)(rng() % 255 + 1);
                break;
            default:
                in[i] = (uint8_t)rng();
                break;
            }
        }
        int r = mec_cobs_encode(in, n, out, sizeof out);
        TEST_ASSERT_TRUE(r > 0);
        for (int i = 0; i < r; i++)
            TEST_ASSERT_NOT_EQUAL_MESSAGE(0, out[i], "0x00 in encoded output");
    }
}

// Worst-case size: non-zero input of every length up to 1000 bytes fits in
// MEC_COBS_MAX_ENC(n), and matches the reference encoder.
static void test_encode_worst_case_size(void)
{
    static uint8_t in[1000];
    static uint8_t want[MEC_COBS_MAX_ENC(1000)];
    static uint8_t got[MEC_COBS_MAX_ENC(1000)];

    for (size_t i = 0; i < sizeof in; i++)
        in[i] = (uint8_t)(i % 255 + 1);

    for (size_t n = 0; n <= sizeof in; n++) {
        size_t want_n = ref_encode(in, n, want);
        TEST_ASSERT_TRUE(want_n <= MEC_COBS_MAX_ENC(n));

        int r = encode_exact(in, n, got, MEC_COBS_MAX_ENC(n));
        TEST_ASSERT_EQUAL_INT((int)want_n, r);
        TEST_ASSERT_EQUAL_HEX8_ARRAY(want, got, want_n);
    }
}

// A buffer one byte too small is refused, with nothing written past its
// end (heap block of exactly cap bytes). Exactly the right size works.
static void test_encode_rejects_small_buffer(void)
{
    const struct vector *v = gpio_set;

    for (size_t cap = 0; cap < v->cobs_n; cap++)
        TEST_ASSERT_EQUAL_INT(MEC_COBS_ERR_NOSPC, encode_exact(v->frame, v->frame_n, NULL, cap));

    uint8_t got[32];
    TEST_ASSERT_EQUAL_INT((int)v->cobs_n, encode_exact(v->frame, v->frame_n, got, v->cobs_n));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(v->cobs, got, v->cobs_n);
}

// Same check at the 254-byte block boundary.
static void test_encode_rejects_small_buffer_at_boundary(void)
{
    uint8_t in[255];
    for (size_t i = 0; i < sizeof in; i++)
        in[i] = (uint8_t)(i + 1); // 01 .. FF -> 257 bytes

    TEST_ASSERT_EQUAL_INT(MEC_COBS_ERR_NOSPC, encode_exact(in, sizeof in, NULL, 256));
    TEST_ASSERT_EQUAL_INT(MEC_COBS_ERR_NOSPC, encode_exact(in, 254, NULL, 254));
    TEST_ASSERT_EQUAL_INT(MEC_COBS_ERR_NOSPC, encode_exact(in, 0, NULL, 0));
}

// Encode writes only the bytes it returns and leaves the rest alone.
static void test_encode_writes_only_the_output(void)
{
    uint8_t buf[64];
    memset(buf, 0xEE, sizeof buf);

    int r = mec_cobs_encode(gpio_set->frame, gpio_set->frame_n, buf, sizeof buf);
    TEST_ASSERT_EQUAL_INT((int)gpio_set->cobs_n, r);
    for (size_t i = gpio_set->cobs_n; i < sizeof buf; i++)
        TEST_ASSERT_EQUAL_HEX8(0xEE, buf[i]);
}

// The input is const and must not be modified.
static void test_encode_does_not_modify_input(void)
{
    uint8_t in[20];
    uint8_t out[32];
    memcpy(in, gpio_set->frame, sizeof in);

    mec_cobs_encode(in, sizeof in, out, sizeof out);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(gpio_set->frame, in, sizeof in);
}

static void test_encode_null_arguments(void)
{
    uint8_t in[4] = { 1, 2, 3, 4 };
    uint8_t out[8];

    TEST_ASSERT_EQUAL_INT(MEC_COBS_ERR_INVAL, mec_cobs_encode(NULL, sizeof in, out, sizeof out));
    TEST_ASSERT_EQUAL_INT(MEC_COBS_ERR_INVAL, mec_cobs_encode(in, sizeof in, NULL, sizeof out));
}

// ---------------------------------------------------------------------------
// Decode
// ---------------------------------------------------------------------------

// A decoded buffer one byte too small is refused (heap block of exactly
// cap bytes, so a write past the end is caught). Exactly the right size
// works.
static void test_decode_rejects_small_buffer(void)
{
    const struct vector *v = gpio_set;

    for (size_t cap = 0; cap < v->frame_n; cap++)
        TEST_ASSERT_EQUAL_INT(MEC_COBS_ERR_NOSPC, decode_exact(v->cobs, v->cobs_n, NULL, cap));

    uint8_t got[32];
    TEST_ASSERT_EQUAL_INT((int)v->frame_n, decode_exact(v->cobs, v->cobs_n, got, v->frame_n));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(v->frame, got, v->frame_n);
}

// Decode writes only the bytes it returns.
static void test_decode_writes_only_the_output(void)
{
    uint8_t buf[64];
    memset(buf, 0xEE, sizeof buf);

    int r = mec_cobs_decode(gpio_set->cobs, gpio_set->cobs_n, buf, sizeof buf);
    TEST_ASSERT_EQUAL_INT((int)gpio_set->frame_n, r);
    for (size_t i = gpio_set->frame_n; i < sizeof buf; i++)
        TEST_ASSERT_EQUAL_HEX8(0xEE, buf[i]);
}

// A 0x00 anywhere in the chunk is an error: it can only be a delimiter.
static void test_decode_rejects_zero_byte(void)
{
    const struct vector *v = gpio_set;
    uint8_t in[32];
    uint8_t out[32];

    for (size_t pos = 0; pos < v->cobs_n; pos++) {
        memcpy(in, v->cobs, v->cobs_n);
        in[pos] = 0x00;
        TEST_ASSERT_EQUAL_INT_MESSAGE(
            MEC_COBS_ERR_ZERO, decode_exact(in, v->cobs_n, out, sizeof out), "0x00 inside chunk");
    }
}

// The delimiter is not part of the chunk handed to decode (§7.2: the
// receiver collects bytes *until* 0x00).
static void test_decode_rejects_trailing_delimiter(void)
{
    const struct vector *v = gpio_set;
    uint8_t in[32];
    uint8_t out[32];

    memcpy(in, v->cobs, v->cobs_n);
    in[v->cobs_n] = 0x00;
    TEST_ASSERT_EQUAL_INT(MEC_COBS_ERR_ZERO, decode_exact(in, v->cobs_n + 1, out, sizeof out));
}

// §7.2: "a COBS code byte pointing past the end" is an error.
static void test_decode_rejects_code_past_end(void)
{
    static const struct {
        const char *name;
        uint8_t in[8];
        size_t n;
    } bad[] = {
        { "02", { 0x02 }, 1 },
        { "05 11 22 33", { 0x05, 0x11, 0x22, 0x33 }, 4 },
        { "02 11 03 22", { 0x02, 0x11, 0x03, 0x22 }, 4 },
        { "FF 11", { 0xFF, 0x11 }, 2 },
    };
    uint8_t out[300];

    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++)
        TEST_ASSERT_EQUAL_INT_MESSAGE(
            MEC_COBS_ERR_TRUNC, decode_exact(bad[i].in, bad[i].n, out, sizeof out), bad[i].name);
}

// Cutting a valid encoding in the middle of a block must give TRUNC, and
// the decoder must not read past the shortened input (exact heap block).
static void test_decode_rejects_every_truncation_inside_a_block(void)
{
    for (size_t vi = 0; vi < NUM_VECTORS; vi++) {
        const struct vector *v = &vectors[vi];

        // Mark where each block ends: a cut there leaves a valid encoding.
        uint8_t block_end[32] = { 0 };
        for (size_t p = 0; p < v->cobs_n; p += v->cobs[p])
            block_end[p + v->cobs[p]] = 1;

        uint8_t out[32];
        for (size_t cut = 1; cut < v->cobs_n; cut++) {
            if (block_end[cut])
                continue;
            TEST_ASSERT_EQUAL_INT_MESSAGE(MEC_COBS_ERR_TRUNC,
                                          decode_exact(v->cobs, cut, out, sizeof out), v->name);
        }
    }
}

// The 0xFF block at the end of a long run, cut short.
static void test_decode_rejects_truncated_long_block(void)
{
    uint8_t in[255];
    uint8_t out[300];
    in[0] = 0xFF;
    for (size_t i = 1; i < sizeof in; i++)
        in[i] = (uint8_t)i;

    TEST_ASSERT_EQUAL_INT(254, decode_exact(in, 255, out, sizeof out));
    for (size_t cut = 1; cut < 255; cut++)
        TEST_ASSERT_EQUAL_INT(MEC_COBS_ERR_TRUNC, decode_exact(in, cut, out, sizeof out));
}

static void test_decode_does_not_modify_input(void)
{
    uint8_t in[32];
    uint8_t out[32];
    memcpy(in, gpio_set->cobs, gpio_set->cobs_n);

    mec_cobs_decode(in, gpio_set->cobs_n, out, sizeof out);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(gpio_set->cobs, in, gpio_set->cobs_n);
}

static void test_decode_null_arguments(void)
{
    uint8_t out[32];

    TEST_ASSERT_EQUAL_INT(MEC_COBS_ERR_INVAL,
                          mec_cobs_decode(NULL, gpio_set->cobs_n, out, sizeof out));
    TEST_ASSERT_EQUAL_INT(MEC_COBS_ERR_INVAL,
                          mec_cobs_decode(gpio_set->cobs, gpio_set->cobs_n, NULL, sizeof out));
}

// ---------------------------------------------------------------------------
// Round trip
// ---------------------------------------------------------------------------

// Random data of random length (with zero-heavy and zero-free cases) must
// encode like the reference encoder and decode back to itself.
static void test_roundtrip_random(void)
{
    static uint8_t in[800];
    static uint8_t want[MEC_COBS_MAX_ENC(800)];
    static uint8_t enc[MEC_COBS_MAX_ENC(800)];
    static uint8_t dec[800];

    for (int iter = 0; iter < 2000; iter++) {
        size_t n = rng() % (sizeof in + 1);
        uint32_t mode = rng() % 3;
        for (size_t i = 0; i < n; i++) {
            uint8_t b = (uint8_t)rng();
            if (mode == 0 && (rng() & 3) == 0)
                b = 0x00; // ~25 % zeros
            else if (mode == 1 && b == 0)
                b = 0x01; // no zeros at all
            in[i] = b;
        }

        size_t want_n = ref_encode(in, n, want);

        int r = mec_cobs_encode(in, n, enc, sizeof enc);
        TEST_ASSERT_EQUAL_INT((int)want_n, r);
        TEST_ASSERT_EQUAL_HEX8_ARRAY(want, enc, want_n);

        TEST_ASSERT_EQUAL_INT((int)n, decode_exact(enc, (size_t)r, dec, sizeof dec));
        if (n)
            TEST_ASSERT_EQUAL_HEX8_ARRAY(in, dec, n);
    }
}

// ---------------------------------------------------------------------------
// UART framing end to end (§7.2 with §5 frames)
// ---------------------------------------------------------------------------

// mec_frame_encode -> mec_cobs_encode gives the UART bytes from §15.
static void test_uart_build_spec_vectors(void)
{
    for (size_t i = 0; i < NUM_VECTORS; i++) {
        const struct vector *v = &vectors[i];
        mec_frame_t f;
        TEST_ASSERT_EQUAL_INT_MESSAGE(MEC_FRAME_OK,
                                      mec_frame_decode(v->frame, v->frame_n, v->sof, &f), v->name);

        uint8_t raw[MEC_FRAME_MAX_LEN];
        int n = mec_frame_encode(&f, raw, sizeof raw);
        TEST_ASSERT_EQUAL_INT_MESSAGE((int)v->frame_n, n, v->name);

        uint8_t wire[MEC_COBS_MAX_ENC(MEC_FRAME_MAX_LEN)];
        int w = mec_cobs_encode(raw, (uint64_t)n, wire, sizeof wire);
        TEST_ASSERT_EQUAL_INT_MESSAGE((int)v->cobs_n, w, v->name);
        TEST_ASSERT_EQUAL_HEX8_ARRAY_MESSAGE(v->cobs, wire, v->cobs_n, v->name);
    }
}

// The §15 UART bytes COBS-decode to a frame that passes §5.3 validation.
static void test_uart_parse_spec_vectors(void)
{
    for (size_t i = 0; i < NUM_VECTORS; i++) {
        const struct vector *v = &vectors[i];
        uint8_t raw[MEC_FRAME_MAX_LEN];

        int n = decode_exact(v->cobs, v->cobs_n, raw, sizeof raw);
        TEST_ASSERT_EQUAL_INT_MESSAGE((int)v->frame_n, n, v->name);

        mec_frame_t f;
        TEST_ASSERT_EQUAL_INT_MESSAGE(MEC_FRAME_OK, mec_frame_decode(raw, (uint64_t)n, v->sof, &f),
                                      v->name);
    }
}

// The largest frame (256 bytes, worst case: no zeros) fits in 258 bytes,
// i.e. within the 259-byte receive chunk limit of §7.2 with the delimiter.
static void test_uart_max_frame_fits_chunk_limit(void)
{
    mec_frame_t f;
    memset(&f, 0, sizeof f);
    f.sof = MEC_FRAME_SOF_REQ;
    f.cmd = 0x42;
    f.seq = 7;
    f.len = MEC_FRAME_MAX_PAYLOAD;
    for (size_t i = 0; i < f.len; i++)
        f.payload[i] = (uint8_t)(i % 255 + 1);

    uint8_t raw[MEC_FRAME_MAX_LEN];
    TEST_ASSERT_EQUAL_INT(256, mec_frame_encode(&f, raw, sizeof raw));

    uint8_t wire[MEC_COBS_MAX_ENC(MEC_FRAME_MAX_LEN)];
    int w = mec_cobs_encode(raw, 256, wire, sizeof wire);
    TEST_ASSERT_TRUE(w > 0);
    TEST_ASSERT_TRUE(w + 1 <= 259);

    uint8_t back[MEC_FRAME_MAX_LEN];
    TEST_ASSERT_EQUAL_INT(256, decode_exact(wire, (size_t)w, back, sizeof back));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(raw, back, 256);
}

// ---------------------------------------------------------------------------

int main(void)
{
    UNITY_BEGIN();

    RUN_TEST(test_max_enc_macro);
    RUN_TEST(test_error_codes_are_negative_and_distinct);

    RUN_TEST(test_spec_vectors);
    RUN_TEST(test_small_examples);
    RUN_TEST(test_block_boundaries);
    RUN_TEST(test_300_nonzero_bytes);

    RUN_TEST(test_encode_output_has_no_zero);
    RUN_TEST(test_encode_worst_case_size);
    RUN_TEST(test_encode_rejects_small_buffer);
    RUN_TEST(test_encode_rejects_small_buffer_at_boundary);
    RUN_TEST(test_encode_writes_only_the_output);
    RUN_TEST(test_encode_does_not_modify_input);
    RUN_TEST(test_encode_null_arguments);

    RUN_TEST(test_decode_rejects_small_buffer);
    RUN_TEST(test_decode_writes_only_the_output);
    RUN_TEST(test_decode_rejects_zero_byte);
    RUN_TEST(test_decode_rejects_trailing_delimiter);
    RUN_TEST(test_decode_rejects_code_past_end);
    RUN_TEST(test_decode_rejects_every_truncation_inside_a_block);
    RUN_TEST(test_decode_rejects_truncated_long_block);
    RUN_TEST(test_decode_does_not_modify_input);
    RUN_TEST(test_decode_null_arguments);

    RUN_TEST(test_roundtrip_random);

    RUN_TEST(test_uart_build_spec_vectors);
    RUN_TEST(test_uart_parse_spec_vectors);
    RUN_TEST(test_uart_max_frame_fits_chunk_limit);

    return UNITY_END();
}
