// SPDX-License-Identifier: MIT
// SPI3 master loopback test: plays the Pi against the SPI2 slave.
// Jumpers: PC10->PB13 (SCK), PC12->PB15 (MOSI), PB14->PC11 (MISO), PB1->PB12 (NSS).
// Built only with -DSPI_SELFTEST=ON.

#include "spi_master_test.h"
#include "kestrel/task.h"
#include "stm32f3xx.h"
#include "uart.h"
#include <stdint.h>

#define CS_PIN        1U
#define SPI3_FIRST_PIN 10U
#define SPI3_LAST_PIN  12U
#define SPI3_AF        6U
#define XFER_LEN       8U

static volatile uint8_t rx_buf[XFER_LEN];

static uint8_t xfer(uint8_t tx) {
    while (!(SPI3->SR & SPI_SR_TXE)) {}
    *(volatile uint8_t *)&SPI3->DR = tx;
    while (!(SPI3->SR & SPI_SR_RXNE)) {}
    return *(volatile uint8_t *)&SPI3->DR;
}

static void put_hex(uint8_t b) {
    static const char hex[] = "0123456789abcdef";
    uart_putc(hex[b >> 4]);
    uart_putc(hex[b & 0x0F]);
    uart_putc(' ');
}

void spi_master_test_init(void) {
    RCC->AHBENR |= RCC_AHBENR_GPIOCEN | RCC_AHBENR_GPIOBEN;
    RCC->APB1ENR |= RCC_APB1ENR_SPI3EN;

    for (uint32_t i = SPI3_FIRST_PIN; i <= SPI3_LAST_PIN; i++) {
        GPIOC->MODER &= ~(3U << (i * 2));
        GPIOC->MODER |= (2U << (i * 2));                   // alternate function
        GPIOC->AFR[1] &= ~(0xFU << ((i - 8) * 4));
        GPIOC->AFR[1] |= (SPI3_AF << ((i - 8) * 4));
    }

    GPIOB->BSRR = (1U << CS_PIN);                          // CS idle high first
    GPIOB->MODER &= ~(3U << (CS_PIN * 2));
    GPIOB->MODER |= (1U << (CS_PIN * 2));                  // output

    SPI3->CR1 = SPI_CR1_MSTR | SPI_CR1_SSM | SPI_CR1_SSI | (5U << SPI_CR1_BR_Pos);
    SPI3->CR2 = SPI_CR2_DS_0 | SPI_CR2_DS_1 | SPI_CR2_DS_2 | SPI_CR2_FRXTH;
    SPI3->CR1 |= SPI_CR1_SPE;
}

static void put_str(const char *s) {
    while (*s) {
        uart_putc(*s++);
    }
}

static void put_sr(const char *label, uint32_t sr) {
    put_str(label);
    put_hex((uint8_t)(sr >> 8));
    put_hex((uint8_t)sr);
    put_str(" FTLVL=");
    uart_putc((char)('0' + ((sr & SPI_SR_FTLVL) >> SPI_SR_FTLVL_Pos)));
    put_str(" OVR=");
    uart_putc((sr & SPI_SR_OVR) ? '1' : '0');
    put_str("\r\n");
}

void spi_master_test_task(void *arg) {
    (void)arg;

    put_sr("start SPI2 SR=", SPI2->SR);            // before any transfer

    for (;;) {
        GPIOB->BRR = (1U << CS_PIN);                   // CS down
        for (uint8_t i = 0; i < XFER_LEN; i++) {
            rx_buf[i] = xfer(0x00);
        }
        while (SPI3->SR & SPI_SR_BSY) {}
        GPIOB->BSRR = (1U << CS_PIN);                  // CS up

        for (uint8_t i = 0; i < XFER_LEN; i++) {
            put_hex(rx_buf[i]);
        }
        put_sr(" | SPI2 SR=", SPI2->SR);

        kestrel_delay(100);
    }
}
