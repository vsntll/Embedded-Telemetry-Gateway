# Protocol Documentation

## Packet Frame Format (v2)

SOF, LEN and EOF form the UART link layer. Inside them is a CCSDS space packet
with an authentication tag, protected by a CRC.

| Field | Bytes | Notes |
|-------|-------|-------|
| SOF | 1 | `0x7E` |
| LEN | 1 | Bytes from the CCSDS header through the HMAC tag: `6 + n + 16` (22–86) |
| CCSDS primary header | 6 | See below |
| Data | n | Message payload, 0–64 bytes (same layouts as v1) |
| HMAC-SHA256 tag | 16 | Truncated to 16 bytes; computed over header + data |
| CRC-16-CCITT | 2 | Big-endian; poly `0x1021`, init `0xFFFF`; covers LEN through the tag |
| EOF | 1 | `0x7F` |

Minimum frame (no data): **27 bytes**  
Maximum frame (64-byte data): **91 bytes**

The receiver checks the CRC first (cheap, catches line noise), then the HMAC tag
(catches tampering and forgery), then the sequence count (catches replays).

### CCSDS primary header (6 bytes, big-endian bit fields)

| Bits | Field | Value |
|------|-------|-------|
| 3 | Version | `000` |
| 1 | Type | `0` (telemetry) |
| 1 | Secondary header flag | `0` |
| 11 | APID | Message type code (one APID per type, table below) |
| 2 | Sequence flags | `11` (unsegmented) |
| 14 | Sequence count | Per-APID, increments on every packet, wraps at 16384 |
| 16 | Data length | Packet data field length − 1, where the data field is data + tag (`n + 16 − 1`) |

### HMAC key

The firmware takes the key from a build flag (`make HMAC_KEY=...`, default
`dev-only-hmac-key-change-me`). The ground service reads the same key from
`GATEWAY_HMAC_KEY`. Compiling the key in is a demo shortcut: real systems
load keys from secure storage.

### Replay protection

The receiver keeps the last sequence count seen per APID and drops a packet
unless its count is newer, comparing modulo 2^14: newer means
`0 < (seq − last) mod 16384 < 8192`.

---

## CRC-16-CCITT

```c
uint16_t crc = 0xFFFF;
for each byte b:            /* LEN, header, data, tag */
    crc ^= b << 8;
    repeat 8 times:
        crc = (crc & 0x8000) ? (crc << 1) ^ 0x1021 : crc << 1;
```

Check value: CRC of ASCII `123456789` is `0x29B1`. The firmware uses a
256-entry table (`firmware/src/crc16.c`).

---

## Message Types

| Code / APID | Name | Direction | Description |
|------|------|-----------|-------------|
| 0x01 | PING | Both | Heartbeat or round-trip test |
| 0x02 | STATUS | Firmware → Host | Uptime and frame counter snapshot |
| 0x03 | SPI_DATA | Firmware → Host | Raw bytes read from SPI flash |
| 0x04 | ERROR | Firmware → Host | Error condition notification |
| 0x05 | COMMAND | Host → Firmware | Generic command payload |
| 0x06 | SENSOR | Firmware → Host | Gas-turbine governor readings, every 1 s |

---

## STATUS Frame Payload (10 bytes)

Sent automatically every 5 seconds and on demand via `telemetry_send_status()`.

| Bytes | Field | Encoding |
|-------|-------|----------|
| 0–3 | Uptime | uint32_t, big-endian, milliseconds since boot |
| 4–5 | TX frame count | uint16_t, big-endian |
| 6–7 | RX frame count | uint16_t, big-endian |
| 8–9 | Error frame count | uint16_t, big-endian |

Example decode (C):
```c
uint32_t uptime = ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16)
                | ((uint32_t)p[2] << 8)  |  (uint32_t)p[3];
uint16_t tx  = ((uint16_t)p[4] << 8) | p[5];
uint16_t rx  = ((uint16_t)p[6] << 8) | p[7];
uint16_t err = ((uint16_t)p[8] << 8) | p[9];
```

---

## SENSOR Frame Payload (8 bytes)

Sent every 1 second. Values come from a gas-turbine governor model (`firmware/src/sensor.c`) ported from
[Gas-Turbine-Speed-Governor](https://github.com/vsntll/Gas-Turbine-Speed-Governor), updated every 100 ms.

| Bytes | Field | Encoding |
|-------|-------|----------|
| 0–1 | Shaft speed | uint16_t, big-endian, rpm (rated 3600) |
| 2–3 | Exhaust temp | int16_t, big-endian, 0.1 °C units |
| 4 | Fuel valve | uint8_t, % open |
| 5–6 | Setpoint error | int16_t, big-endian, rpm (setpoint − speed) |
| 7 | Flags | bit 0 = overspeed fault injected, bit 1 = overtemp fault injected, bit 2 = valve saturated |

---

## SPI Register Map (SPI1 at 0x40013000)

The firmware accesses SPI1 by polling the status register directly.

| Offset | Register | Relevant Bits |
|--------|----------|---------------|
| 0x00 | CR1 | Bit 6 = SPE (enable), Bit 2 = MSTR (master), Bit 9 = SSM, Bit 8 = SSI |
| 0x08 | SR | Bit 1 = TXE (TX buffer empty), Bit 0 = RXNE (RX buffer not empty), Bit 7 = BSY |
| 0x0C | DR | Write to transmit; read to receive |

### SPI Transfer Sequence (polled)

```
while (!(SR & TXE));   // wait for TX buffer empty
DR = byte_to_send;
while (!(SR & RXNE));  // wait for received byte
return DR;
```

---

## JEDEC RDID Command (SPI Flash)

The firmware issues the Read Identification command to the SPI flash:

```
Host sends: 0x9F  0x00  0x00  0x00
Flash returns: —  MFR   MEM   CAP
```

| Byte | Field | Notes |
|------|-------|-------|
| 0 | Command (0x9F) | JEDEC standard RDID opcode |
| 1 | Manufacturer ID | 0x20 = Micron, as returned by Renode's `SPI.Micron_MT25Q` model |
| 2 | Memory type | 0xBB, as returned by the same model |
| 3 | Capacity | 0x18, as returned by the same model |

---

## UART Shell Command Reference

Commands are ASCII text, newline-terminated, sent to USART1.  The shell echoes each character and prints a `>` prompt after each response.

### `help`

Prints the list of available commands with short descriptions.

### `status`

Prints uptime and frame statistics.  Example output:

```
Gateway Status:
  Uptime:       12345 ms
  Tx Frames:    3
  Rx Frames:    0
  Err Frames:   0
```

### `read_spi`

Issues JEDEC RDID to SPI1 and displays the three-byte response.

```
SPI Flash Identification:
  Manufacturer ID: 0x20
  Memory Type:     0xBB
  Capacity ID:     0x18
```

### `dump_stats`

Prints TX/RX/error counters (no uptime).

```
System Statistics:
  Tx Frames: 3
  Rx Frames: 0
  Errors:    0
```

### `send_frame <type> <data>`

Builds a custom framed packet and transmits it over USART2.

- `<type>` — decimal integer (0–255) used as the TYPE byte
- `<data>` — ASCII string used as the payload bytes

Example:

```
send_frame 5 hello
```

Sends a v2 frame with APID 5 and data `68 65 6C 6C 6F`, wrapped in the CCSDS header, HMAC tag and CRC.

### `sensor`

Prints the current governor readings (shaft rpm, exhaust temp in 0.1 °C, valve %, setpoint error, flags).

### `inject <overspeed|overtemp|off>`

Forces a fault for demos: `overspeed` sticks the fuel valve fully open so the shaft runs away;
`overtemp` adds a 200 °C hot-section offset to exhaust temp; `off` clears the fault.
