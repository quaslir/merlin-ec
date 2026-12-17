#include "reset_cause.h"
#include "stm32f3xx.h"
#include <stdint.h>
static uint8_t cause;

void reset_cause_init(void)
{
    cause = 0;
    uint32_t csr = RCC->CSR;

    if (csr & RCC_CSR_PORRSTF) {
        cause |= RESET_CAUSE_POR;
    }

    if (csr & RCC_CSR_PINRSTF) {
        cause |= RESET_CAUSE_PIN;
    }

    if (csr & RCC_CSR_SFTRSTF) {
        cause |= RESET_CAUSE_SOFTWARE;
    }

    if (csr & RCC_CSR_IWDGRSTF) {
        cause |= RESET_CAUSE_IWDG;
    }

    if (csr & RCC_CSR_WWDGRSTF) {
        cause |= RESET_CAUSE_WWDG;
    }

    if (csr & RCC_CSR_LPWRRSTF) {
        cause |= RESET_CAUSE_LOWPOWER;
    }

    if (csr & RCC_CSR_OBLRSTF) {
        cause |= RESET_CAUSE_OBL;
    }
    RCC->CSR |= RCC_CSR_RMVF; // remove reset flag
}
uint8_t reset_cause_get(void)
{
    return cause;
}
