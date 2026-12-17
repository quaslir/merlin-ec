#include "drivers/spi_slave.h"
#include "kestrel/time.h"
#include "kestrel/task.h"
#include "merlin/events.h"
#include "proto/proto_task.h"
#ifdef MERLIN_SPI_SELFTEST
#include "selftest/spi_master_test.h"
#endif
#include "system/boot_id.h"
#include "system/reset_cause.h"
#include "clock.h"
#include "gpio.h"
#include "board/board.h"
#include "systick.h"
#include "uart.h"
#include "drivers/uart_rx.h"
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

static void ErrorHandler(void)
{
    for (;;) {
        __asm volatile("wfi");
    }
}

int main(void)
{
    reset_cause_init();
    if (clock_setup_72MHz() != CLOCK_OK) {
        ErrorHandler();
    }
    events_init();
    boot_id_init();
    systick_init(SystemCoreClock);
    uart_rx_init(115200);
    spi_slave_init();
    #ifdef MERLIN_SPI_SELFTEST
    spi_master_test_init();
    #endif
    gpio_enable_port(BOARD_LED_PORT);
    gpio_set_mode(BOARD_LED_PORT, BOARD_LED_PIN, GPIO_MODE_OUTPUT);

    kestrel_new_task(blink_task, NULL, 1);
    kestrel_new_task(proto_task, NULL, 2);
    #ifdef MERLIN_SPI_SELFTEST
    kestrel_new_task(spi_master_test_task, NULL, 3);
    #endif
    kestrel_start();
}
