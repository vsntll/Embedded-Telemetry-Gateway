#include "uart.h"
#include "ring_buffer.h"
#include <stdio.h>
#include <stdarg.h>

#define USART1_BASE 0x40011000
#define USART1_SR   (*(volatile uint32_t *)(USART1_BASE + 0x00))
#define USART1_DR   (*(volatile uint32_t *)(USART1_BASE + 0x04))
#define USART1_BRR  (*(volatile uint32_t *)(USART1_BASE + 0x08))
#define USART1_CR1  (*(volatile uint32_t *)(USART1_BASE + 0x0C))

#define USART2_BASE 0x40004400
#define USART2_SR   (*(volatile uint32_t *)(USART2_BASE + 0x00))
#define USART2_DR   (*(volatile uint32_t *)(USART2_BASE + 0x04))
#define USART2_BRR  (*(volatile uint32_t *)(USART2_BASE + 0x08))
#define USART2_CR1  (*(volatile uint32_t *)(USART2_BASE + 0x0C))

#define USART_SR_TXE   (1 << 7)
#define USART_SR_RXNE  (1 << 5)

#define USART_CR1_UE   (1 << 13)
#define USART_CR1_TE   (1 << 3)
#define USART_CR1_RE   (1 << 2)

static ring_buffer_t rx_queue;
static ring_buffer_t tx_queue;

void uart_init(void) {
    ring_buffer_init(&rx_queue);
    ring_buffer_init(&tx_queue);

    USART1_CR1 = USART_CR1_UE | USART_CR1_TE | USART_CR1_RE;
    USART1_BRR = 0x683;
}

void uart_poll(void) {
    if (USART1_SR & USART_SR_RXNE) {
        uint8_t byte = (uint8_t)(USART1_DR & 0xFF);
        ring_buffer_push(&rx_queue, byte);
    }

    if ((USART1_SR & USART_SR_TXE) && !ring_buffer_is_empty(&tx_queue)) {
        uint8_t byte;
        if (ring_buffer_pop(&tx_queue, &byte)) {
            USART1_DR = byte;
        }
    }
}

int uart_putc(char c) {
    while (ring_buffer_is_full(&tx_queue)) {
        uart_poll();
    }
    ring_buffer_push(&tx_queue, (uint8_t)c);
    uart_poll();
    return 1;
}

int uart_getc(char *c) {
    uint8_t val;
    if (ring_buffer_pop(&rx_queue, &val)) {
        *c = (char)val;
        return 1;
    }
    return 0;
}

bool uart_rx_empty(void) {
    return ring_buffer_is_empty(&rx_queue);
}

int uart_write(const uint8_t *data, uint16_t len) {
    int written = 0;
    for (uint16_t i = 0; i < len; i++) {
        uart_putc((char)data[i]);
        written++;
    }
    return written;
}

int uart_read(uint8_t *data, uint16_t len) {
    int bytes_read = 0;
    while (bytes_read < len) {
        char c;
        if (uart_getc(&c)) {
            data[bytes_read++] = (uint8_t)c;
        } else {
            break;
        }
    }
    return bytes_read;
}

void uart2_init(void) {
    USART2_CR1 = USART_CR1_UE | USART_CR1_TE | USART_CR1_RE;
    USART2_BRR = 0x683;
}

void uart2_putc(char c) {
    while (!(USART2_SR & USART_SR_TXE));
    USART2_DR = c;
}

int uart2_write(const uint8_t *data, uint16_t len) {
    for (uint16_t i = 0; i < len; i++) {
        uart2_putc((char)data[i]);
    }
    return len;
}

void uart_printf(const char *format, ...) {
    char buf[128];
    va_list args;
    va_start(args, format);
    int len = vsnprintf(buf, sizeof(buf), format, args);
    va_end(args);

    if (len > 0) {
        uart_write((const uint8_t *)buf, (uint16_t)len);
    }
}
