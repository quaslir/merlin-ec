#include "uart_rx.h"
#include "kestrel/task.h"
#include "uart.h"
#include "kestrel/semaphore.h"
#include "stm32f3xx.h"
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include "kestrel/critical.h"

static uint8_t rx_buf[UART_RX_BUF_SIZE];
static volatile size_t rx_head;
static volatile size_t rx_tail;
static kestrel_sem_t rx_sem;
static volatile uart_rx_stats_t stats;

void USART2_IRQHandler(void)
{
    uint32_t isr = USART2->ISR;
    if (isr & USART_ISR_ORE) {
        USART2->ICR = USART_ICR_ORECF;
        stats.rx_overrun++;
    }
    if (isr & USART_ISR_RXNE) {
        uint8_t byte = (uint8_t)USART2->RDR;

        size_t next = (rx_head + 1) & (UART_RX_BUF_SIZE - 1);
        if (next == rx_tail) {
            stats.rx_dropped++;
        } else {
            rx_buf[rx_head] = byte;
            __DMB();
            rx_head = next;
            stats.rx_bytes++;
        }
        if (byte == 0x00) {
            kestrel_sem_give(&rx_sem);
        }
    }
}

bool uart_rx_init(uint32_t baud)
{
    if (!uart_init(baud)) {
        return false;
    }
    if (kestrel_sem_init(&rx_sem, 0, 1) != KESTREL_OK) {
        return false;
    }
    rx_head = 0;
    rx_tail = 0;
    stats.rx_bytes = 0;
    stats.rx_dropped = 0;
    stats.rx_overrun = 0;

    USART2->CR1 |= USART_CR1_RXNEIE;
    NVIC_SetPriority(USART2_IRQn, 6);
    NVIC_EnableIRQ(USART2_IRQn);
    return true;
}
bool uart_rx_wait(uint32_t timeout_ms)
{
    return kestrel_sem_take(&rx_sem, timeout_ms) == KESTREL_OK;
}
size_t uart_rx_read(uint8_t *dst, size_t max)
{
    size_t read = 0;

    while (rx_tail != rx_head && read < max) {
        dst[read] = rx_buf[rx_tail];
        rx_tail = (rx_tail + 1) & (UART_RX_BUF_SIZE - 1);
        read++;
    }

    return read;
}
void uart_rx_get_stats(uart_rx_stats_t *out)
{
    KESTREL_CRITICAL
    {
        *out = stats;
    }
}
