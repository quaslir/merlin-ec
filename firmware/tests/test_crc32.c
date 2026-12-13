// SPDX-License-Identifier: MIT
//
// Host unit tests for the protocol CRC-32 (docs/protocol.md §6):
// CRC-32/ISO-HDLC, poly 0x04C11DB7 (reflected 0xEDB88320), init 0xFFFFFFFF,
// refin/refout, xorout 0xFFFFFFFF, check("123456789") = 0xCBF43926.
//
// The tests are black-box: they only rely on merlin/crc32.h. Every random
// case is cross-checked against an independent bit-by-bit reference that
// lives in this file, so a broken table, a wrong reflection, an off-by-one in
// the length handling or a word-at-a-time alignment bug all show up.

#include "unity.h"

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "merlin/crc32.h"

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

// Independent reference: bitwise, reflected, no table.
static uint32_t ref_crc32_update(uint32_t crc, const uint8_t *p, size_t len)
{
    while (len--) {
        crc ^= *p++;
        for (int b = 0; b < 8; b++)
            crc = (crc >> 1) ^ (0xEDB88320U & (0U - (crc & 1U)));
    }
    return crc;
}

static uint32_t ref_crc32(const uint8_t *p, size_t len)
{
    return ref_crc32_update(0xFFFFFFFFU, p, len) ^ 0xFFFFFFFFU;
}

// Deterministic PRNG (xorshift32) so failures are reproducible.
static uint32_t rng_state;

static void rng_seed(uint32_t s) { rng_state = s ? s : 0x9E3779B9U; }

static uint32_t rng(void)
{
    uint32_t x = rng_state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return rng_state = x;
}

static void fill_random(uint8_t *p, size_t n)
{
    for (size_t i = 0; i < n; i++)
        p[i] = (uint8_t)rng();
}

static uint32_t crc_str(const char *s)
{
    return mec_crc32(s, (uint64_t)strlen(s));
}

static uint32_t crc_str_streamed(const char *s)
{
    uint32_t c = mec_crc32_update(MEC_CRC32_INIT, s, (uint64_t)strlen(s));
    return mec_crc32_final(c);
}

#define BIG_LEN (200U * 1024U + 13U) // > 64 KiB, odd length

static uint8_t big_buf[BIG_LEN];

void setUp(void) { rng_seed(0xC0FFEE01U); }
void tearDown(void) {}

// ---------------------------------------------------------------------------
// Header contract
// ---------------------------------------------------------------------------

static void test_init_constant_is_all_ones(void)
{
    TEST_ASSERT_EQUAL_HEX32(0xFFFFFFFFU, MEC_CRC32_INIT);
}

static void test_final_xors_with_all_ones(void)
{
    static const uint32_t v[] = {0x00000000U, 0xFFFFFFFFU, 0x12345678U,
                                 0x80000001U, 0xDEBB20E3U, 0x340BC6D9U};
    for (size_t i = 0; i < sizeof v / sizeof v[0]; i++)
        TEST_ASSERT_EQUAL_HEX32(v[i] ^ 0xFFFFFFFFU, mec_crc32_final(v[i]));
}

static void test_final_is_an_involution(void)
{
    for (int i = 0; i < 1000; i++) {
        uint32_t x = rng();
        TEST_ASSERT_EQUAL_HEX32(x, mec_crc32_final(mec_crc32_final(x)));
    }
}

// ---------------------------------------------------------------------------
// Known-answer vectors (CRC-32/ISO-HDLC, matches zlib.crc32)
// ---------------------------------------------------------------------------

static void test_check_value_123456789(void)
{
    TEST_ASSERT_EQUAL_HEX32(0xCBF43926U, crc_str("123456789"));
    TEST_ASSERT_EQUAL_HEX32(0xCBF43926U, crc_str_streamed("123456789"));
}

static void test_known_ascii_vectors(void)
{
    static const struct {
        const char *s;
        uint32_t crc;
    } kv[] = {
        {"a", 0xE8B7BE43U},
        {"abc", 0x352441C2U},
        {"The quick brown fox jumps over the lazy dog", 0x414FA339U},
    };
    for (size_t i = 0; i < sizeof kv / sizeof kv[0]; i++) {
        TEST_ASSERT_EQUAL_HEX32_MESSAGE(kv[i].crc, crc_str(kv[i].s), kv[i].s);
        TEST_ASSERT_EQUAL_HEX32_MESSAGE(kv[i].crc, crc_str_streamed(kv[i].s), kv[i].s);
    }
}

static void test_known_binary_vectors(void)
{
    uint8_t zeros[32], ones[32];
    memset(zeros, 0x00, sizeof zeros);
    memset(ones, 0xFF, sizeof ones);

    TEST_ASSERT_EQUAL_HEX32(0x190A55ADU, mec_crc32(zeros, sizeof zeros));
    TEST_ASSERT_EQUAL_HEX32(0xFF6CAB0BU, mec_crc32(ones, sizeof ones));
    TEST_ASSERT_EQUAL_HEX32(0xD202EF8DU, mec_crc32(zeros, 1));
    TEST_ASSERT_EQUAL_HEX32(0xFF000000U, mec_crc32(ones, 1));
}

static void test_empty_input(void)
{
    uint8_t dummy = 0xA5;
    TEST_ASSERT_EQUAL_HEX32(0x00000000U, mec_crc32(&dummy, 0));
    TEST_ASSERT_EQUAL_HEX32(0x00000000U,
                            mec_crc32_final(mec_crc32_update(MEC_CRC32_INIT, &dummy, 0)));
}

static void test_update_with_zero_len_is_identity(void)
{
    uint8_t dummy = 0x5A;
    for (int i = 0; i < 1000; i++) {
        uint32_t c = rng();
        TEST_ASSERT_EQUAL_HEX32(c, mec_crc32_update(c, &dummy, 0));
    }
}

// ---------------------------------------------------------------------------
// Against the bitwise reference
// ---------------------------------------------------------------------------

static void test_every_single_byte_value(void)
{
    // Exercises each table entry (if table-driven) exactly once.
    for (unsigned v = 0; v < 256; v++) {
        uint8_t b = (uint8_t)v;
        char msg[32];
        snprintf(msg, sizeof msg, "byte 0x%02X", v);
        TEST_ASSERT_EQUAL_HEX32_MESSAGE(ref_crc32(&b, 1), mec_crc32(&b, 1), msg);
    }
}

static void test_every_length_0_to_1024(void)
{
    static uint8_t buf[1024];
    fill_random(buf, sizeof buf);
    for (size_t n = 0; n <= sizeof buf; n++) {
        char msg[32];
        snprintf(msg, sizeof msg, "len %zu", n);
        TEST_ASSERT_EQUAL_HEX32_MESSAGE(ref_crc32(buf, n), mec_crc32(buf, n), msg);
    }
}

static void test_random_buffers_many_seeds(void)
{
    static uint8_t buf[4096];
    for (uint32_t seed = 1; seed <= 200; seed++) {
        rng_seed(seed * 2654435761U);
        size_t n = rng() % (sizeof buf + 1);
        fill_random(buf, n);
        char msg[48];
        snprintf(msg, sizeof msg, "seed %u len %zu", (unsigned)seed, n);
        TEST_ASSERT_EQUAL_HEX32_MESSAGE(ref_crc32(buf, n), mec_crc32(buf, n), msg);
    }
}

static void test_update_from_arbitrary_starting_crc(void)
{
    // update() must be a pure function of (crc, bytes), not assume INIT.
    uint8_t buf[97];
    for (int i = 0; i < 500; i++) {
        uint32_t c = rng();
        size_t n = rng() % (sizeof buf + 1);
        fill_random(buf, n);
        TEST_ASSERT_EQUAL_HEX32(ref_crc32_update(c, buf, n), mec_crc32_update(c, buf, n));
    }
}

static void test_unaligned_start_and_lengths(void)
{
    // Catches implementations that read words without handling misalignment
    // or that mishandle the head/tail around an aligned middle section.
    static uint8_t buf[512 + 16];
    fill_random(buf, sizeof buf);
    for (size_t off = 0; off < 16; off++) {
        for (size_t n = 0; n <= 64; n++) {
            TEST_ASSERT_EQUAL_HEX32(ref_crc32(buf + off, n), mec_crc32(buf + off, n));
        }
        TEST_ASSERT_EQUAL_HEX32(ref_crc32(buf + off, 512), mec_crc32(buf + off, 512));
    }
}

static void test_exact_heap_allocation_no_overread(void)
{
    // ASan flags any read past the end (or before the start) of the block.
    for (size_t n = 1; n <= 300; n++) {
        uint8_t *p = malloc(n);
        TEST_ASSERT_NOT_NULL(p);
        fill_random(p, n);
        TEST_ASSERT_EQUAL_HEX32(ref_crc32(p, n), mec_crc32(p, n));
        free(p);
    }
}

static void test_large_buffer_over_64k(void)
{
    // len is uint64_t: make sure nothing truncates to 16 bits.
    fill_random(big_buf, sizeof big_buf);
    TEST_ASSERT_EQUAL_HEX32(ref_crc32(big_buf, sizeof big_buf),
                            mec_crc32(big_buf, sizeof big_buf));
    // Lengths straddling 2^16.
    for (size_t n = 65534; n <= 65538; n++)
        TEST_ASSERT_EQUAL_HEX32(ref_crc32(big_buf, n), mec_crc32(big_buf, n));
}

// ---------------------------------------------------------------------------
// Streaming (update/final) properties
// ---------------------------------------------------------------------------

static void test_one_shot_equals_update_final(void)
{
    static uint8_t buf[777];
    fill_random(buf, sizeof buf);
    for (size_t n = 0; n <= sizeof buf; n += 7) {
        uint32_t s = mec_crc32_final(mec_crc32_update(MEC_CRC32_INIT, buf, n));
        TEST_ASSERT_EQUAL_HEX32(mec_crc32(buf, n), s);
    }
}

static void test_split_at_every_point(void)
{
    static uint8_t buf[300];
    fill_random(buf, sizeof buf);
    const uint32_t expect = ref_crc32(buf, sizeof buf);
    for (size_t k = 0; k <= sizeof buf; k++) {
        uint32_t c = mec_crc32_update(MEC_CRC32_INIT, buf, k);
        c = mec_crc32_update(c, buf + k, sizeof buf - k);
        char msg[32];
        snprintf(msg, sizeof msg, "split at %zu", k);
        TEST_ASSERT_EQUAL_HEX32_MESSAGE(expect, mec_crc32_final(c), msg);
    }
}

static void test_byte_by_byte(void)
{
    static uint8_t buf[1000];
    fill_random(buf, sizeof buf);
    uint32_t c = MEC_CRC32_INIT;
    for (size_t i = 0; i < sizeof buf; i++)
        c = mec_crc32_update(c, &buf[i], 1);
    TEST_ASSERT_EQUAL_HEX32(ref_crc32(buf, sizeof buf), mec_crc32_final(c));
}

static void test_random_chunking(void)
{
    static uint8_t buf[8192];
    fill_random(buf, sizeof buf);
    const uint32_t expect = ref_crc32(buf, sizeof buf);
    for (int trial = 0; trial < 100; trial++) {
        uint32_t c = MEC_CRC32_INIT;
        size_t pos = 0;
        while (pos < sizeof buf) {
            size_t chunk = rng() % 300; // includes empty chunks
            if (chunk > sizeof buf - pos)
                chunk = sizeof buf - pos;
            c = mec_crc32_update(c, buf + pos, chunk);
            pos += chunk;
        }
        TEST_ASSERT_EQUAL_HEX32(expect, mec_crc32_final(c));
    }
}

static void test_check_value_streamed_in_pieces(void)
{
    const char *s = "123456789";
    uint32_t c = MEC_CRC32_INIT;
    c = mec_crc32_update(c, s, 1);
    c = mec_crc32_update(c, s + 1, 0);
    c = mec_crc32_update(c, s + 1, 4);
    c = mec_crc32_update(c, s + 5, 4);
    TEST_ASSERT_EQUAL_HEX32(0xCBF43926U, mec_crc32_final(c));
}

// ---------------------------------------------------------------------------
// Mathematical properties of a CRC
// ---------------------------------------------------------------------------

static void test_residue_after_appending_le_crc(void)
{
    // Appending the CRC little-endian (as the frame does, protocol.md §5)
    // gives the fixed CRC-32 residue: raw 0xDEBB20E3, final 0x2144DF1C.
    static uint8_t buf[256 + 4];
    for (size_t n = 0; n <= 256; n += 3) {
        fill_random(buf, n);
        uint32_t c = mec_crc32(buf, n);
        buf[n + 0] = (uint8_t)(c >> 0);
        buf[n + 1] = (uint8_t)(c >> 8);
        buf[n + 2] = (uint8_t)(c >> 16);
        buf[n + 3] = (uint8_t)(c >> 24);
        TEST_ASSERT_EQUAL_HEX32(0x2144DF1CU, mec_crc32(buf, n + 4));
        TEST_ASSERT_EQUAL_HEX32(0xDEBB20E3U, mec_crc32_update(MEC_CRC32_INIT, buf, n + 4));
    }
}

static void test_affine_xor_property(void)
{
    // CRC is affine over GF(2): crc(a^b) == crc(a) ^ crc(b) ^ crc(0) for
    // equal-length inputs.
    enum { N = 128 };
    uint8_t a[N], b[N], x[N], z[N];
    memset(z, 0, sizeof z);
    for (int trial = 0; trial < 200; trial++) {
        size_t n = rng() % (N + 1);
        fill_random(a, n);
        fill_random(b, n);
        for (size_t i = 0; i < n; i++)
            x[i] = a[i] ^ b[i];
        TEST_ASSERT_EQUAL_HEX32(mec_crc32(a, n) ^ mec_crc32(b, n) ^ mec_crc32(z, n),
                                mec_crc32(x, n));
    }
}

static void test_detects_every_single_bit_flip_in_frame(void)
{
    // Full frame worth of CRC-covered bytes (FRAME_MAX 256 - CRC 4).
    enum { N = 252 };
    uint8_t buf[N];
    fill_random(buf, N);
    const uint32_t good = mec_crc32(buf, N);
    for (size_t bit = 0; bit < N * 8U; bit++) {
        buf[bit / 8] ^= (uint8_t)(1U << (bit % 8));
        TEST_ASSERT_NOT_EQUAL(good, mec_crc32(buf, N));
        buf[bit / 8] ^= (uint8_t)(1U << (bit % 8));
    }
    TEST_ASSERT_EQUAL_HEX32(good, mec_crc32(buf, N)); // restored
}

static void test_detects_all_bursts_up_to_32_bits(void)
{
    // Any burst of length <= 32 (first and last bit flipped) must be caught.
    enum { N = 64 };
    uint8_t buf[N];
    fill_random(buf, N);
    const uint32_t good = mec_crc32(buf, N);
    for (int trial = 0; trial < 5000; trial++) {
        unsigned blen = 1 + rng() % 32;                // burst length in bits
        unsigned start = rng() % (N * 8U - blen + 1U); // bit offset
        uint8_t err[N] = {0};
        for (unsigned i = 0; i < blen; i++) {
            int flip = (i == 0 || i == blen - 1) ? 1 : (int)(rng() & 1U);
            if (flip)
                err[(start + i) / 8] ^= (uint8_t)(1U << ((start + i) % 8));
        }
        for (size_t i = 0; i < N; i++)
            buf[i] ^= err[i];
        TEST_ASSERT_NOT_EQUAL(good, mec_crc32(buf, N));
        for (size_t i = 0; i < N; i++)
            buf[i] ^= err[i];
    }
}

static void test_detects_byte_swap_and_length_change(void)
{
    uint8_t buf[64];
    fill_random(buf, sizeof buf);
    buf[10] = 0x11;
    buf[11] = 0x22;
    const uint32_t good = mec_crc32(buf, sizeof buf);

    uint8_t sw[64];
    memcpy(sw, buf, sizeof sw);
    sw[10] = 0x22;
    sw[11] = 0x11;
    TEST_ASSERT_NOT_EQUAL(good, mec_crc32(sw, sizeof sw));

    // Truncation / trailing zero byte must change the CRC (init != 0).
    TEST_ASSERT_NOT_EQUAL(good, mec_crc32(buf, sizeof buf - 1));
    uint8_t zeros[8] = {0};
    TEST_ASSERT_NOT_EQUAL(mec_crc32(zeros, 4), mec_crc32(zeros, 5));
}

// ---------------------------------------------------------------------------
// Behavioural contract
// ---------------------------------------------------------------------------

static void test_input_is_not_modified(void)
{
    uint8_t buf[512], copy[512];
    fill_random(buf, sizeof buf);
    memcpy(copy, buf, sizeof buf);
    (void)mec_crc32(buf, sizeof buf);
    (void)mec_crc32_update(MEC_CRC32_INIT, buf, sizeof buf);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(copy, buf, sizeof buf);
}

static void test_deterministic_and_stateless(void)
{
    // No hidden state between calls (e.g. a static accumulator).
    uint8_t a[100], b[50];
    fill_random(a, sizeof a);
    fill_random(b, sizeof b);
    uint32_t ca = mec_crc32(a, sizeof a);
    (void)mec_crc32(b, sizeof b);
    (void)mec_crc32_update(0x12345678U, b, sizeof b);
    TEST_ASSERT_EQUAL_HEX32(ca, mec_crc32(a, sizeof a));

    // Interleaved independent streams.
    uint32_t s1 = MEC_CRC32_INIT, s2 = MEC_CRC32_INIT;
    for (size_t i = 0; i < sizeof b; i++) {
        s1 = mec_crc32_update(s1, &a[i], 1);
        s2 = mec_crc32_update(s2, &b[i], 1);
    }
    s1 = mec_crc32_update(s1, a + sizeof b, sizeof a - sizeof b);
    TEST_ASSERT_EQUAL_HEX32(ca, mec_crc32_final(s1));
    TEST_ASSERT_EQUAL_HEX32(mec_crc32(b, sizeof b), mec_crc32_final(s2));
}

static void test_accepts_any_object_type(void)
{
    // const void * API: the CRC of a multi-byte object is the CRC of its
    // in-memory bytes.
    const uint32_t words[3] = {0x01020304U, 0xA5A5A5A5U, 0xFFFFFFFFU};
    TEST_ASSERT_EQUAL_HEX32(ref_crc32((const uint8_t *)words, sizeof words),
                            mec_crc32(words, sizeof words));
}

// ---------------------------------------------------------------------------

int main(void)
{
    UNITY_BEGIN();

    RUN_TEST(test_init_constant_is_all_ones);
    RUN_TEST(test_final_xors_with_all_ones);
    RUN_TEST(test_final_is_an_involution);

    RUN_TEST(test_check_value_123456789);
    RUN_TEST(test_known_ascii_vectors);
    RUN_TEST(test_known_binary_vectors);
    RUN_TEST(test_empty_input);
    RUN_TEST(test_update_with_zero_len_is_identity);

    RUN_TEST(test_every_single_byte_value);
    RUN_TEST(test_every_length_0_to_1024);
    RUN_TEST(test_random_buffers_many_seeds);
    RUN_TEST(test_update_from_arbitrary_starting_crc);
    RUN_TEST(test_unaligned_start_and_lengths);
    RUN_TEST(test_exact_heap_allocation_no_overread);
    RUN_TEST(test_large_buffer_over_64k);

    RUN_TEST(test_one_shot_equals_update_final);
    RUN_TEST(test_split_at_every_point);
    RUN_TEST(test_byte_by_byte);
    RUN_TEST(test_random_chunking);
    RUN_TEST(test_check_value_streamed_in_pieces);

    RUN_TEST(test_residue_after_appending_le_crc);
    RUN_TEST(test_affine_xor_property);
    RUN_TEST(test_detects_every_single_bit_flip_in_frame);
    RUN_TEST(test_detects_all_bursts_up_to_32_bits);
    RUN_TEST(test_detects_byte_swap_and_length_change);

    RUN_TEST(test_input_is_not_modified);
    RUN_TEST(test_deterministic_and_stateless);
    RUN_TEST(test_accepts_any_object_type);

    return UNITY_END();
}
