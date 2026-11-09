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
 * Frame format (v2, see docs/protocol.md):
 *   [SOF 0x7E] [LEN] [CCSDS hdr x6] [DATA] [HMAC tag x16] [CRC16 x2] [EOF 0x7F]
 *
 * CRC-16-CCITT covers LEN through the tag. The HMAC tag is not checked here
 * (that needs the key); the ground service verifies it.
 */

#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>

#define PACKET_SOF       0x7E
#define PACKET_EOF       0x7F
#define MAX_PAYLOAD_SIZE 64
#define CCSDS_HDR_SIZE   6
#define HMAC_TAG_SIZE    16
#define MAX_BODY_SIZE    (CCSDS_HDR_SIZE + MAX_PAYLOAD_SIZE + HMAC_TAG_SIZE)

#define MSG_TYPE_PING     0x01
#define MSG_TYPE_STATUS   0x02
#define MSG_TYPE_SPI_DATA 0x03
#define MSG_TYPE_ERROR    0x04
#define MSG_TYPE_COMMAND  0x05
#define MSG_TYPE_SENSOR   0x06

typedef struct {
    uint16_t apid;
    uint16_t seq;
    uint8_t len;
    uint8_t payload[MAX_PAYLOAD_SIZE];
    uint16_t crc;
} packet_t;

typedef enum {
    STATE_SOF,
    STATE_LEN,
    STATE_BODY,
    STATE_CRC_HI,
    STATE_CRC_LO,
    STATE_EOF
} parser_state_t;

static const char *type_name(uint16_t apid) {
    switch (apid) {
        case MSG_TYPE_PING:     return "PING";
        case MSG_TYPE_STATUS:   return "STATUS";
        case MSG_TYPE_SPI_DATA: return "SPI_DATA";
        case MSG_TYPE_ERROR:    return "ERROR";
        case MSG_TYPE_COMMAND:  return "COMMAND";
        case MSG_TYPE_SENSOR:   return "SENSOR";
        default:                return "UNKNOWN";
    }
}

static uint16_t crc16_ccitt(const uint8_t *data, uint16_t len) {
    uint16_t crc = 0xFFFF;
    while (len--) {
        crc ^= (uint16_t)(*data++ << 8);
        for (int i = 0; i < 8; i++)
            crc = (crc & 0x8000) ? (uint16_t)((crc << 1) ^ 0x1021) : (uint16_t)(crc << 1);
    }
    return crc;
}

static void print_packet(const packet_t *pkt, bool crc_ok) {
    const uint8_t *p = pkt->payload;
    printf("--- Packet ---\n");
    printf("  APID:     0x%03X (%s)  Seq: %u\n", pkt->apid, type_name(pkt->apid), pkt->seq);
    printf("  Length:   %u bytes\n", pkt->len);
    printf("  CRC16:    0x%04X [%s]\n", pkt->crc, crc_ok ? "OK" : "FAIL");

    if (pkt->apid == MSG_TYPE_STATUS && pkt->len >= 10) {
        uint32_t uptime = ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
                          ((uint32_t)p[2] << 8)  |  (uint32_t)p[3];
        printf("  Uptime:   %lu ms\n", (unsigned long)uptime);
        printf("  Tx: %u  Rx: %u  Err: %u\n", (p[4] << 8) | p[5], (p[6] << 8) | p[7], (p[8] << 8) | p[9]);
        return;
    }

    if (pkt->apid == MSG_TYPE_SENSOR && pkt->len >= 8) {
        printf("  Shaft: %u rpm  Exhaust: %.1f C  Valve: %u%%  SpErr: %d rpm  Flags: 0x%02X\n",
               (unsigned)((p[0] << 8) | p[1]), (int16_t)((p[2] << 8) | p[3]) / 10.0, p[4],
               (int16_t)((p[5] << 8) | p[6]), p[7]);
        return;
    }

    if (pkt->len == 0) return;

    printf("  Payload:  ");
    for (uint8_t i = 0; i < pkt->len; i++) printf("%02X ", p[i]);
    printf("\n");

    /* Print as ASCII string if all bytes are printable. */
    bool printable = true;
    for (uint8_t i = 0; i < pkt->len; i++) {
        if (p[i] < 0x20 || p[i] > 0x7E) {
            printable = false;
            break;
        }
    }
    if (printable) {
        printf("  String:   \"");
        for (uint8_t i = 0; i < pkt->len; i++) putchar((char)p[i]);
        printf("\"\n");
    }
}

int main(void) {
    parser_state_t state = STATE_SOF;
    packet_t       pkt;
    uint8_t        frame[1 + MAX_BODY_SIZE]; /* LEN + body: the CRC's input */
    uint8_t        body_len = 0;
    uint8_t        body_idx = 0;
    int            total_packets = 0;
    int            bad_crcs      = 0;
    int            c;

    printf("Log Parser — reading binary telemetry from stdin\n");
    printf("================================================\n");

    while ((c = getchar()) != EOF) {
        uint8_t byte = (uint8_t)c;

        switch (state) {
            case STATE_SOF:
                if (byte == PACKET_SOF) state = STATE_LEN;
                break;

            case STATE_LEN:
                if (byte >= CCSDS_HDR_SIZE + HMAC_TAG_SIZE && byte <= MAX_BODY_SIZE) {
                    body_len = byte;
                    body_idx = 0;
                    frame[0] = byte;
                    state = STATE_BODY;
                } else {
                    state = STATE_SOF;
                }
                break;

            case STATE_BODY:
                frame[1 + body_idx++] = byte;
                if (body_idx >= body_len) state = STATE_CRC_HI;
                break;

            case STATE_CRC_HI:
                pkt.crc = (uint16_t)(byte << 8);
                state = STATE_CRC_LO;
                break;

            case STATE_CRC_LO:
                pkt.crc |= byte;
                state = STATE_EOF;
                break;

            case STATE_EOF:
                if (byte == PACKET_EOF) {
                    const uint8_t *h = frame + 1;
                    pkt.apid = (uint16_t)(((h[0] & 0x07) << 8) | h[1]);
                    pkt.seq  = (uint16_t)(((h[2] & 0x3F) << 8) | h[3]);
                    pkt.len  = (uint8_t)(body_len - CCSDS_HDR_SIZE - HMAC_TAG_SIZE);
                    memcpy(pkt.payload, h + CCSDS_HDR_SIZE, pkt.len);
                    bool ok = crc16_ccitt(frame, (uint16_t)(1 + body_len)) == pkt.crc;
                    if (!ok) bad_crcs++;
                    print_packet(&pkt, ok);
                    total_packets++;
                }
                state = STATE_SOF;
                break;
        }
    }

    printf("================================================\n");
    printf("Total packets parsed: %d  |  CRC errors: %d\n", total_packets, bad_crcs);
    return 0;
}
