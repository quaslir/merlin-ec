#include "gpio_lines.h"
#include "board/board.h"
#include "gpio.h"
#include <stdint.h>
#include "kestrel/critical.h"
#include "merlin/events.h"
#include "merlin/status.h"
#include <stdbool.h>
#include "stm32f3xx.h"
typedef struct {
    GPIO_TypeDef *port;
    uint8_t pin;
    uint8_t caps;
    uint8_t config;
    bool initial_level;
    char name[GPIO_LINE_NAME_LEN];
} gpio_line_t;

#define EXP_CAPS                                                                \
    (GPIO_CAP_INPUT | GPIO_CAP_OUTPUT | GPIO_CAP_PULL_UP | GPIO_CAP_PULL_DOWN | \
     GPIO_CAP_OPEN_DRAIN | GPIO_CAP_IRQ_LEVEL | GPIO_CAP_IRQ_EDGE)

static const gpio_line_t lines[] = {
    { .port = BOARD_LED_PORT,
      .pin = BOARD_LED_PIN,
      .caps = GPIO_CAP_INPUT | GPIO_CAP_OUTPUT,
      .config = GPIO_CFG_OUTPUT,
      .initial_level = false,
      .name = "LD2" },
    { .port = BOARD_BTN_PORT,
      .pin = BOARD_BTN_PIN,
      .caps = GPIO_CAP_INPUT | GPIO_CAP_IRQ_LEVEL | GPIO_CAP_IRQ_EDGE,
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
static uint8_t irq_types[sizeof(lines) / sizeof(lines[0])];
static volatile uint32_t irq_enabled;
static volatile uint32_t irq_pending;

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

static int port_code(GPIO_TypeDef *port)
{
    if (port == GPIOA) {
        return 0;
    } else if (port == GPIOB) {
        return 1;
    } else if (port == GPIOC) {
        return 2;
    }

    return -1;
}

static bool irq_level_active(uint8_t i)
{
    bool high = lines[i].port->IDR & (1U << lines[i].pin);
    if (irq_types[i] == GPIO_IRQ_LEVEL_HIGH)
        return high;
    if (irq_types[i] == GPIO_IRQ_LEVEL_LOW)
        return !high;
    return false;
}
static void irq_update_event(void)
{
    if (irq_pending) {
        events_set(MEC_EVENT_GPIO);
    } else {
        events_clear(MEC_EVENT_GPIO);
    }
}

void gpio_lines_init(void)
{
    RCC->APB2ENR |= RCC_APB2ENR_SYSCFGEN;
    for (uint8_t i = 0; i < gpio_lines_count(); i++) {
        gpio_enable_port(lines[i].port);
        apply_config(i, lines[i].config, lines[i].initial_level);
        if (lines[i].caps & GPIO_CAP_IRQ_EDGE) {
            uint8_t pin = lines[i].pin;
            uint8_t reg = pin / 4;
            uint8_t shift = (pin % 4) * 4;
            SYSCFG->EXTICR[reg] &= ~(0xFu << shift);
            SYSCFG->EXTICR[reg] |= (uint32_t)port_code(lines[i].port) << shift;
        }
    }

    NVIC_SetPriority(EXTI9_5_IRQn, 5);
    NVIC_EnableIRQ(EXTI9_5_IRQn);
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
    if(config & GPIO_CFG_OUTPUT && irq_enabled & (1U << line)) {
        return MEC_STATUS_BUSY;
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
    info->irq_type = irq_types[line];
    return true;
}

uint8_t gpio_lines_set_irq_type(uint8_t line, uint8_t type)
{
    if (line >= gpio_lines_count() || type > GPIO_IRQ_LEVEL_LOW)
        return MEC_STATUS_INVALID_PARAM;
    if (type >= 1 && type < 4) {
        if (!(lines[line].caps & GPIO_CAP_IRQ_EDGE))
            return MEC_STATUS_UNSUPPORTED;
    } else if (type >= 4 && type <= 5) {
        if (!(lines[line].caps & GPIO_CAP_IRQ_LEVEL))
            return MEC_STATUS_UNSUPPORTED;
    }

    if (!(lines[line].caps & GPIO_CAP_IRQ_EDGE)) {
        return MEC_STATUS_OK;
    }

    bool rise = type != GPIO_IRQ_NONE && type != GPIO_IRQ_EDGE_FALLING;
    bool fall = type != GPIO_IRQ_NONE && type != GPIO_IRQ_EDGE_RISING;

    uint32_t bit = 1U << lines[line].pin;

    KESTREL_CRITICAL
    {
        irq_types[line] = type;
        if (rise) {
            EXTI->RTSR |= bit;
        } else {
            EXTI->RTSR &= ~bit;
        }

        if (fall) {
            EXTI->FTSR |= bit;
        } else {
            EXTI->FTSR &= ~bit;
        }

        irq_pending &= ~(1U << line);
        if (irq_enabled & (1U << line) && irq_level_active(line)) {
            irq_pending |= (1U << line);
        }

        irq_update_event();
    }

    return MEC_STATUS_OK;
}

void gpio_lines_exti_irq(void)
{
    for (uint8_t i = 0; i < gpio_lines_count(); i++) {
        uint32_t pin_bit = 1U << lines[i].pin; /* for EXTI and IDR */
        uint32_t line_bit = 1U << i;           /* for irq_enabled and irq_pending */
        if (!(lines[i].caps & GPIO_CAP_IRQ_EDGE))
            continue;
        if (!(pin_bit & EXTI->PR))
            continue;
        EXTI->PR = pin_bit;
        if (!(line_bit & irq_enabled))
            continue;
        bool high = lines[i].port->IDR & pin_bit;
        if (high && irq_types[i] == GPIO_IRQ_LEVEL_LOW)
            continue;
        if (!high && irq_types[i] == GPIO_IRQ_LEVEL_HIGH)
            continue;
        irq_pending |= line_bit;
    }

    irq_update_event();
}

uint8_t gpio_lines_set_irq_mask(uint32_t mask, uint32_t enable, uint32_t *enabled)
{
    if (mask & ~gpio_lines_valid_mask())
        return MEC_STATUS_INVALID_PARAM;

    for (uint8_t i = 0; i < gpio_lines_count(); i++) {
        uint32_t line_bit = 1U << i;
        if (!(mask & line_bit))
            continue;
        if (line_bit & enable && !(lines[i].caps & GPIO_CAP_IRQ_EDGE)) {
            return MEC_STATUS_UNSUPPORTED;
        }
    }

    KESTREL_CRITICAL
    {
        for (uint8_t i = 0; i < gpio_lines_count(); i++) {
            uint32_t line_bit = 1U << i;
            if (!(mask & line_bit))
                continue;
            if (!(lines[i].caps & GPIO_CAP_IRQ_EDGE))
                continue;
            uint32_t pin_bit = 1U << lines[i].pin;
            if (enable & line_bit) {
                if (!(irq_enabled & line_bit)) {
                    EXTI->PR = pin_bit;
                    irq_enabled |= line_bit;
                    EXTI->IMR |= pin_bit;
                    if (irq_level_active(i)) {
                        irq_pending |= line_bit;
                    }
                }
            } else {
                irq_pending &= ~line_bit;
                irq_enabled &= ~line_bit;
                EXTI->IMR &= ~pin_bit;
            }
        }
        irq_update_event();
        *enabled = irq_enabled;
    }

    return MEC_STATUS_OK;
}

uint32_t gpio_lines_irq_pending(void)
{
    return irq_pending;
}
void gpio_lines_irq_ack(uint32_t bits)
{
    KESTREL_CRITICAL
    {
        irq_pending &= ~bits;
        for (uint8_t i = 0; i < gpio_lines_count(); i++) {
            uint32_t bit = 1U << i;
            if (!(bits & bit) || !(irq_enabled & bit))
                continue;
            if (irq_level_active(i)) {
                irq_pending |= bit;
            }
        }
        irq_update_event();
    }
}
