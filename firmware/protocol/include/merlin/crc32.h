#ifndef CRC_32_MERLIN_H
#define CRC_32_MERLIN_H
#define MEC_CRC32_INIT 0xFFFFFFFFU
#include <stdint.h>




uint32_t mec_crc32_update(uint32_t crc, const void * data, uint64_t len);
static inline uint32_t mec_crc32_final(uint32_t crc) {
    return crc ^ MEC_CRC32_INIT;
}
uint32_t mec_crc32(const void * data, uint64_t len);


#endif
