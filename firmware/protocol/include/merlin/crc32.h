#ifndef CRC_32_MERLIN_H
#define CRC_32_MERLIN_H

#include <stddef.h>
#include <stdint.h>

/*
 * CRC-32 (IEEE 802.3 / zlib, a.k.a. CRC-32/ISO-HDLC): reflected polynomial
 * 0xEDB88320, init 0xFFFFFFFF, final XOR 0xFFFFFFFF.
 * Check value: mec_crc32("123456789", 9) == 0xCBF43926.
 *
 * One-shot:     crc = mec_crc32(data, len);
 * Incremental:  crc = MEC_CRC32_INIT;
 *               crc = mec_crc32_update(crc, part1, len1);
 *               crc = mec_crc32_update(crc, part2, len2);
 *               crc = mec_crc32_final(crc);
 */

/* Starting value for an incremental CRC (also the final XOR mask). */
#define MEC_CRC32_INIT 0xFFFFFFFFU

/* Feed len bytes of data into a running CRC; returns the updated value. */
uint32_t mec_crc32_update(uint32_t crc, const void * data, size_t len);

/* Finish a running CRC; returns the value to store/compare. */
static inline uint32_t mec_crc32_final(uint32_t crc) {
    return crc ^ MEC_CRC32_INIT;
}

/* CRC-32 of a single buffer (init + update + final in one call). */
uint32_t mec_crc32(const void * data, size_t len);


#endif
