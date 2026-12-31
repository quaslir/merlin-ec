
#include "drivers/spi_slave.h"
#include "gpio_lines.h"
void EXTI15_10_IRQHandler(void) {
    spi_slave_nss_irq();
    gpio_lines_exti_irq();
}

void EXTI9_5_IRQHandler(void) {
     gpio_lines_exti_irq();
}
