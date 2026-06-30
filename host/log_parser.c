/*
 * log_parser.c
 *
 * Reads a binary telemetry stream from stdin and prints a human-readable
 * summary of every framed packet.  Pipe tcp_client output here or redirect
 * a captured log file:
 *
 *   tcp_client.exe 127.0.0.1 12346 | log_parser.exe
 *   log_parser.exe < capture.bin
 *
 * Frame format:
 *   [SOF 0x7E] [LEN] [TYPE] [PAYLOAD x LEN] [CHECKSUM] [EOF 0x7F]
 *
 * Checksum = 8-bit sum of (TYPE + LEN + all PAYLOAD bytes).
 */

#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>

#define PACKET_SOF       0x7E
#define PACKET_EOF       0x7F
#define MAX_PAYLOAD_SIZE 64

#define MSG_TYPE_PING     0x01
#define MSG_TYPE_STATUS   0x02
#define MSG_TYPE_SPI_DATA 0x03
#define MSG_TYPE_ERROR    0x04
#define MSG_TYPE_COMMAND  0x05

typedef struct {
    uint8_t type;
    uint8_t len;
    uint8_t payload[MAX_PAYLOAD_SIZE];
    uint8_t checksum;
} packet_t;

typedef enum {
    STATE_SOF,
    STATE_LEN,
    STATE_TYPE,
    STATE_PAYLOAD,
    STATE_CHECKSUM,
    STATE_EOF
} parser_state_t;

static uint8_t calc_checksum(const packet_t *pkt) {
    uint8_t sum = pkt->type + pkt->len;
    for (uint8_t i = 0; i < pkt->len; i++) sum += pkt->payload[i];
    return sum;
}

static const char *type_name(uint8_t type) {
    switch (type) {
        case MSG_TYPE_PING:     return "PING";
        case MSG_TYPE_STATUS:   return "STATUS";
        case MSG_TYPE_SPI_DATA: return "SPI_DATA";
        case MSG_TYPE_ERROR:    return "ERROR";
        case MSG_TYPE_COMMAND:  return "COMMAND";
        default:                return "UNKNOWN";
    }
}

static void print_packet(const packet_t *pkt, bool checksum_ok) {
    printf("--- Packet ---\n");
    printf("  Type:     0x%02X (%s)\n", pkt->type, type_name(pkt->type));
    printf("  Length:   %u bytes\n", pkt->len);
    printf("  Checksum: 0x%02X [%s]\n", pkt->checksum, checksum_ok ? "OK" : "FAIL");

    if (pkt->type == MSG_TYPE_STATUS && pkt->len >= 10) {
        uint32_t uptime = ((uint32_t)pkt->payload[0] << 24) |
                          ((uint32_t)pkt->payload[1] << 16) |
                          ((uint32_t)pkt->payload[2] << 8)  |
                           (uint32_t)pkt->payload[3];
        uint16_t tx  = (uint16_t)(((uint16_t)pkt->payload[4] << 8) | pkt->payload[5]);
        uint16_t rx  = (uint16_t)(((uint16_t)pkt->payload[6] << 8) | pkt->payload[7]);
        uint16_t err = (uint16_t)(((uint16_t)pkt->payload[8] << 8) | pkt->payload[9]);
        printf("  Uptime:   %lu ms\n", (unsigned long)uptime);
        printf("  Tx: %u  Rx: %u  Err: %u\n", tx, rx, err);
        return;
    }

    if (pkt->len == 0) return;

    printf("  Payload:  ");
    for (uint8_t i = 0; i < pkt->len; i++) printf("%02X ", pkt->payload[i]);
    printf("\n");

    /* Print as ASCII string if all bytes are printable. */
    bool printable = true;
    for (uint8_t i = 0; i < pkt->len; i++) {
        if (pkt->payload[i] < 0x20 || pkt->payload[i] > 0x7E) {
            printable = false;
            break;
        }
    }
    if (printable) {
        printf("  String:   \"");
        for (uint8_t i = 0; i < pkt->len; i++) putchar((char)pkt->payload[i]);
        printf("\"\n");
    }
}

int main(void) {
    parser_state_t state  = STATE_SOF;
    packet_t       pkt;
    uint8_t        payload_idx      = 0;
    uint8_t        running_checksum = 0;
    int            total_packets    = 0;
    int            bad_checksums    = 0;
    int            c;

    printf("Log Parser — reading binary telemetry from stdin\n");
    printf("================================================\n");

    while ((c = getchar()) != EOF) {
        uint8_t byte = (uint8_t)c;

        switch (state) {
            case STATE_SOF:
                if (byte == PACKET_SOF) {
                    memset(&pkt, 0, sizeof(pkt));
                    payload_idx      = 0;
                    running_checksum = 0;
                    state = STATE_LEN;
                }
                break;

            case STATE_LEN:
                if (byte <= MAX_PAYLOAD_SIZE) {
                    pkt.len = byte;
                    running_checksum += byte;
                    state = STATE_TYPE;
                } else {
                    state = STATE_SOF;
                }
                break;

            case STATE_TYPE:
                pkt.type = byte;
                running_checksum += byte;
                state = (pkt.len > 0) ? STATE_PAYLOAD : STATE_CHECKSUM;
                break;

            case STATE_PAYLOAD:
                pkt.payload[payload_idx++] = byte;
                running_checksum += byte;
                if (payload_idx >= pkt.len) state = STATE_CHECKSUM;
                break;

            case STATE_CHECKSUM:
                pkt.checksum = byte;
                state = STATE_EOF;
                break;

            case STATE_EOF:
                if (byte == PACKET_EOF) {
                    bool ok = (pkt.checksum == running_checksum);
                    if (!ok) bad_checksums++;
                    print_packet(&pkt, ok);
                    total_packets++;
                }
                state = STATE_SOF;
                break;
        }
    }

    printf("================================================\n");
    printf("Total packets parsed: %d  |  Checksum errors: %d\n",
           total_packets, bad_checksums);
    return 0;
}
