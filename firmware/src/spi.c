#include "spi.h"

#define SPI1_BASE 0x40013000
#define SPI1_CR1  (*(volatile uint32_t *)(SPI1_BASE + 0x00))
#define SPI1_SR   (*(volatile uint32_t *)(SPI1_BASE + 0x08))
#define SPI1_DR   (*(volatile uint32_t *)(SPI1_BASE + 0x0C))

#define SPI_CR1_SPE   (1 << 6)
#define SPI_CR1_MSTR  (1 << 2)
#define SPI_CR1_SSM   (1 << 9)
#define SPI_CR1_SSI   (1 << 8)

#define SPI_SR_TXE    (1 << 1)
#define SPI_SR_RXNE   (1 << 0)
#define SPI_SR_BSY    (1 << 7)

void spi_init(void) {
    SPI1_CR1 = SPI_CR1_SPE | SPI_CR1_MSTR | SPI_CR1_SSM | SPI_CR1_SSI;
}

uint8_t spi_transfer(uint8_t data) {
    while (!(SPI1_SR & SPI_SR_TXE));
    SPI1_DR = data;
    while (!(SPI1_SR & SPI_SR_RXNE));
    return (uint8_t)SPI1_DR;
}

void spi_read_flash_id(uint8_t *manufacturer_id, uint8_t *mem_type, uint8_t *capacity) {
    spi_transfer(0x9F);
    *manufacturer_id = spi_transfer(0x00);
    *mem_type = spi_transfer(0x00);
    *capacity = spi_transfer(0x00);
}

void spi_read_flash_data(uint32_t address, uint8_t *buffer, uint16_t length) {
    spi_transfer(0x03);
    spi_transfer((uint8_t)((address >> 16) & 0xFF));
    spi_transfer((uint8_t)((address >> 8) & 0xFF));
    spi_transfer((uint8_t)(address & 0xFF));

    for (uint16_t i = 0; i < length; i++) {
        buffer[i] = spi_transfer(0x00);
    }
}
