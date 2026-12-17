#include "boot_id.h"
#include "drivers/adc.h"
#include "merlin/crc32.h"
#include <stdint.h>
#include "stm32f3xx.h"
#define TEMP_SENSOR_CH 16U
#define ADC_TIMES_READ 32U
#define UID_LEN        12U

static uint32_t id;

void boot_id_init(void)
{
    uint32_t raw = 0;

    uint16_t v = 0;

    if (adc_init()) {
        for (uint8_t i = 0; i < ADC_TIMES_READ; i++) {
            if (!adc_read(TEMP_SENSOR_CH, &v))
                break;
            raw = (raw << 1) | (v & 1u);
        }
        (void)adc_deinit();
    }
    uint32_t crc = MEC_CRC32_INIT;

    crc = mec_crc32_update(crc, (const void *)&raw, sizeof(raw));
    crc = mec_crc32_update(crc, (const void *)UID_BASE, UID_LEN);
    id = mec_crc32_final(crc);

    if (id == 0)
        id = 1;
}
uint32_t boot_id_get(void)
{
    return id;
}
