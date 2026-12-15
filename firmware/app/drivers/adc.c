#include "adc.h"
#include "stm32f3xx.h"
#include <stdbool.h>
#include <stdint.h>
#include <stm32f303xe.h>

#define WAITING_PERIOD 100000U
#define WAITING_CYCLES 1000U

static bool wait_set(volatile uint32_t *reg, uint32_t mask)
{
    for (uint32_t i = 0; i < WAITING_PERIOD; i++) {
        if (*reg & mask)
            return true;
    }

    return false;
}

static bool wait_clear(volatile uint32_t *reg, uint32_t mask)
{
    for (uint32_t i = 0; i < WAITING_PERIOD; i++) {
        if (!(*reg & mask))
            return true;
    }

    return false;
}

static void delay_cycles(uint32_t n)
{
    for (volatile uint32_t i = 0; i < n; i++) {
    }
}

bool adc_init(void)
{
    RCC->AHBENR |= RCC_AHBENR_ADC12EN;    // enable tacting
    ADC12_COMMON->CCR &= ~ADC_CCR_CKMODE; // clear the field
    ADC12_COMMON->CCR |= ADC_CCR_CKMODE_0;

    ADC1->CR &= ~ADC_CR_ADVREGEN;
    ADC1->CR |= ADC_CR_ADVREGEN_0;

    delay_cycles(WAITING_CYCLES);

    ADC1->CR |= ADC_CR_ADCAL;
    if (!wait_clear(&ADC1->CR, ADC_CR_ADCAL))
        return false;

    ADC1->ISR = ADC_ISR_ADRDY;
    ADC1->CR |= ADC_CR_ADEN;

    if (!wait_set(&ADC1->ISR, ADC_ISR_ADRDY))
        return false;

    ADC12_COMMON->CCR |= ADC_CCR_TSEN;

    delay_cycles(WAITING_CYCLES); // pause of around 10 mks after tsen

    ADC1->SQR1 = (16u << ADC_SQR1_SQ1_Pos);

    ADC1->SMPR2 &= ~ADC_SMPR2_SMP16;

    return true;
}

bool adc_read(uint8_t ch, uint16_t *out)
{
    if (!out)
        return false;
    if (ch > 18)
        return false;
    ADC1->SQR1 = ((uint32_t)ch << ADC_SQR1_SQ1_Pos);
    ADC1->CR |= ADC_CR_ADSTART;
    if (!wait_set(&ADC1->CR, ADC_ISR_EOC))
        return false;
    *out = (uint16_t)ADC1->DR;
    return true;
}

bool adc_deinit(void)
{
    if (ADC1->CR & ADC_CR_ADSTART) {
        ADC1->CR |= ADC_CR_ADSTP;
        if (!wait_clear(&ADC1->CR, ADC_CR_ADSTART))
            return false;
    }
    ADC1->CR |= ADC_CR_ADDIS;

    if (!wait_clear(&ADC1->CR, ADC_CR_ADEN))
        return false;
    ADC1->CR &= ~ADC_CR_ADVREGEN;
    ADC1->CR |= ~ADC_CR_ADVREGEN_1;
    ADC12_COMMON->CCR &= ~ADC_CCR_TSEN;

    RCC->AHBENR &= ~RCC_AHBENR_ADC12EN; // disable the tacting

    return true;
}
