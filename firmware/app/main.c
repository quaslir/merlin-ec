#include "kestrel/time.h"
#include "kestrel/task.h"
#include "proto/proto_task.h"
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
    reset_cause_init();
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
    if (clock_setup_72MHz() != CLOCK_OK) {
        ErrorHandler();
    }
    boot_id_init();
    systick_init(SystemCoreClock);
    uart_rx_init(115200);
    gpio_enable_port(BOARD_LED_PORT);
    gpio_set_mode(BOARD_LED_PORT, BOARD_LED_PIN, GPIO_MODE_OUTPUT);

    kestrel_new_task(blink_task, NULL, 1);
    kestrel_new_task(proto_task, NULL, 2);
    kestrel_start();
}
