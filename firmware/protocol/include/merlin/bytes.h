#ifndef BYTES_MERLIN_H
#define BYTES_MERLIN_H


#include <stdint.h>
static inline void mec_put_u16_le(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t) v;
    p[1] = (uint8_t) (v >> 8);
}

static inline void mec_put_u32_le(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t) v;
    p[1] = (uint8_t) (v >> 8);
    p[2] = (uint8_t) (v >> 16);
    p[3] = (uint8_t) (v >> 24);
}
static inline void mec_put_u64_le(uint8_t *p, uint64_t v) {
    p[0] = (uint8_t) v;
    p[1] = (uint8_t) (v >> 8);
    p[2] = (uint8_t) (v >> 16);
    p[3] = (uint8_t) (v >> 24);

    p[4] = (uint8_t) (v >> 32);
    p[5] = (uint8_t) (v >> 40);
    p[6] = (uint8_t) (v >> 48);
    p[7] = (uint8_t) (v >> 56);
}

static inline uint16_t mec_get_u16_le(const uint8_t* p) {
    return  (uint16_t)(p[0] |  (uint16_t)p[1] << 8);
}


static inline uint32_t mec_get_u32_le(const uint8_t* p) {
    return  (uint32_t)(p[0] |  (uint32_t)p[1] << 8 |
        (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24);
}


#endif
