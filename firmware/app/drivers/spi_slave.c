#include "spi_slave.h"
#include "stm32f3xx.h"
#include <stdint.h>
#include <stm32f303xe.h>
#define SPI_FRAME_MAX 256U

static uint8_t tx_buf[256];
static volatile uint8_t rx_buf[SPI_FRAME_MAX];



void spi_slave_init(void) {
    // enable clocls
    RCC->AHBENR |= RCC_AHBENR_GPIOBEN;
    RCC->APB1ENR |= RCC_APB1ENR_SPI2EN;
    RCC->AHBENR |= RCC_AHBENR_DMA1EN; // dma clock


   for(uint32_t i = 12; i <= 15; i++) {
       GPIOB->MODER &= ~(3U << (i * 2)); // clear the mode
       GPIOB->MODER |= (2U << (i * 2)); // alternate function
       GPIOB->AFR[1] &= ~(0xFU << ((i - 8) * 4)); // clear AF
       GPIOB->AFR[1] |= (5U << ((i - 8) * 4));
   }

    GPIOB->OSPEEDR |= (3U << (14 * 2));

    SPI2->CR1 = 0;
    SPI2->CR2 = SPI_CR2_DS_0 | SPI_CR2_DS_1 | SPI_CR2_DS_2 | SPI_CR2_FRXTH;


    DMA1_Channel4->CMAR = (uint32_t) rx_buf;
    DMA1_Channel4->CNDTR = SPI_FRAME_MAX;
    DMA1_Channel4->CCR = DMA_CCR_MINC;
    DMA1_Channel4->CPAR =  (uint32_t)&SPI2->DR;

    for(uint16_t i = 0; i < SPI_FRAME_MAX; i++) {
        tx_buf[i] = (uint8_t)i;
    }

    DMA1_Channel5->CMAR = (uint32_t) tx_buf;
    DMA1_Channel5->CNDTR = SPI_FRAME_MAX;
    DMA1_Channel5->CCR = DMA_CCR_MINC | DMA_CCR_DIR;
     DMA1_Channel5->CPAR =  (uint32_t)&SPI2->DR;


    SPI2->CR2 |= SPI_CR2_RXDMAEN;
    DMA1_Channel4->CCR |= DMA_CCR_EN;
    DMA1_Channel5->CCR |= DMA_CCR_EN;
    SPI2->CR2 |= SPI_CR2_TXDMAEN;
    SPI2->CR1 |= SPI_CR1_SPE;

}
