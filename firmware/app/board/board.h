/* SPDX-License-Identifier: MIT */
/*
 * board.h — NUCLEO-F303RE pin and clock map for merlin-ec.
 *
 * Source of truth: docs/architecture.md, "Pin map". Keep both in sync.
 * References: UM1724 (Nucleo-64), DS9118 (alternate functions), RM0316.
 */
#ifndef MERLIN_EC_BOARD_H
#define MERLIN_EC_BOARD_H

#include "stm32f3xx.h"

/* ---- Clocks ------------------------------------------------------------ */
#define BOARD_HSE_HZ       8000000U  /* MCO from ST-LINK, HSE bypass   */
#define BOARD_SYSCLK_HZ    72000000U /* HSE x9 via PLL                 */
#define BOARD_APB1_HZ      36000000U /* SPI2, USART2, DAC, TIM2-7      */
#define BOARD_APB2_HZ      72000000U

/* ---- User LED / button ------------------------------------------------- */
#define BOARD_LED_PORT     GPIOA /* LD2, active high (D13)         */
#define BOARD_LED_PIN      5U

#define BOARD_BTN_PORT     GPIOC /* B1 USER, active low            */
#define BOARD_BTN_PIN      13U

/* ---- Expansion GPIO lines (protocol.md §12.3) -------------------------- */
/* Pin numbers are unique across ports, so each line can own its EXTI. */
#define BOARD_EXP0_PORT    GPIOA /* Arduino D2                     */
#define BOARD_EXP0_PIN     10U
#define BOARD_EXP1_PORT    GPIOB /* Arduino D4                     */
#define BOARD_EXP1_PIN     5U
#define BOARD_EXP2_PORT    GPIOA /* Arduino D8                     */
#define BOARD_EXP2_PIN     9U
#define BOARD_EXP3_PORT    GPIOC /* Arduino D9                     */
#define BOARD_EXP3_PIN     7U

/* ---- SPI2: slave link to Raspberry Pi 5 (SPI0) ------------------------- */
#define BOARD_SPI          SPI2
#define BOARD_SPI_PORT     GPIOB
#define BOARD_SPI_NSS_PIN  12U /* <- Pi CE0, GPIO8               */
#define BOARD_SPI_SCK_PIN  13U /* <- Pi SCLK, GPIO11             */
#define BOARD_SPI_MISO_PIN 14U /* -> Pi MISO, GPIO9              */
#define BOARD_SPI_MOSI_PIN 15U /* <- Pi MOSI, GPIO10             */
#define BOARD_SPI_AF       5U  /* AF5 = SPI2 on PB12..PB15       */

/* ---- Lines to the Pi --------------------------------------------------- */
/* IRQ (protocol.md §10): active low, push-pull. Pi side: GPIO25 (pin 22). */
#define BOARD_EC_IRQ_PORT  GPIOA
#define BOARD_EC_IRQ_PIN   8U

#define BOARD_PIPWR_PORT   GPIOx_TBD /* -> Pi 5 J2 power button, OD    */
#define BOARD_PIPWR_PIN    0U        /* TBD                            */
/* STM32 NRST is driven by a Pi GPIO; it is not an STM32 pin, so not here. */

/* ---- Analog ------------------------------------------------------------ */
#define BOARD_DAC          DAC1
#define BOARD_DAC_PORT     GPIOA
#define BOARD_DAC_PIN      4U /* DAC1_OUT1 (Arduino A2)         */

#define BOARD_ADC          ADC1
#define BOARD_ADC_PORT     GPIOA
#define BOARD_ADC_PIN      0U /* ADC1_IN1 (Arduino A0)          */
#define BOARD_ADC_CHANNEL  1U

/* ---- Debug UART: USART2 via ST-LINK VCP -------------------------------- */
#define BOARD_UART         USART2
#define BOARD_UART_PORT    GPIOA
#define BOARD_UART_TX_PIN  2U
#define BOARD_UART_RX_PIN  3U
#define BOARD_UART_AF      7U /* AF7 = USART2                   */
#define BOARD_UART_BAUD    115200U

#endif /* MERLIN_EC_BOARD_H */
