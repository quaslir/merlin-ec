#include <stdint.h>
#include "merlin/crc32.h"
uint32_t crc32(const void *data, uint64_t len)
{
    const uint8_t *bytes = (const uint8_t *)data;
    uint32_t crc = 0xFFFFFFFF;

    for (uint64_t i = 0; i < len; i++) {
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

    return crc ^ 0xFFFFFFFF;
}
