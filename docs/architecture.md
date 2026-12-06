# System Architecture

## Overview

The Virtual Embedded Gateway is a three-tier system: firmware running inside the Renode simulator, a virtual hardware platform modeled with Renode platform descriptions, and host-side C utilities that communicate with the simulation over TCP.

```
┌─────────────────────────────────────────────┐
│              Renode Simulator               │
│                                             │
│  ┌──────────┐    ┌──────────┐    ┌───────┐ │
│  │  USART1  │    │ Firmware │    │  SPI1 │ │
│  │ (shell)  │◄──►│  (ELF)   │◄──►│ Flash │ │
│  └──────────┘    └────┬─────┘    └───────┘ │
│   ▲ terminal          │                     │
│   │                   ▼                     │
│  User / GDB    ┌──────────┐                 │
│                │  USART2  │                 │
│                │(telemetry│                 │
│                └────┬─────┘                 │
└─────────────────────┼───────────────────────┘
                      │ TCP :12345
                      ▼
            ┌──────────────────┐
            │   tcp_bridge.c   │
            │  listens :12346  │
            └────────┬─────────┘
                     │ TCP :12346
                     ▼
            ┌──────────────────────────┐
            │ ground-station-service   │
            │ (or tcp_client.c /       │
            │  log_parser.c)           │
            └──────────────────────────┘
```

The consumer on port 12346 is normally
[ground-station-service](https://github.com/vsntll/ground-station-service),
which checks CRC, HMAC and sequence counts, stores telemetry in Postgres and
serves it over HTTP. `tcp_client` and `log_parser` remain for poking at the
stream by hand.

### Containers

`renode/Dockerfile` builds the firmware with `arm-none-eabi-gcc` and runs it in
the `antmicro/renode` image using `renode/headless.resc`, which exposes USART1
on TCP 12347 and USART2 on TCP 12345 with no GUI. `host/Dockerfile` builds the
bridge. CI publishes both as `ghcr.io/vsntll/gateway-renode` and
`ghcr.io/vsntll/gateway-bridge`; ground-station-service runs them with Docker
Compose locally and on k3s in AWS.

---

## Firmware

The firmware is a bare-metal C program compiled for ARM Cortex-M4 (`-mcpu=cortex-m4 -mthumb`). The Reset_Handler copies `.data` to RAM, zeroes `.bss`, then jumps to `main`.

### Initialization Sequence

```
Reset_Handler
└─ main()
   ├─ systick_init()    — 1 ms SysTick @ 72 MHz
   ├─ uart_init()       — USART1 ring-buffered TX/RX
   ├─ uart2_init()      — USART2 telemetry TX
   ├─ spi_init()        — SPI1 master, software NSS
   ├─ telemetry_init()  — zero frame counters
   └─ shell_init()      — print banner, start prompt
```

### Main Loop

```c
while (1) {
    uart_poll();      // drain USART1 TX ring buffer
    shell_poll();     // process incoming characters → execute commands
    if (uptime_ms - last_telemetry_time >= 5000)
        telemetry_send_status();   // periodic STATUS frame over USART2
}
```

---

## Module Descriptions

### ring_buffer (`ring_buffer.c`)

Fixed-size 256-byte circular buffer using head/tail indices.  One slot is always left vacant to distinguish full from empty.  Used for USART1 RX and TX queues.

### uart (`uart.c`)

USART1 driver for the interactive shell.  `uart_poll()` must be called from the main loop to push TX bytes and pull RX bytes via the ring buffers.  `uart_printf()` provides formatted console output.

USART2 (`uart2_putc` / `uart2_write`) writes directly in a blocking busy-wait loop and is used only for outgoing telemetry frames.

### packet (`packet.c`)

Defines the frame format and implements a finite-state parser.  `packet_parser_feed()` processes one byte at a time and returns `true` when a complete, checksum-validated frame has been received.  `packet_serialize()` encodes a `packet_t` into a flat byte buffer ready for transmission.

### spi (`spi.c`)

Polled SPI1 master driver.  `spi_transfer()` waits for TXE, writes a byte to DR, waits for RXNE, and returns the response byte.  `spi_read_flash_id()` issues the JEDEC RDID command (0x9F) and reads three reply bytes.

### shell (`shell.c`)

Accumulates USART1 input into a 80-character line buffer.  On newline, tokenises the line with `strtok` and dispatches to one of five command handlers.  Backspace is handled by adjusting the line index and emitting erase characters.

### telemetry (`telemetry.c`)

Maintains TX/RX/error frame counters.  `telemetry_send_status()` serialises current uptime and counters into a STATUS packet and sends it over USART2.  `telemetry_send_custom_frame()` lets the shell inject arbitrary packet types.

---

## Host TCP Bridge (`tcp_bridge.c`)

The bridge builds on Linux (POSIX sockets) and Windows (Winsock) and is
configured through environment variables:

| Variable | Default | Meaning |
|---|---|---|
| `RENODE_HOST` | `127.0.0.1` | Where Renode's USART2 server is |
| `RENODE_PORT` | `12345` | Its port |
| `BRIDGE_PORT` | `12346` | Port the bridge listens on for the ground client |
| `INJECT_PORT` | unset | Demo only: bytes sent here are forwarded to the client as if from the device |

1. Opens a listening socket on `BRIDGE_PORT`.
2. Connects to Renode, retrying every 2 seconds until it is up.
3. Enters a `select()` loop forwarding bytes in both directions.
4. Exits when Renode disconnects; the container restart policy reconnects it.

This allows `tcp_client` to send shell commands to the firmware and receive telemetry frames without knowing about Renode internals.

## TCP Client (`tcp_client.c`)

Connects to the bridge on port 12346.

- **Single-shot mode** (`tcp_client 127.0.0.1 12346 "status"`): sends one command, prints the response, exits.
- **Interactive mode** (no message argument): reads commands from stdin, sends each to the bridge, and prints responses within a 2-second timeout window.

## Log Parser (`log_parser.c`)

Reads a binary stream from stdin, parses each frame using the same state machine as the firmware, and prints a human-readable summary per packet. STATUS frames are decoded into uptime and counter fields. Other frames show hex and ASCII representations of their payload.

---

## Simulated Hardware (`platform.repl`)

| Peripheral | Address    | Role |
|------------|-----------|------|
| CPU (Cortex-M4F) | — | Instruction execution |
| NVIC + SysTick | 0xE000E000 | Interrupt controller, 1 ms tick |
| Flash | 0x08000000 | 2 MB code/rodata storage |
| SRAM | 0x20000000 | 256 KB data/stack |
| USART1 | 0x40011000 | Shell / diagnostics |
| USART2 | 0x40004400 | Telemetry (TCP server port 12345) |
| SPI1 | 0x40013000 | SPI master |
| SPI Flash (Micron MT25Q) | via SPI1 CS0 | Simulated NOR flash |
