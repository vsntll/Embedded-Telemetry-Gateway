#ifndef PACKET_H
#define PACKET_H

#include <stdint.h>
#include <stdbool.h>

#define PACKET_SOF 0x7E
#define PACKET_EOF 0x7F
#define MAX_PAYLOAD_SIZE 64

// Packet types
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
    uint8_t checksum;
} packet_t;

typedef enum {
    PARSER_STATE_SOF = 0,
    PARSER_STATE_LEN,
    PARSER_STATE_TYPE,
    PARSER_STATE_PAYLOAD,
    PARSER_STATE_CHECKSUM,
    PARSER_STATE_EOF
} parser_state_t;

typedef struct {
    parser_state_t state;
    packet_t packet;
    uint8_t payload_idx;
    uint8_t calculated_checksum;
} packet_parser_t;

void packet_parser_init(packet_parser_t *parser);
bool packet_parser_feed(packet_parser_t *parser, uint8_t byte, packet_t *out_packet);
uint8_t packet_calculate_checksum(const packet_t *packet);
uint16_t packet_serialize(const packet_t *packet, uint8_t *buffer, uint16_t max_len);

#endif // PACKET_H
