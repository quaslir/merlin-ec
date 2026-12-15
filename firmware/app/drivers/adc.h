#ifndef ADC_MERLIN_H
#define ADC_MERLIN_H

#include <stdbool.h>
#include <stdint.h>

bool adc_init(void);
bool adc_read(uint8_t ch,  uint16_t* out);
bool adc_deinit(void);

#endif
