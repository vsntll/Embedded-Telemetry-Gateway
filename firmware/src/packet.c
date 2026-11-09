#include "packet.h"
#include "crc16.h"
#include "sha256.h"
#include <string.h>

#ifndef HMAC_KEY
#error "HMAC_KEY must be defined at build time (see Makefile)"
#endif

/* shortcut: key compiled in for the demo; real systems load it from secure storage. */
static const uint8_t hmac_key[] = HMAC_KEY;

static uint16_t seq_count[256]; /* per-APID, 14-bit */

uint16_t packet_serialize(const packet_t *packet, uint8_t *buffer, uint16_t max_len) {
    uint16_t n = packet->len;
    uint16_t body = CCSDS_HDR_SIZE + n + HMAC_TAG_SIZE;
    uint16_t total = PACKET_OVERHEAD + n;
    if (n > MAX_PAYLOAD_SIZE || total > max_len) {
        return 0;
    }

    uint16_t apid = packet->type;                  /* one APID per message type */
    uint16_t seq = seq_count[packet->type];
    seq_count[packet->type] = (seq + 1) & 0x3FFF;
    uint16_t data_len = n + HMAC_TAG_SIZE - 1;     /* CCSDS: packet data field octets - 1 */

    uint8_t *hdr = buffer + 2;
    hdr[0] = (uint8_t)((0u << 5) | (0u << 4) | (0u << 3) | ((apid >> 8) & 0x07)); /* ver 0, TM, no sec hdr */
    hdr[1] = (uint8_t)apid;
    hdr[2] = (uint8_t)(0xC0 | ((seq >> 8) & 0x3F));                              /* unsegmented */
    hdr[3] = (uint8_t)seq;
    hdr[4] = (uint8_t)(data_len >> 8);
    hdr[5] = (uint8_t)data_len;
    memcpy(hdr + CCSDS_HDR_SIZE, packet->payload, n);
    hmac_sha256(hmac_key, sizeof(hmac_key) - 1, hdr, CCSDS_HDR_SIZE + n,
                hdr + CCSDS_HDR_SIZE + n, HMAC_TAG_SIZE);

    buffer[0] = PACKET_SOF;
    buffer[1] = (uint8_t)body;
    uint16_t crc = crc16_ccitt(buffer + 1, 1 + body); /* covers LEN through the tag */
    buffer[2 + body] = (uint8_t)(crc >> 8);
    buffer[3 + body] = (uint8_t)crc;
    buffer[4 + body] = PACKET_EOF;
    return total;
}
