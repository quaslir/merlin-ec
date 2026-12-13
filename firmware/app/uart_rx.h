#ifndef UART_RX_MERLIN_H
#define UART_RX_MERLIN_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#define UART_RX_BUF_SIZE 512U

typedef struct {
    uint64_t rx_bytes;
    uint32_t rx_overrun;
    uint32_t rx_dropped;
}uart_rx_stats_t;

bool uart_rx_init(uint32_t baud);
bool uart_rx_wait(uint32_t timeout_ms);
size_t uart_rx_read(uint8_t*dst, size_t max);
void uart_rx_get_stats(uart_rx_stats_t * out);

_Static_assert((UART_RX_BUF_SIZE & (UART_RX_BUF_SIZE - 1U)) == 0U, "UART_RX_BUF_SIZE must be a power of two");
#endif
