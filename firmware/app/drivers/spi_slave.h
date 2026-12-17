#ifndef SPI_SLAVE_MERLIN_H
#define SPI_SLAVE_MERLIN_H

#include <stdint.h>
#include <stdbool.h>
#include "merlin/frame.h"
typedef enum {
    SPI_REQ_NONE = 0,   /* no request: ISR may accept a new one   */
    SPI_REQ_READY,      /* accepted by ISR, waiting for the task  */
    SPI_REQ_TAKEN,      /* task is dispatching it                 */
} spi_req_state_t;

void spi_slave_init(void);
uint16_t spi_slave_last_rx_len(void);
uint32_t spi_slave_req_ok(void);
uint32_t spi_slave_replay_hits(void);
bool spi_slave_take_request(mec_frame_t* out);
void spi_slave_respond(const mec_frame_t* resp);
#endif
