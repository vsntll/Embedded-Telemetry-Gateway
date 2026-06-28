#ifndef UART_H
#define UART_H

#include <stdint.h>
#include <stdbool.h>

void uart_init(void);
void uart_poll(void);

int uart_write(const uint8_t *data, uint16_t len);
int uart_read(uint8_t *data, uint16_t len);
int uart_putc(char c);
int uart_getc(char *c);
bool uart_rx_empty(void);

void uart2_init(void);
void uart2_putc(char c);
int uart2_write(const uint8_t *data, uint16_t len);

void uart_printf(const char *format, ...);

#endif // UART_H
