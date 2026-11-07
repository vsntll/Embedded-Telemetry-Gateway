#ifndef CRC16_H
#define CRC16_H

#include <stdint.h>

/* CRC-16-CCITT: poly 0x1021, init 0xFFFF, no reflection (check "123456789" = 0x29B1). */
uint16_t crc16_ccitt(const uint8_t *data, uint16_t len);

#endif
