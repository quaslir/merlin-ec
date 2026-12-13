#include <stddef.h>
#include <stdint.h>
#include "merlin/crc32.h"

uint32_t mec_crc32_update(uint32_t crc, const void *data, size_t len)
{
    const uint8_t *bytes = (const uint8_t *)data;

    for (size_t i = 0; i < len; i++) {
        uint8_t byte = bytes[i];
        crc = crc ^ byte;

        for (uint8_t j = 0; j < 8; j++) {
            if (crc & 1) {
                crc = (crc >> 1) ^ 0xEDB88320;
            } else {
                crc = crc >> 1;
            }
        }
    }

    return crc;
}

uint32_t mec_crc32(const void *data, size_t len)
{
    uint32_t crc = MEC_CRC32_INIT;
    crc = mec_crc32_update(crc, data, len);
    return mec_crc32_final(crc);
}
