#ifndef GPIO_LINES_MERLIN_H
#define GPIO_LINES_MERLIN_H
#include <stdint.h>
#include <stdbool.h>
/* Line capabilities (GPIO_GET_INFO.caps), protocol.md §12.3 */

#define GPIO_CAP_INPUT          (1U << 0)
#define GPIO_CAP_OUTPUT         (1U << 1)
#define GPIO_CAP_PULL_UP        (1U << 2)
#define GPIO_CAP_PULL_DOWN      (1U << 3)
#define GPIO_CAP_OPEN_DRAIN     (1U << 4)
#define GPIO_CAP_IRQ_EDGE       (1U << 5)
#define GPIO_CAP_IRQ_LEVEL      (1U << 6)

/* Line configuration (GPIO_SET_CONFIG.config) */
#define GPIO_CFG_OUTPUT         (1U << 0) /* 0 = input, 1 = output */
#define GPIO_CFG_OPEN_DRAIN     (1U << 1) /* 0 = push-pull */
#define GPIO_CFG_BIAS_SHIFT     2U
#define GPIO_CFG_BIAS_MASK      (3U << GPIO_CFG_BIAS_SHIFT)
#define GPIO_CFG_BIAS_NONE      (0U << GPIO_CFG_BIAS_SHIFT)
#define GPIO_CFG_BIAS_PULL_UP   (1U << GPIO_CFG_BIAS_SHIFT)
#define GPIO_CFG_BIAS_PULL_DOWN (2U << GPIO_CFG_BIAS_SHIFT)
#define GPIO_CFG_RESERVED       0xF0U /* must be 0 */

#define GPIO_LINE_NAME_LEN      16U /* NUL-padded */

/* GPIO_IRQ_SET_TYPE.type, protocol.md §12.3 */
#define GPIO_IRQ_NONE           0U
#define GPIO_IRQ_EDGE_RISING    1U
#define GPIO_IRQ_EDGE_FALLING   2U
#define GPIO_IRQ_EDGE_BOTH      3U
#define GPIO_IRQ_LEVEL_HIGH     4U
#define GPIO_IRQ_LEVEL_LOW      5U

typedef struct {
    uint8_t caps;
    uint8_t config;
    const char *name;
    uint8_t irq_type;
} gpio_line_info_t;

void gpio_lines_init(void);
uint8_t gpio_lines_count(void);
uint32_t gpio_lines_read(uint32_t mask);
uint32_t gpio_lines_valid_mask(void);
uint8_t gpio_lines_write(uint32_t mask, uint32_t value);
uint8_t gpio_lines_configure(uint8_t line, uint8_t config, uint8_t value);
bool gpio_lines_get_info(uint8_t line, gpio_line_info_t *info);
uint8_t gpio_lines_set_irq_type(uint8_t line, uint8_t type);
uint32_t gpio_lines_irq_pending(void);
void gpio_lines_irq_ack(uint32_t bits);
uint8_t gpio_lines_set_irq_mask(uint32_t mask, uint32_t enable, uint32_t *enabled);
void gpio_lines_exti_irq(void);
#endif
