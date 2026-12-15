#ifndef UART_RX_MERLIN_H
#define UART_RX_MERLIN_H

/*
 * Interrupt-driven UART receive path (USART2, see board.h).
 *
 * The USART2 IRQ pushes each received byte into a ring buffer and gives a
 * semaphore whenever it sees 0x00, the COBS frame delimiter, so a task can
 * sleep in uart_rx_wait() until at least one full frame may be available
 * and then drain it with uart_rx_read().
 *
 * Single consumer: uart_rx_wait()/uart_rx_read() must be called from one
 * task only.
 */

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

/* Ring buffer size in bytes; holds at most UART_RX_BUF_SIZE - 1 bytes. */
#define UART_RX_BUF_SIZE 512U

/* Receive counters, maintained by the IRQ handler. */
typedef struct {
    uint64_t rx_bytes;   /* bytes stored in the ring buffer              */
    uint32_t rx_overrun; /* hardware overruns (ORE): bytes lost in USART */
    uint32_t rx_dropped; /* bytes discarded because the buffer was full  */
} uart_rx_stats_t;

/*
 * Set up the UART at `baud`, clear the buffer and counters, and enable the
 * RX interrupt. Returns false if the UART or the semaphore cannot be set up.
 */
bool uart_rx_init(uint32_t baud);

/*
 * Block for up to timeout_ms until a 0x00 delimiter has been received.
 * The semaphore is binary: several delimiters received before the call
 * wake it only once, so after waking, read until uart_rx_read() returns 0.
 * Returns true when woken by a delimiter, false on timeout.
 */
bool uart_rx_wait(uint32_t timeout_ms);

/*
 * Copy up to max buffered bytes into dst without blocking.
 * Returns the number of bytes copied (0 if the buffer is empty).
 */
size_t uart_rx_read(uint8_t *dst, size_t max);

/* Take a consistent snapshot of the receive counters into *out. */
void uart_rx_get_stats(uart_rx_stats_t *out);

/* The ring buffer index wrap uses a mask, so the size must be 2^n. */
_Static_assert((UART_RX_BUF_SIZE & (UART_RX_BUF_SIZE - 1U)) == 0U,
               "UART_RX_BUF_SIZE must be a power of two");
#endif
