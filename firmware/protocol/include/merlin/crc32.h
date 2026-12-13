#ifndef CRC_32_MERLIN_H
#define CRC_32_MERLIN_H

#include <stddef.h>
#include <stdint.h>

#define MEC_CRC32_INIT 0xFFFFFFFFU

uint32_t mec_crc32_update(uint32_t crc, const void * data, size_t len);
static inline uint32_t mec_crc32_final(uint32_t crc) {
    return crc ^ MEC_CRC32_INIT;
}
uint32_t mec_crc32(const void * data, size_t len);


#endif
