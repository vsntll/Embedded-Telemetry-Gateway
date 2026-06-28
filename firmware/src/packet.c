#include "packet.h"

void packet_parser_init(packet_parser_t *parser) {
    parser->state = PARSER_STATE_SOF;
    parser->payload_idx = 0;
    parser->calculated_checksum = 0;
}

uint8_t packet_calculate_checksum(const packet_t *packet) {
    uint8_t sum = packet->type;
    sum += packet->len;
    for (uint8_t i = 0; i < packet->len; i++) {
        sum += packet->payload[i];
    }
    return sum;
}

bool packet_parser_feed(packet_parser_t *parser, uint8_t byte, packet_t *out_packet) {
    switch (parser->state) {
        case PARSER_STATE_SOF:
            if (byte == PACKET_SOF) {
                parser->state = PARSER_STATE_LEN;
                parser->packet.len = 0;
                parser->payload_idx = 0;
                parser->calculated_checksum = 0;
            }
            break;

        case PARSER_STATE_LEN:
            if (byte <= MAX_PAYLOAD_SIZE) {
                parser->packet.len = byte;
                parser->calculated_checksum += byte;
                parser->state = PARSER_STATE_TYPE;
            } else {
                parser->state = PARSER_STATE_SOF;
            }
            break;

        case PARSER_STATE_TYPE:
            parser->packet.type = byte;
            parser->calculated_checksum += byte;
            if (parser->packet.len > 0) {
                parser->state = PARSER_STATE_PAYLOAD;
            } else {
                parser->state = PARSER_STATE_CHECKSUM;
            }
            break;

        case PARSER_STATE_PAYLOAD:
            parser->packet.payload[parser->payload_idx++] = byte;
            parser->calculated_checksum += byte;
            if (parser->payload_idx >= parser->packet.len) {
                parser->state = PARSER_STATE_CHECKSUM;
            }
            break;

        case PARSER_STATE_CHECKSUM:
            parser->packet.checksum = byte;
            parser->state = PARSER_STATE_EOF;
            break;

        case PARSER_STATE_EOF:
            parser->state = PARSER_STATE_SOF;
            if (byte == PACKET_EOF) {
                if (parser->packet.checksum == parser->calculated_checksum) {
                    *out_packet = parser->packet;
                    return true;
                }
            }
            break;

        default:
            parser->state = PARSER_STATE_SOF;
            break;
    }
    return false;
}

uint16_t packet_serialize(const packet_t *packet, uint8_t *buffer, uint16_t max_len) {
    uint16_t required_len = 5 + packet->len; // SOF, LEN, TYPE, payload, CHECKSUM, EOF
    if (required_len > max_len) {
        return 0;
    }

    uint16_t idx = 0;
    buffer[idx++] = PACKET_SOF;
    buffer[idx++] = packet->len;
    buffer[idx++] = packet->type;

    for (uint8_t i = 0; i < packet->len; i++) {
        buffer[idx++] = packet->payload[i];
    }

    uint8_t checksum = packet_calculate_checksum(packet);
    buffer[idx++] = checksum;
    buffer[idx++] = PACKET_EOF;

    return idx;
}
