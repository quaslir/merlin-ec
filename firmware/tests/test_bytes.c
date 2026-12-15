// SPDX-License-Identifier: MIT

#include "unity.h"

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "merlin/bytes.h"

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

// Deterministic PRNG (xorshift32) so failures are reproducible.
static uint32_t rng_state;

static void rng_seed(uint32_t s)
{
    rng_state = s ? s : 0x9E3779B9U;
}

static uint32_t rng(void)
{
    uint32_t x = rng_state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return rng_state = x;
}

static uint64_t rng64(void)
{
    uint64_t hi = rng();
    return (hi << 32) | rng();
}

// Independent reference: assemble/disassemble little-endian byte by byte.
static uint64_t ref_get_le(const uint8_t *p, size_t n)
{
    uint64_t v = 0;
    for (size_t i = n; i-- > 0;)
        v = (v << 8) | p[i];
    return v;
}

static void ref_put_le(uint8_t *p, uint64_t v, size_t n)
{
    for (size_t i = 0; i < n; i++)
        p[i] = (uint8_t)(v >> (8 * i));
}

#define CANARY 0xA5U

void setUp(void)
{
    rng_seed(0xB17E5001U);
}
void tearDown(void)
{
}

// ---------------------------------------------------------------------------
// Known-answer vectors
// ---------------------------------------------------------------------------

static void test_put_u16_known(void)
{
    uint8_t b[2];
    mec_put_u16_le(b, 0x1234U);
    TEST_ASSERT_EQUAL_HEX8(0x34, b[0]);
    TEST_ASSERT_EQUAL_HEX8(0x12, b[1]);

    mec_put_u16_le(b, 0x0000U);
    TEST_ASSERT_EQUAL_HEX8(0x00, b[0]);
    TEST_ASSERT_EQUAL_HEX8(0x00, b[1]);

    mec_put_u16_le(b, 0xFFFFU);
    TEST_ASSERT_EQUAL_HEX8(0xFF, b[0]);
    TEST_ASSERT_EQUAL_HEX8(0xFF, b[1]);

    mec_put_u16_le(b, 0x8001U);
    TEST_ASSERT_EQUAL_HEX8(0x01, b[0]);
    TEST_ASSERT_EQUAL_HEX8(0x80, b[1]);
}

static void test_put_u32_known(void)
{
    static const uint8_t expect[4] = { 0x78, 0x56, 0x34, 0x12 };
    uint8_t b[4];
    mec_put_u32_le(b, 0x12345678U);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(expect, b, 4);

    static const uint8_t expect2[4] = { 0xEF, 0xBE, 0xAD, 0xDE };
    mec_put_u32_le(b, 0xDEADBEEFU);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(expect2, b, 4);

    static const uint8_t expect3[4] = { 0x01, 0x00, 0x00, 0x80 };
    mec_put_u32_le(b, 0x80000001U);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(expect3, b, 4);
}

static void test_put_u64_known(void)
{
    static const uint8_t expect[8] = { 0xEF, 0xCD, 0xAB, 0x89, 0x67, 0x45, 0x23, 0x01 };
    uint8_t b[8];
    mec_put_u64_le(b, 0x0123456789ABCDEFULL);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(expect, b, 8);

    static const uint8_t expect2[8] = { 0x01, 0, 0, 0, 0, 0, 0, 0x80 };
    mec_put_u64_le(b, 0x8000000000000001ULL);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(expect2, b, 8);

    static const uint8_t ones[8] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };
    mec_put_u64_le(b, UINT64_MAX);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(ones, b, 8);
}

static void test_get_u16_known(void)
{
    static const uint8_t a[2] = { 0x34, 0x12 };
    static const uint8_t z[2] = { 0x00, 0x00 };
    static const uint8_t f[2] = { 0xFF, 0xFF };
    static const uint8_t h[2] = { 0x00, 0x80 };
    TEST_ASSERT_EQUAL_HEX16(0x1234U, mec_get_u16_le(a));
    TEST_ASSERT_EQUAL_HEX16(0x0000U, mec_get_u16_le(z));
    TEST_ASSERT_EQUAL_HEX16(0xFFFFU, mec_get_u16_le(f));
    TEST_ASSERT_EQUAL_HEX16(0x8000U, mec_get_u16_le(h));
}

static void test_get_u32_known(void)
{
    static const uint8_t a[4] = { 0x78, 0x56, 0x34, 0x12 };
    static const uint8_t f[4] = { 0xFF, 0xFF, 0xFF, 0xFF };
    static const uint8_t h[4] = { 0x00, 0x00, 0x00, 0x80 };
    static const uint8_t d[4] = { 0xEF, 0xBE, 0xAD, 0xDE };
    TEST_ASSERT_EQUAL_HEX32(0x12345678U, mec_get_u32_le(a));
    TEST_ASSERT_EQUAL_HEX32(0xFFFFFFFFU, mec_get_u32_le(f));
    TEST_ASSERT_EQUAL_HEX32(0x80000000U, mec_get_u32_le(h));
    TEST_ASSERT_EQUAL_HEX32(0xDEADBEEFU, mec_get_u32_le(d));
}

// ---------------------------------------------------------------------------
// Exhaustive / bit-level
// ---------------------------------------------------------------------------

static void test_u16_roundtrip_exhaustive(void)
{
    uint8_t b[2];
    for (uint32_t v = 0; v <= 0xFFFFU; v++) {
        mec_put_u16_le(b, (uint16_t)v);
        TEST_ASSERT_EQUAL_HEX8((uint8_t)v, b[0]);
        TEST_ASSERT_EQUAL_HEX8((uint8_t)(v >> 8), b[1]);
        TEST_ASSERT_EQUAL_HEX16((uint16_t)v, mec_get_u16_le(b));
    }
}

static void test_single_bit_positions(void)
{
    // Each bit must land in exactly one byte at the right position; catches
    // shift-amount and sign-extension mistakes (e.g. bit 7 / 15 / 31 / 63).
    uint8_t b[8], r[8];
    for (unsigned bit = 0; bit < 16; bit++) {
        uint16_t v = (uint16_t)(1U << bit);
        mec_put_u16_le(b, v);
        ref_put_le(r, v, 2);
        TEST_ASSERT_EQUAL_HEX8_ARRAY(r, b, 2);
        TEST_ASSERT_EQUAL_HEX16(v, mec_get_u16_le(r));
    }
    for (unsigned bit = 0; bit < 32; bit++) {
        uint32_t v = 1UL << bit;
        mec_put_u32_le(b, v);
        ref_put_le(r, v, 4);
        TEST_ASSERT_EQUAL_HEX8_ARRAY(r, b, 4);
        TEST_ASSERT_EQUAL_HEX32(v, mec_get_u32_le(r));
    }
    for (unsigned bit = 0; bit < 64; bit++) {
        uint64_t v = 1ULL << bit;
        mec_put_u64_le(b, v);
        ref_put_le(r, v, 8);
        char msg[16];
        snprintf(msg, sizeof msg, "bit %u", bit);
        TEST_ASSERT_EQUAL_HEX8_ARRAY_MESSAGE(r, b, 8, msg);
    }
}

static void test_get_high_bytes_no_sign_extension(void)
{
    // Bytes >= 0x80 promote to int; a careless implementation can
    // sign-extend or overflow into UB on the top byte.
    uint8_t b[4];
    for (unsigned hi = 0x80; hi <= 0xFF; hi++) {
        b[0] = 0xFF;
        b[1] = (uint8_t)hi;
        TEST_ASSERT_EQUAL_HEX16((uint16_t)(0x00FFU | (hi << 8)), mec_get_u16_le(b));

        b[0] = 0x80;
        b[1] = 0x80;
        b[2] = 0x80;
        b[3] = (uint8_t)hi;
        TEST_ASSERT_EQUAL_HEX32(0x00808080UL | ((uint32_t)hi << 24), mec_get_u32_le(b));
    }
}

// ---------------------------------------------------------------------------
// Random against reference
// ---------------------------------------------------------------------------

static void test_u32_random_roundtrip(void)
{
    uint8_t b[4], r[4];
    for (int i = 0; i < 100000; i++) {
        uint32_t v = rng();
        mec_put_u32_le(b, v);
        ref_put_le(r, v, 4);
        TEST_ASSERT_EQUAL_HEX8_ARRAY(r, b, 4);
        TEST_ASSERT_EQUAL_HEX32(v, mec_get_u32_le(b));
        TEST_ASSERT_EQUAL_HEX32((uint32_t)ref_get_le(b, 4), mec_get_u32_le(b));
    }
}

static void test_u64_random_put(void)
{
    uint8_t b[8], r[8];
    for (int i = 0; i < 100000; i++) {
        uint64_t v = rng64();
        mec_put_u64_le(b, v);
        ref_put_le(r, v, 8);
        TEST_ASSERT_EQUAL_HEX8_ARRAY(r, b, 8);
        TEST_ASSERT_EQUAL_HEX64(v, ref_get_le(b, 8));
    }
}

static void test_get_random_bytes(void)
{
    uint8_t b[4];
    for (int i = 0; i < 100000; i++) {
        uint32_t x = rng();
        memcpy(b, &x, sizeof b); // arbitrary byte pattern, any host endianness
        TEST_ASSERT_EQUAL_HEX16((uint16_t)ref_get_le(b, 2), mec_get_u16_le(b));
        TEST_ASSERT_EQUAL_HEX32((uint32_t)ref_get_le(b, 4), mec_get_u32_le(b));
    }
}

// ---------------------------------------------------------------------------
// Memory behaviour
// ---------------------------------------------------------------------------

static void test_put_writes_exactly_n_bytes(void)
{
    // Surround the target with canaries; nothing outside [1, 1+n) may change.
    uint8_t buf[10];
    const struct {
        size_t n;
    } sz[] = { { 2 }, { 4 }, { 8 } };
    for (size_t k = 0; k < sizeof sz / sizeof sz[0]; k++) {
        memset(buf, CANARY, sizeof buf);
        switch (sz[k].n) {
        case 2:
            mec_put_u16_le(buf + 1, 0x0000U);
            break;
        case 4:
            mec_put_u32_le(buf + 1, 0x00000000UL);
            break;
        default:
            mec_put_u64_le(buf + 1, 0ULL);
            break;
        }
        TEST_ASSERT_EQUAL_HEX8(CANARY, buf[0]);
        for (size_t i = 1; i <= sz[k].n; i++)
            TEST_ASSERT_EQUAL_HEX8(0x00, buf[i]);
        for (size_t i = 1 + sz[k].n; i < sizeof buf; i++)
            TEST_ASSERT_EQUAL_HEX8(CANARY, buf[i]);
    }
}

static void test_exact_heap_allocation_no_overrun(void)
{
    // ASan flags any access past the end of an exactly-sized block.
    uint8_t *p2 = malloc(2), *p4 = malloc(4), *p8 = malloc(8);
    TEST_ASSERT_NOT_NULL(p2);
    TEST_ASSERT_NOT_NULL(p4);
    TEST_ASSERT_NOT_NULL(p8);

    mec_put_u16_le(p2, 0xBEEFU);
    TEST_ASSERT_EQUAL_HEX16(0xBEEFU, mec_get_u16_le(p2));
    mec_put_u32_le(p4, 0xCAFEBABEUL);
    TEST_ASSERT_EQUAL_HEX32(0xCAFEBABEUL, mec_get_u32_le(p4));
    mec_put_u64_le(p8, 0xFEEDFACECAFEF00DULL);
    TEST_ASSERT_EQUAL_HEX64(0xFEEDFACECAFEF00DULL, ref_get_le(p8, 8));

    free(p2);
    free(p4);
    free(p8);
}

static void test_unaligned_access(void)
{
    // Wire buffers are byte-packed: helpers must work at any offset.
    uint8_t buf[16 + 8];
    for (size_t off = 0; off < 16; off++) {
        memset(buf, 0, sizeof buf);
        mec_put_u16_le(buf + off, 0xA1B2U);
        TEST_ASSERT_EQUAL_HEX16(0xA1B2U, mec_get_u16_le(buf + off));
        mec_put_u32_le(buf + off, 0xC3D4E5F6UL);
        TEST_ASSERT_EQUAL_HEX32(0xC3D4E5F6UL, mec_get_u32_le(buf + off));
        mec_put_u64_le(buf + off, 0x0102030405060708ULL);
        TEST_ASSERT_EQUAL_HEX64(0x0102030405060708ULL, ref_get_le(buf + off, 8));
        // Low halves are readable through the narrower getters.
        TEST_ASSERT_EQUAL_HEX32(0x05060708UL, mec_get_u32_le(buf + off));
        TEST_ASSERT_EQUAL_HEX16(0x0708U, mec_get_u16_le(buf + off));
    }
}

static void test_get_does_not_modify_input(void)
{
    uint8_t b[4] = { 0x11, 0x22, 0x33, 0x44 };
    const uint8_t copy[4] = { 0x11, 0x22, 0x33, 0x44 };
    (void)mec_get_u16_le(b);
    (void)mec_get_u32_le(b);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(copy, b, 4);
}

// ---------------------------------------------------------------------------

int main(void)
{
    UNITY_BEGIN();

    RUN_TEST(test_put_u16_known);
    RUN_TEST(test_put_u32_known);
    RUN_TEST(test_put_u64_known);
    RUN_TEST(test_get_u16_known);
    RUN_TEST(test_get_u32_known);

    RUN_TEST(test_u16_roundtrip_exhaustive);
    RUN_TEST(test_single_bit_positions);
    RUN_TEST(test_get_high_bytes_no_sign_extension);

    RUN_TEST(test_u32_random_roundtrip);
    RUN_TEST(test_u64_random_put);
    RUN_TEST(test_get_random_bytes);

    RUN_TEST(test_put_writes_exactly_n_bytes);
    RUN_TEST(test_exact_heap_allocation_no_overrun);
    RUN_TEST(test_unaligned_access);
    RUN_TEST(test_get_does_not_modify_input);

    return UNITY_END();
}
