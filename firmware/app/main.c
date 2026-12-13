#include "kestrel/time.h"
#include "kestrel/task.h"
#include "clock.h"
#include "gpio.h"
#include "board.h"
#include "systick.h"
#include "uart.h"
#include "uart_rx.h"
#include <stddef.h>
#include <stddef.h>
#include <stdint.h>
static void blink_task(void *arg)
{
    (void)arg;
    uint32_t last = kestrel_get_ticks();
    bool on = false;
    for (;;) {
        (void)kestrel_delay_until(&last, 500);
        on = !on;
        gpio_put(BOARD_LED_PORT, BOARD_LED_PIN, on);
    }
}

static void uart_echo_task(void * arg) {
    (void) arg;

    uint8_t buf[64];

    for(;;) {
        uart_rx_wait(10);
        size_t n = uart_rx_read(buf, sizeof(buf));

        for(size_t i = 0; i < n; i++) {
            uart_putc(buf[i]);
        }
    }
}


static void ErrorHandler(void)
{
    for (;;) {
        __asm volatile("wfi");
    }
}

int main(void)
{
    if (clock_setup_72MHz() != CLOCK_OK) {
        ErrorHandler();
    }

    systick_init(SystemCoreClock);
    uart_rx_init(115200);
    gpio_enable_port(BOARD_LED_PORT);
    gpio_set_mode(BOARD_LED_PORT, BOARD_LED_PIN, GPIO_MODE_OUTPUT);

    kestrel_new_task(blink_task, NULL, 1);
    kestrel_new_task(uart_echo_task, NULL, 2);
    kestrel_start();
}
