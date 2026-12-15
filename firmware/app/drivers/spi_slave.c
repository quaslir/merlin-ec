#include "spi_slave.h"
#include "stm32f3xx.h"
#include <stdint.h>
#include <stm32f303xe.h>

void spi_slave_init(void) {
    // enable clocls
    RCC->AHBENR |= RCC_AHBENR_GPIOBEN;
    RCC->APB1ENR |= RCC_APB1ENR_SPI2EN;


   for(uint32_t i = 12; i <= 15; i++) {
       GPIOB->MODER &= ~(3U << (i * 2)); // clear the mode
       GPIOB->MODER |= (2U << (i * 2)); // alternate function
       GPIOB->AFR[1] &= ~(0xFU << ((i - 8) * 4)); // clear AF
       GPIOB->AFR[1] |= (5U << ((i - 8) * 4));
   }

    GPIOB->OSPEEDR |= (3U << (14 * 2));

    SPI2->CR1 = 0;
    SPI2->CR2 = SPI_CR2_DS_0 | SPI_CR2_DS_1 | SPI_CR2_DS_2 | SPI_CR2_FRXTH;
    SPI2->CR1 |= SPI_CR1_SPE; // enable
}

void spi_slave_preload_test(void) {
    *(volatile uint8_t*)&SPI2->DR = 0x11;
    *(volatile uint8_t*)&SPI2->DR = 0x21;
    *(volatile uint8_t*)&SPI2->DR = 0x31;
    *(volatile uint8_t*)&SPI2->DR = 0x41;
}
