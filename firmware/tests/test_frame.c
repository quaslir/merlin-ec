// SPDX-License-Identifier: MIT

#include "unity.h"

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "merlin/crc32.h"
#include "merlin/frame.h"

// ---------------------------------------------------------------------------
// Test vectors from protocol.md §15
// ---------------------------------------------------------------------------

struct vector {
    const char *name;
    uint8_t sof, cmd, seq, status, flags;
    uint16_t len;
    uint8_t payload[8];
    uint8_t bytes[20]; // the complete frame on the wire
    size_t size;       // 12 + len
};

static const struct vector vectors[] = {
    { "1 GET_VERSION request",
      0x5A,
      0x01,
      1,
      0x00,
      0x00,
      0,
      { 0 },
      { 0x5A, 0x01, 0x01, 0x01, 0x00, 0x00, 0x00, 0x00, 0xC6, 0xC1, 0x8F, 0xF1 },
      12 },
    { "2 IDLE placeholder",
      0xA5,
      0x00,
      0,
      0x02,
      0x03,
      0,
      { 0 },
      { 0xA5, 0x01, 0x00, 0x00, 0x02, 0x03, 0x00, 0x00, 0xE7, 0x4B, 0xB7, 0x89 },
      12 },
    { "3 GPIO_SET request",
      0x5A,
      0x13,
      2,
      0x00,
      0x00,
      8,
      { 1, 0, 0, 0, 1, 0, 0, 0 },
      { 0x5A, 0x01, 0x13, 0x02, 0x00, 0x00, 0x08, 0x00, 0x01, 0x00,
        0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x06, 0x69, 0xE4, 0x74 },
      20 },
    { "4 IN_PROGRESS placeholder",
      0xA5,
      0x13,
      2,
      0x01,
      0x00,
      0,
      { 0 },
      { 0xA5, 0x01, 0x13, 0x02, 0x01, 0x00, 0x00, 0x00, 0x05, 0x79, 0xC6, 0x66 },
      12 },
    { "5 GPIO_SET response OK",
      0xA5,
      0x13,
      2,
      0x00,
      0x00,
      0,
      { 0 },
      { 0xA5, 0x01, 0x13, 0x02, 0x00, 0x00, 0x00, 0x00, 0x60, 0x1E, 0x7A, 0xDE },
      12 },
    { "6 IRQ_ACK request",
      0x5A,
      0x21,
      3,
      0x00,
      0x00,
      8,
      { 2, 0, 0, 0, 2, 0, 0, 0 },
      { 0x5A, 0x01, 0x21, 0x03, 0x00, 0x00, 0x08, 0x00, 0x02, 0x00,
        0x00, 0x00, 0x02, 0x00, 0x00, 0x00, 0x97, 0x98, 0xF0, 0x7F },
      20 },
};

#define NUM_VECTORS (sizeof vectors / sizeof vectors[0])

// The vector that §15 asks us to bit-flip.
static const struct vector *const gpio_set = &vectors[2];

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

// Fill a mec_frame_t from a vector.
static mec_frame_t frame_from_vector(const struct vector *v)
{
    mec_frame_t f;
    memset(&f, 0, sizeof f);
    f.sof = v->sof;
    f.cmd = v->cmd;
    f.seq = v->seq;
    f.status = v->status;
    f.flags = v->flags;
    f.len = v->len;
    memcpy(f.payload, v->payload, v->len);
    return f;
}

// Build a frame by hand, following §5.1 byte by byte. Any ver and len are
// allowed (so we can make invalid frames); the CRC is always made valid.
// Returns the frame size, 12 + len.
static size_t build_frame(uint8_t *out, uint8_t sof, uint8_t ver, uint8_t cmd, uint8_t seq,
                          uint8_t status, uint8_t flags, uint16_t len, const uint8_t *payload)
{
    out[0] = sof;
    out[1] = ver;
    out[2] = cmd;
    out[3] = seq;
    out[4] = status;
    out[5] = flags;
    out[6] = (uint8_t)(len & 0xFF);
    out[7] = (uint8_t)(len >> 8);
    if (len)
        memcpy(out + 8, payload, len);

    uint32_t crc = mec_crc32(out, 8U + len);
    out[8 + len + 0] = (uint8_t)(crc >> 0);
    out[8 + len + 1] = (uint8_t)(crc >> 8);
    out[8 + len + 2] = (uint8_t)(crc >> 16);
    out[8 + len + 3] = (uint8_t)(crc >> 24);
    return 12U + len;
}

// Decode a copy of the bytes placed in a heap block of exactly n bytes, so
// AddressSanitizer reports any read past the end.
static int decode_exact(const uint8_t *bytes, size_t n, uint8_t exp_sof, mec_frame_t *out)
{
    uint8_t *p = malloc(n ? n : 1);
    TEST_ASSERT_NOT_NULL(p);
    memcpy(p, bytes, n);
    int r = mec_frame_decode(p, n, exp_sof, out);
    free(p);
    return r;
}

static void assert_frame_equal(const mec_frame_t *want, const mec_frame_t *got)
{
    TEST_ASSERT_EQUAL_HEX8(want->sof, got->sof);
    TEST_ASSERT_EQUAL_HEX8(want->cmd, got->cmd);
    TEST_ASSERT_EQUAL_HEX8(want->seq, got->seq);
    TEST_ASSERT_EQUAL_HEX8(want->status, got->status);
    TEST_ASSERT_EQUAL_HEX8(want->flags, got->flags);
    TEST_ASSERT_EQUAL_UINT16(want->len, got->len);
    if (want->len)
        TEST_ASSERT_EQUAL_HEX8_ARRAY(want->payload, got->payload, want->len);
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
// Constants (§5.1)
// ---------------------------------------------------------------------------

static void test_constants_match_spec(void)
{
    TEST_ASSERT_EQUAL_HEX8(0x5A, MEC_FRAME_SOF_REQ);
    TEST_ASSERT_EQUAL_HEX8(0xA5, MEC_FRAME_SOF_RESP);
    TEST_ASSERT_EQUAL_UINT(1, MEC_PROTO_MAJOR);
    TEST_ASSERT_EQUAL_UINT(8, MEC_FRAME_HDR_LEN);
    TEST_ASSERT_EQUAL_UINT(4, MEC_FRAME_CRC_LEN);
    TEST_ASSERT_EQUAL_UINT(256, MEC_FRAME_MAX_LEN);
    TEST_ASSERT_EQUAL_UINT(244, MEC_FRAME_MAX_PAYLOAD);
}

// ---------------------------------------------------------------------------
// Encode
// ---------------------------------------------------------------------------

// Every §15 vector must encode to exactly the bytes in the spec.
static void test_encode_spec_vectors(void)
{
    for (size_t i = 0; i < NUM_VECTORS; i++) {
        const struct vector *v = &vectors[i];
        mec_frame_t f = frame_from_vector(v);
        uint8_t buf[MEC_FRAME_MAX_LEN];

        int n = mec_frame_encode(&f, buf, sizeof buf);

        TEST_ASSERT_EQUAL_INT_MESSAGE((int)v->size, n, v->name);
        TEST_ASSERT_EQUAL_HEX8_ARRAY_MESSAGE(v->bytes, buf, v->size, v->name);
    }
}

// A full 244-byte payload gives a 256-byte frame that matches the
// hand-built one.
static void test_encode_max_payload(void)
{
    mec_frame_t f;
    memset(&f, 0, sizeof f);
    f.sof = MEC_FRAME_SOF_REQ;
    f.cmd = 0x42;
    f.seq = 7;
    f.len = MEC_FRAME_MAX_PAYLOAD;
    for (size_t i = 0; i < f.len; i++)
        f.payload[i] = (uint8_t)i;

    uint8_t want[MEC_FRAME_MAX_LEN];
    build_frame(want, f.sof, 1, f.cmd, f.seq, 0, 0, f.len, f.payload);

    uint8_t buf[MEC_FRAME_MAX_LEN];
    TEST_ASSERT_EQUAL_INT(256, mec_frame_encode(&f, buf, sizeof buf));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(want, buf, 256);
}

// len = 245 is one byte too many.
static void test_encode_rejects_len_over_max(void)
{
    mec_frame_t f;
    memset(&f, 0, sizeof f);
    f.sof = MEC_FRAME_SOF_REQ;
    f.len = MEC_FRAME_MAX_PAYLOAD + 1;

    uint8_t buf[512];
    TEST_ASSERT_EQUAL_INT(MEC_FRAME_ERR_LEN, mec_frame_encode(&f, buf, sizeof buf));
}

// A buffer one byte too small must be refused, and nothing may be written
// past its end (the heap block is exactly cap bytes, so ASan would catch it).
static void test_encode_rejects_small_buffer(void)
{
    mec_frame_t f = frame_from_vector(gpio_set); // 20-byte frame

    for (size_t cap = 0; cap < gpio_set->size; cap++) {
        uint8_t *buf = malloc(cap ? cap : 1);
        TEST_ASSERT_NOT_NULL(buf);
        TEST_ASSERT_EQUAL_INT(MEC_FRAME_ERR_NOSPC, mec_frame_encode(&f, buf, cap));
        free(buf);
    }

    // Exactly the right size works.
    uint8_t *buf = malloc(gpio_set->size);
    TEST_ASSERT_NOT_NULL(buf);
    TEST_ASSERT_EQUAL_INT((int)gpio_set->size, mec_frame_encode(&f, buf, gpio_set->size));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(gpio_set->bytes, buf, gpio_set->size);
    free(buf);
}

// Encode writes 12 + len bytes and leaves the rest of the buffer alone.
static void test_encode_writes_only_the_frame(void)
{
    mec_frame_t f = frame_from_vector(gpio_set);
    uint8_t buf[64];
    memset(buf, 0xEE, sizeof buf);

    TEST_ASSERT_EQUAL_INT((int)gpio_set->size, mec_frame_encode(&f, buf, sizeof buf));
    for (size_t i = gpio_set->size; i < sizeof buf; i++)
        TEST_ASSERT_EQUAL_HEX8(0xEE, buf[i]);
}

static void test_encode_null_arguments(void)
{
    mec_frame_t f = frame_from_vector(gpio_set);
    uint8_t buf[MEC_FRAME_MAX_LEN];

    TEST_ASSERT_EQUAL_INT(MEC_FRAME_ERR_INVAL, mec_frame_encode(NULL, buf, sizeof buf));
    TEST_ASSERT_EQUAL_INT(MEC_FRAME_ERR_INVAL, mec_frame_encode(&f, NULL, sizeof buf));
}

// ---------------------------------------------------------------------------
// Decode: valid frames
// ---------------------------------------------------------------------------

// Every §15 vector must decode to the fields it was made from.
static void test_decode_spec_vectors(void)
{
    for (size_t i = 0; i < NUM_VECTORS; i++) {
        const struct vector *v = &vectors[i];
        mec_frame_t want = frame_from_vector(v);
        mec_frame_t got;

        TEST_ASSERT_EQUAL_INT_MESSAGE(MEC_FRAME_OK, decode_exact(v->bytes, v->size, v->sof, &got),
                                      v->name);
        assert_frame_equal(&want, &got);
    }
}

// Zero padding after the CRC is allowed (§5.1) and is not part of the CRC.
static void test_decode_ignores_padding(void)
{
    uint8_t buf[MEC_FRAME_MAX_LEN];
    memset(buf, 0, sizeof buf);
    memcpy(buf, gpio_set->bytes, gpio_set->size);

    mec_frame_t want = frame_from_vector(gpio_set);
    mec_frame_t got;
    TEST_ASSERT_EQUAL_INT(MEC_FRAME_OK, decode_exact(buf, sizeof buf, MEC_FRAME_SOF_REQ, &got));
    assert_frame_equal(&want, &got);
}

// len is little-endian (§2): bytes F4 00 mean 244.
static void test_decode_len_is_little_endian(void)
{
    uint8_t payload[MEC_FRAME_MAX_PAYLOAD] = { 0 };
    uint8_t buf[MEC_FRAME_MAX_LEN];
    size_t n = build_frame(buf, MEC_FRAME_SOF_REQ, 1, 0x01, 0, 0, 0, 244, payload);

    mec_frame_t got;
    TEST_ASSERT_EQUAL_INT(MEC_FRAME_OK, decode_exact(buf, n, MEC_FRAME_SOF_REQ, &got));
    TEST_ASSERT_EQUAL_UINT16(244, got.len);
}

// ---------------------------------------------------------------------------
// Decode: each validation rule of §5.3
// ---------------------------------------------------------------------------

// Rule 1: sof must match the expected direction.
static void test_decode_rejects_wrong_sof(void)
{
    mec_frame_t got;

    // A request read where a response is expected (loopback) and vice versa.
    TEST_ASSERT_EQUAL_INT(MEC_FRAME_ERR_SOF,
                          decode_exact(vectors[0].bytes, 12, MEC_FRAME_SOF_RESP, &got));
    TEST_ASSERT_EQUAL_INT(MEC_FRAME_ERR_SOF,
                          decode_exact(vectors[1].bytes, 12, MEC_FRAME_SOF_REQ, &got));

    // Stuck MISO line: all 0x00 or all 0xFF.
    uint8_t zeros[12], ones[12];
    memset(zeros, 0x00, sizeof zeros);
    memset(ones, 0xFF, sizeof ones);
    TEST_ASSERT_EQUAL_INT(MEC_FRAME_ERR_SOF,
                          decode_exact(zeros, sizeof zeros, MEC_FRAME_SOF_RESP, &got));
    TEST_ASSERT_EQUAL_INT(MEC_FRAME_ERR_SOF,
                          decode_exact(ones, sizeof ones, MEC_FRAME_SOF_RESP, &got));
}

// Rule 2: ver must be 1. The CRC is valid, so only ver is wrong.
static void test_decode_rejects_wrong_version(void)
{
    const uint8_t bad[] = { 0, 2, 0xFF };
    for (size_t i = 0; i < sizeof bad; i++) {
        uint8_t buf[12];
        size_t n = build_frame(buf, MEC_FRAME_SOF_REQ, bad[i], 0x01, 1, 0, 0, 0, NULL);
        mec_frame_t got;
        TEST_ASSERT_EQUAL_INT(MEC_FRAME_ERR_VER, decode_exact(buf, n, MEC_FRAME_SOF_REQ, &got));
    }
}

// Rule 3: len must be <= 244. §15: "len = 245 must give BAD_FRAME".
static void test_decode_rejects_len_over_max(void)
{
    uint8_t payload[MEC_FRAME_MAX_PAYLOAD + 1] = { 0 };
    uint8_t buf[MEC_FRAME_MAX_LEN + 1];
    size_t n = build_frame(buf, MEC_FRAME_SOF_REQ, 1, 0x01, 1, 0, 0, 245, payload);

    mec_frame_t got;
    TEST_ASSERT_EQUAL_INT(MEC_FRAME_ERR_LEN, decode_exact(buf, n, MEC_FRAME_SOF_REQ, &got));
}

// Rule 4: at least 12 + len bytes. §15: "truncation at every length must be
// rejected".
static void test_decode_rejects_every_truncation(void)
{
    for (size_t n = 0; n < gpio_set->size; n++) {
        mec_frame_t got;
        int r = decode_exact(gpio_set->bytes, n, MEC_FRAME_SOF_REQ, &got);
        TEST_ASSERT_NOT_EQUAL_MESSAGE(MEC_FRAME_OK, r, "truncated frame accepted");
        // Once the header is complete the only problem left is the length.
        if (n >= MEC_FRAME_HDR_LEN)
            TEST_ASSERT_EQUAL_INT(MEC_FRAME_ERR_SHORT, r);
    }
}

// Rule 5: the CRC must match. §15: "every single-bit flip of vector 3 must
// be rejected".
static void test_decode_rejects_every_bit_flip(void)
{
    uint8_t buf[20];
    memcpy(buf, gpio_set->bytes, sizeof buf);

    for (size_t bit = 0; bit < sizeof buf * 8; bit++) {
        buf[bit / 8] ^= (uint8_t)(1U << (bit % 8));

        mec_frame_t got;
        int r = decode_exact(buf, sizeof buf, MEC_FRAME_SOF_REQ, &got);
        TEST_ASSERT_NOT_EQUAL_MESSAGE(MEC_FRAME_OK, r, "bit flip accepted");

        buf[bit / 8] ^= (uint8_t)(1U << (bit % 8)); // undo
    }
}

// A flip in the payload or CRC (not in a checked header field) is a CRC error.
static void test_decode_payload_flip_is_crc_error(void)
{
    uint8_t buf[20];
    memcpy(buf, gpio_set->bytes, sizeof buf);
    buf[10] ^= 0x01; // payload byte
    mec_frame_t got;
    TEST_ASSERT_EQUAL_INT(MEC_FRAME_ERR_CRC,
                          decode_exact(buf, sizeof buf, MEC_FRAME_SOF_REQ, &got));

    memcpy(buf, gpio_set->bytes, sizeof buf);
    buf[19] ^= 0x80; // last CRC byte
    TEST_ASSERT_EQUAL_INT(MEC_FRAME_ERR_CRC,
                          decode_exact(buf, sizeof buf, MEC_FRAME_SOF_REQ, &got));
}

// The CRC is stored little-endian (§6): the same value big-endian is wrong.
static void test_decode_rejects_big_endian_crc(void)
{
    uint8_t buf[12];
    memcpy(buf, vectors[0].bytes, sizeof buf);
    // Reverse the 4 CRC bytes.
    uint8_t t = buf[8];
    buf[8] = buf[11];
    buf[11] = t;
    t = buf[9];
    buf[9] = buf[10];
    buf[10] = t;

    mec_frame_t got;
    TEST_ASSERT_EQUAL_INT(MEC_FRAME_ERR_CRC,
                          decode_exact(buf, sizeof buf, MEC_FRAME_SOF_REQ, &got));
}

// Rules are checked in order (§5.3): the first broken rule is reported.
static void test_decode_validation_order(void)
{
    uint8_t buf[12];
    mec_frame_t got;

    // Wrong sof AND wrong ver -> sof.
    build_frame(buf, MEC_FRAME_SOF_RESP, 9, 0x01, 1, 0, 0, 0, NULL);
    TEST_ASSERT_EQUAL_INT(MEC_FRAME_ERR_SOF, decode_exact(buf, 12, MEC_FRAME_SOF_REQ, &got));

    // Wrong ver AND len too big AND short -> ver.
    build_frame(buf, MEC_FRAME_SOF_REQ, 9, 0x01, 1, 0, 0, 0, NULL);
    buf[6] = 0xFF;
    TEST_ASSERT_EQUAL_INT(MEC_FRAME_ERR_VER, decode_exact(buf, 12, MEC_FRAME_SOF_REQ, &got));

    // len too big AND short -> len (not short).
    build_frame(buf, MEC_FRAME_SOF_REQ, 1, 0x01, 1, 0, 0, 0, NULL);
    buf[6] = 0xFF;
    TEST_ASSERT_EQUAL_INT(MEC_FRAME_ERR_LEN, decode_exact(buf, 12, MEC_FRAME_SOF_REQ, &got));

    // Short AND (therefore) bad CRC -> short.
    TEST_ASSERT_EQUAL_INT(MEC_FRAME_ERR_SHORT,
                          decode_exact(gpio_set->bytes, 19, MEC_FRAME_SOF_REQ, &got));
}

static void test_decode_null_arguments(void)
{
    mec_frame_t got;
    TEST_ASSERT_EQUAL_INT(MEC_FRAME_ERR_INVAL, mec_frame_decode(NULL, 12, MEC_FRAME_SOF_REQ, &got));
    TEST_ASSERT_EQUAL_INT(MEC_FRAME_ERR_INVAL,
                          mec_frame_decode(vectors[0].bytes, 12, MEC_FRAME_SOF_REQ, NULL));
}

// ---------------------------------------------------------------------------
// Round trip
// ---------------------------------------------------------------------------

// Random frames: encode must match the hand-built bytes, and decode must
// give back the same fields.
static void test_roundtrip_random_frames(void)
{
    for (int i = 0; i < 1000; i++) {
        mec_frame_t f;
        memset(&f, 0, sizeof f);
        f.sof = (rng() & 1) ? MEC_FRAME_SOF_REQ : MEC_FRAME_SOF_RESP;
        f.cmd = (uint8_t)rng();
        f.seq = (uint8_t)rng();
        f.status = (uint8_t)rng();
        f.flags = (uint8_t)rng();
        f.len = (uint16_t)(rng() % (MEC_FRAME_MAX_PAYLOAD + 1));
        for (size_t k = 0; k < f.len; k++)
            f.payload[k] = (uint8_t)rng();

        uint8_t want[MEC_FRAME_MAX_LEN];
        size_t size =
            build_frame(want, f.sof, 1, f.cmd, f.seq, f.status, f.flags, f.len, f.payload);

        uint8_t buf[MEC_FRAME_MAX_LEN];
        TEST_ASSERT_EQUAL_INT((int)size, mec_frame_encode(&f, buf, sizeof buf));
        TEST_ASSERT_EQUAL_HEX8_ARRAY(want, buf, size);

        mec_frame_t got;
        TEST_ASSERT_EQUAL_INT(MEC_FRAME_OK, decode_exact(buf, size, f.sof, &got));
        assert_frame_equal(&f, &got);
    }
}

// ---------------------------------------------------------------------------

int main(void)
{
    UNITY_BEGIN();

    RUN_TEST(test_constants_match_spec);

    RUN_TEST(test_encode_spec_vectors);
    RUN_TEST(test_encode_max_payload);
    RUN_TEST(test_encode_rejects_len_over_max);
    RUN_TEST(test_encode_rejects_small_buffer);
    RUN_TEST(test_encode_writes_only_the_frame);
    RUN_TEST(test_encode_null_arguments);

    RUN_TEST(test_decode_spec_vectors);
    RUN_TEST(test_decode_ignores_padding);
    RUN_TEST(test_decode_len_is_little_endian);

    RUN_TEST(test_decode_rejects_wrong_sof);
    RUN_TEST(test_decode_rejects_wrong_version);
    RUN_TEST(test_decode_rejects_len_over_max);
    RUN_TEST(test_decode_rejects_every_truncation);
    RUN_TEST(test_decode_rejects_every_bit_flip);
    RUN_TEST(test_decode_payload_flip_is_crc_error);
    RUN_TEST(test_decode_rejects_big_endian_crc);
    RUN_TEST(test_decode_validation_order);
    RUN_TEST(test_decode_null_arguments);

    RUN_TEST(test_roundtrip_random_frames);

    return UNITY_END();
}
