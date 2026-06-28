#ifndef SPI_H
#define SPI_H

#include <stdint.h>

void spi_init(void);
uint8_t spi_transfer(uint8_t data);
void spi_read_flash_id(uint8_t *manufacturer_id, uint8_t *mem_type, uint8_t *capacity);
void spi_read_flash_data(uint32_t address, uint8_t *buffer, uint16_t length);

#endif // SPI_H
