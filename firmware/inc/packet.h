#ifndef PACKET_H
#define PACKET_H

#include <stdint.h>

/* v2 frame: SOF | LEN | CCSDS hdr (6) | data (n) | HMAC tag (16) | CRC-16 (2) | EOF
   LEN = 6 + n + 16. See docs/protocol.md. */
#define PACKET_SOF 0x7E
#define PACKET_EOF 0x7F
#define MAX_PAYLOAD_SIZE 64
#define CCSDS_HDR_SIZE 6
#define HMAC_TAG_SIZE 16
#define PACKET_OVERHEAD (1 + 1 + CCSDS_HDR_SIZE + HMAC_TAG_SIZE + 2 + 1)
#define MAX_FRAME_SIZE (PACKET_OVERHEAD + MAX_PAYLOAD_SIZE)

// Packet types (also used as the CCSDS APID)
#define MSG_TYPE_PING     0x01
#define MSG_TYPE_STATUS   0x02
#define MSG_TYPE_SPI_DATA 0x03
#define MSG_TYPE_ERROR    0x04
#define MSG_TYPE_COMMAND  0x05
#define MSG_TYPE_SENSOR   0x06

typedef struct {
    uint8_t type;
    uint8_t len;
    uint8_t payload[MAX_PAYLOAD_SIZE];
} packet_t;

/* Builds a v2 frame and advances the APID's 14-bit sequence count. Returns 0 if it doesn't fit. */
uint16_t packet_serialize(const packet_t *packet, uint8_t *buffer, uint16_t max_len);

#endif // PACKET_H
