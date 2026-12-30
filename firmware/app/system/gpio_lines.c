#include "gpio_lines.h"
#include "board/board.h"
#include "gpio.h"
#include <stdint.h>
#include "merlin/status.h"
#include <stdbool.h>

typedef struct {
    GPIO_TypeDef *port;
    uint8_t pin;
    uint8_t caps;
    uint8_t config;
    bool initial_level;
    char name[GPIO_LINE_NAME_LEN];
} gpio_line_t;

#define EXP_CAPS \
    (GPIO_CAP_INPUT | GPIO_CAP_OUTPUT | GPIO_CAP_PULL_UP | GPIO_CAP_PULL_DOWN | GPIO_CAP_OPEN_DRAIN)

static const gpio_line_t lines[] = {
    { .port = BOARD_LED_PORT,
      .pin = BOARD_LED_PIN,
      .caps = GPIO_CAP_INPUT | GPIO_CAP_OUTPUT,
      .config = GPIO_CFG_OUTPUT,
      .initial_level = false,
      .name = "LD2" },
    { .port = BOARD_BTN_PORT,
      .pin = BOARD_BTN_PIN,
      .caps = GPIO_CAP_INPUT,
      .config = GPIO_CFG_BIAS_NONE,
      .initial_level = false,
      .name = "B1" },
    { .port = BOARD_EXP0_PORT,
      .pin = BOARD_EXP0_PIN,
      .caps = EXP_CAPS,
      .config = GPIO_CFG_BIAS_NONE,
      .initial_level = false,
      .name = "EXP0" },
    { .port = BOARD_EXP1_PORT,
      .pin = BOARD_EXP1_PIN,
      .caps = EXP_CAPS,
      .config = GPIO_CFG_BIAS_NONE,
      .initial_level = false,
      .name = "EXP1" },
    { .port = BOARD_EXP2_PORT,
      .pin = BOARD_EXP2_PIN,
      .caps = EXP_CAPS,
      .config = GPIO_CFG_BIAS_NONE,
      .initial_level = false,
      .name = "EXP2" },
    { .port = BOARD_EXP3_PORT,
      .pin = BOARD_EXP3_PIN,
      .caps = EXP_CAPS,
      .config = GPIO_CFG_BIAS_NONE,
      .initial_level = false,
      .name = "EXP3" },
};

static uint8_t gpio_configuration[sizeof(lines) / sizeof(lines[0])];

static void apply_config(uint8_t line, uint8_t config, bool level)
{
    const gpio_line_t *l = &lines[line];
    gpio_configuration[line] = config;
    bool output = config & GPIO_CFG_OUTPUT;
    if (output) {
        gpio_put(l->port, l->pin, level);
        gpio_set_otype(l->port, l->pin,
                       config & GPIO_CFG_OPEN_DRAIN ? GPIO_OTYPE_OPEN_DRAIN : GPIO_OTYPE_PUSH_PULL);
    }

    gpio_set_pull(l->port, l->pin,
                  (gpio_pull_t)((config & GPIO_CFG_BIAS_MASK) >> GPIO_CFG_BIAS_SHIFT));
    gpio_set_mode(l->port, l->pin, output ? GPIO_MODE_OUTPUT : GPIO_MODE_INPUT);
}

void gpio_lines_init(void)
{
    for (uint8_t i = 0; i < gpio_lines_count(); i++) {
        gpio_enable_port(lines[i].port);
        apply_config(i, lines[i].config, lines[i].initial_level);
    }
}
uint8_t gpio_lines_count(void)
{
    return sizeof(lines) / sizeof(lines[0]);
}

uint32_t gpio_lines_read(uint32_t mask)
{
    uint32_t result = 0;

    for (uint8_t i = 0; i < gpio_lines_count(); i++) {
        if (!(mask & (1U << i)))
            continue;
        const gpio_line_t *l = &lines[i];
        if (l->port->IDR & (1U << l->pin)) {
            result |= (1U << i);
        }
    }

    return result;
}

uint32_t gpio_lines_valid_mask(void)
{
    return (1U << gpio_lines_count()) - 1U;
}

uint8_t gpio_lines_write(uint32_t mask, uint32_t value)
{
    if (mask & ~gpio_lines_valid_mask())
        return MEC_STATUS_INVALID_PARAM;

    for (uint8_t i = 0; i < gpio_lines_count(); i++) {
        if (mask & (1U << i) && !(gpio_configuration[i] & GPIO_CFG_OUTPUT)) {
            return MEC_STATUS_NOT_PERMITTED;
        }
    }

    for (uint8_t i = 0; i < gpio_lines_count(); i++) {
        if (mask & (1U << i)) {
            const gpio_line_t *l = &lines[i];
            gpio_put(l->port, l->pin, value & (1U << i));
        }
    }

    return MEC_STATUS_OK;
}

uint8_t gpio_lines_configure(uint8_t line, uint8_t config, uint8_t value)
{
    if (line >= gpio_lines_count()) {
        return MEC_STATUS_INVALID_PARAM;
    }
    if (config & GPIO_CFG_RESERVED) {
        return MEC_STATUS_INVALID_PARAM;
    }
    uint8_t bias = config & GPIO_CFG_BIAS_MASK;

    if (bias == GPIO_CFG_BIAS_MASK) {
        return MEC_STATUS_INVALID_PARAM;
    }

    if (value > 1) {
        return MEC_STATUS_INVALID_PARAM;
    }

    uint8_t need = 0;
    need |= (config & GPIO_CFG_OUTPUT) ? GPIO_CAP_OUTPUT : GPIO_CAP_INPUT;
    need |= (config & GPIO_CFG_OPEN_DRAIN) ? GPIO_CAP_OPEN_DRAIN : 0;
    need |= bias == GPIO_CFG_BIAS_PULL_UP ? GPIO_CAP_PULL_UP : 0;
    need |= bias == GPIO_CFG_BIAS_PULL_DOWN ? GPIO_CAP_PULL_DOWN : 0;

    if (need & ~lines[line].caps) {
        return MEC_STATUS_UNSUPPORTED;
    }

    apply_config(line, config, value);
    return MEC_STATUS_OK;
}

bool gpio_lines_get_info(uint8_t line, gpio_line_info_t *info)
{
    if (line >= gpio_lines_count())
        return false;
    const gpio_line_t *l = &lines[line];
    info->caps = l->caps;
    info->name = l->name;
    info->config = gpio_configuration[line];

    return true;
}
