#include "gpio_lines.h"
#include "board/board.h"
#include "gpio.h"
#include <stdint.h>
#include "stm32f3xx.h"
#include <stdbool.h>


typedef struct {
    GPIO_TypeDef* port;
    uint8_t pin;
    uint8_t caps;
    uint8_t config;
    bool initial_level;
    char name[GPIO_LINE_NAME_LEN];
} gpio_line_t;

static const gpio_line_t lines[] = {
{.port = BOARD_LED_PORT, .pin = BOARD_LED_PIN, .caps = GPIO_CAP_INPUT | GPIO_CAP_OUTPUT, .config = GPIO_CFG_OUTPUT, .initial_level = false, .name = "LD2"},
{.port = BOARD_BTN_PORT, .pin = BOARD_BTN_PIN, .caps = GPIO_CAP_INPUT, .config = GPIO_CFG_BIAS_NONE, .initial_level = false, .name = "B1"}
};

void gpio_lines_init(void) {
    for(uint8_t i = 0; i < gpio_lines_count(); i++) {
        const gpio_line_t*l = &lines[i];
        bool output = l->config & GPIO_CFG_OUTPUT;
        gpio_enable_port(l->port);
        if(output) {
            gpio_put(l->port, l->pin, l->initial_level);
            gpio_set_otype(l->port, l->pin, l->config & GPIO_CFG_OPEN_DRAIN ? GPIO_OTYPE_OPEN_DRAIN : GPIO_OTYPE_PUSH_PULL);
        }

        gpio_set_pull(l->port, l->pin, (gpio_pull_t) ((l->config & GPIO_CFG_BIAS_MASK) >> GPIO_CFG_BIAS_SHIFT));
        gpio_set_mode(l->port, l->pin, output ? GPIO_MODE_OUTPUT : GPIO_MODE_INPUT);
    }
}
uint8_t gpio_lines_count(void) {
    return sizeof(lines) / sizeof(lines[0]);
}
