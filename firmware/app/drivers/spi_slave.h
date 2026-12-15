#ifndef SPI_SLAVE_MERLIN_H
#define SPI_SLAVE_MERLIN_H

#include <stdint.h>
void spi_slave_init(void);
uint16_t spi_slave_last_rx_len(void);
#endif
