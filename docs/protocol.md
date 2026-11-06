# Protocol Documentation

## Packet Frame Format

All telemetry and command data is transported in framed packets.

```
Byte 0:        SOF       = 0x7E  (start-of-frame marker)
Byte 1:        LEN       = number of payload bytes (0–64)
Byte 2:        TYPE      = message type identifier
Bytes 3…N:     PAYLOAD   = LEN bytes of type-specific data
Byte N+1:      CHECKSUM  = 8-bit sum of (LEN + TYPE + all PAYLOAD bytes)
Byte N+2:      EOF       = 0x7F  (end-of-frame marker)
```

Minimum frame (zero-payload): **5 bytes**  
Maximum frame (64-byte payload): **69 bytes**

---

## Checksum

The checksum is an unsigned 8-bit sum with natural 8-bit wraparound:

```c
uint8_t sum = packet->type + packet->len;
for (uint8_t i = 0; i < packet->len; i++)
    sum += packet->payload[i];
```

A receiver recalculates this value and discards frames where it does not match the transmitted checksum byte.

---

## Message Types

| Code | Name | Direction | Description |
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

Sends: `[0x7E] [05] [05] [68 65 6C 6C 6F] [CKSUM] [0x7F]`

### `sensor`

Prints the current governor readings (shaft rpm, exhaust temp in 0.1 °C, valve %, setpoint error, flags).

### `inject <overspeed|overtemp|off>`

Forces a fault for demos: `overspeed` sticks the fuel valve fully open so the shaft runs away;
`overtemp` adds a 200 °C hot-section offset to exhaust temp; `off` clears the fault.
