#include "merlin_ec.h"
#include <linux/unaligned.h>
static int merlin_ec_gpio_get(struct gpio_chip*gc, unsigned int offset) {
    struct merlin_ec* ec = gpiochip_get_data(gc);
    u8 payload[MEC_GPIO_GET_REQ_LEN];
    u8 response_buffer[MEC_GPIO_GET_RESP_LEN];

    put_unaligned_le32(BIT(offset), payload);

    int ret = merlin_ec_request(ec,MEC_CMD_GPIO_GET, payload, MEC_GPIO_GET_REQ_LEN, response_buffer, MEC_GPIO_GET_RESP_LEN);

    if(ret) {
        return ret;
    }

    u32 values = get_unaligned_le32(response_buffer);

    return !!(values & BIT(offset));


}

static int merlin_ec_gpio_set(struct gpio_chip*gc, unsigned int offset, int value) {
struct merlin_ec * ec = gpiochip_get_data(gc);
u8 payload[MEC_GPIO_SET_REQ_LEN];
put_unaligned_le32(BIT(offset), payload + MEC_GPIO_SET_OFF_MASK);
put_unaligned_le32(value != 0 ? BIT(offset) : 0, payload + MEC_GPIO_SET_OFF_VALUES);
return merlin_ec_transact(ec, MEC_CMD_GPIO_SET, payload, MEC_GPIO_SET_REQ_LEN,NULL, 0);
}
