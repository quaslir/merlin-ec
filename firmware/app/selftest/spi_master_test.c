// SPDX-License-Identifier: MIT
// SPI3 master loopback test: plays the Pi against the SPI2 slave.
// Jumpers: PC10->PB13 (SCK), PC12->PB15 (MOSI), PB14->PC11 (MISO), PB1->PB12 (NSS).
// Built only with -DSPI_SELFTEST=ON.

#include "spi_master_test.h"
#include "drivers/spi_slave.h"
#include "proto/commands.h"
#include "kestrel/task.h"
#include "merlin/frame.h"
#include "stm32f3xx.h"
#include "uart.h"
#include <stdint.h>

#define CS_PIN         1U
#define SPI3_FIRST_PIN 10U
#define SPI3_LAST_PIN  12U
#define SPI3_AF        6U
#define XFER_LEN       16U
#define TEST_SEQ       7U
#define CORRUPT_CRC    1   /* 1: flip last CRC byte, expect BAD_CRC */

static volatile uint8_t rx_buf[XFER_LEN];
static uint8_t req[XFER_LEN];

static uint8_t xfer(uint8_t tx)
{
    while (!(SPI3->SR & SPI_SR_TXE)) {
    }
    *(volatile uint8_t *)&SPI3->DR = tx;
    while (!(SPI3->SR & SPI_SR_RXNE)) {
    }
    return *(volatile uint8_t *)&SPI3->DR;
}

static void cs_low(void)  { GPIOB->BRR  = (1U << CS_PIN); }

static void cs_high(void)
{
    while (SPI3->SR & SPI_SR_BSY) {
    }
    GPIOB->BSRR = (1U << CS_PIN);
}

static void put_hex(uint8_t b)
{
    static const char hex[] = "0123456789abcdef";
    uart_putc(hex[b >> 4]);
    uart_putc(hex[b & 0x0F]);
    uart_putc(' ');
}

static void put_str(const char *s)
{
    while (*s) {
        uart_putc(*s++);
    }
}

void spi_master_test_init(void)
{
    RCC->AHBENR |= RCC_AHBENR_GPIOCEN | RCC_AHBENR_GPIOBEN;
    RCC->APB1ENR |= RCC_APB1ENR_SPI3EN;

    for (uint32_t i = SPI3_FIRST_PIN; i <= SPI3_LAST_PIN; i++) {
        GPIOC->MODER &= ~(3U << (i * 2));
        GPIOC->MODER |= (2U << (i * 2)); // alternate function
        GPIOC->AFR[1] &= ~(0xFU << ((i - 8) * 4));
        GPIOC->AFR[1] |= (SPI3_AF << ((i - 8) * 4));
    }

    GPIOB->BSRR = (1U << CS_PIN); // CS idle high first
    GPIOB->MODER &= ~(3U << (CS_PIN * 2));
    GPIOB->MODER |= (1U << (CS_PIN * 2)); // output

    SPI3->CR1 = SPI_CR1_MSTR | SPI_CR1_SSM | SPI_CR1_SSI | (5U << SPI_CR1_BR_Pos);
    SPI3->CR2 = SPI_CR2_DS_0 | SPI_CR2_DS_1 | SPI_CR2_DS_2 | SPI_CR2_FRXTH;
    SPI3->CR1 |= SPI_CR1_SPE;
}

void spi_master_test_task(void *arg)
{
    (void)arg;

    mec_frame_t f = {0};
    f.sof = MEC_FRAME_SOF_REQ;
    f.cmd = MEC_CMD_PING;
    f.seq = TEST_SEQ;
    f.len = 0;
    int req_len = mec_frame_encode(&f, req, sizeof(req));
    if (req_len < 0) {
        put_str("encode failed\r\n");
        for (;;) {
            kestrel_delay(1000);
        }
    }
#if CORRUPT_CRC
    req[req_len - 1] ^= 0xFFU;
#endif

    kestrel_delay(2000); // time to open picocom after RESET

    for (;;) {
        /* write transaction: request frame */
        cs_low();
        for (int i = 0; i < req_len; i++) {
            (void)xfer(req[i]);
        }
        cs_high();

        kestrel_delay(1); // T_RECOVER: let EXTI re-arm

        /* read transaction: zeros on MOSI */
        cs_low();
        for (uint8_t i = 0; i < XFER_LEN; i++) {
            rx_buf[i] = xfer(0x00);
        }
        cs_high();

        for (uint8_t i = 0; i < XFER_LEN; i++) {
            put_hex(rx_buf[i]);
        }
        put_str(" ok=");
        put_hex((uint8_t)spi_slave_req_ok());
        put_str("\r\n");

        kestrel_delay(100);
    }
}
