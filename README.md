# Virtual Embedded Gateway

A simulated embedded system: bare-metal ARM Cortex-M4 firmware running inside
[Renode](https://renode.io/), plus host-side C tools that talk to it over TCP.
See `docs/architecture.md` for the full system design and `docs/protocol.md`
for the wire protocol and shell command reference.

```
Renode (firmware.elf)  --USART1-->  interactive shell (UART analyzer / GDB)
                        --USART2-->  TCP :12345 --> tcp_bridge --> TCP :12346 --> tcp_client / log_parser
```

## Prerequisites

| Tool | Required version | Notes |
|------|-----------------|-------|
| Renode | 1.14+ | `renode` and `renode-test` on PATH |
| arm-none-eabi-gcc | 10+ | Expected at `C:/msys64/ucrt64/bin/` |
| MinGW gcc | Any | For building host tools (`gcc` on PATH) |
| VS Code | Any | Optional, with C/C++ extension (ms-vscode.cpptools) for GDB debugging |

## 1. Build the firmware

```bash
cd firmware
make
```

Produces `firmware/firmware.elf`. To rebuild from scratch: `make clean && make`.

## 2. Build the host tools

```bash
cd host
gcc -o tcp_bridge.exe tcp_bridge.c  -lws2_32 -Wall
gcc -o tcp_client.exe tcp_client.c  -lws2_32 -Wall
gcc -o log_parser.exe log_parser.c  -Wall
```

## 3. Run the firmware in Renode

```bash
renode renode/platform.resc
```

This creates the machine, loads `firmware/firmware.elf`, opens a USART1 UART
analyzer window (the interactive shell), exposes USART2 telemetry on TCP port
12345, and starts a GDB server on port 3333.

Expected USART1 startup output:

```
System Initialized!

--- Virtual Embedded Gateway Shell ---
>
```

Type shell commands directly into the USART1 analyzer window:

```
help
status
read_spi
dump_stats
send_frame 2 test
```

See `docs/protocol.md` for what each command does and its expected output.

## 4. Run the host TCP tools (optional)

With Renode already running:

```bash
# Terminal 1 — bridge (connects to Renode :12345, listens on :12346)
cd host
./tcp_bridge.exe

# Terminal 2 — interactive client
./tcp_client.exe

# Terminal 2 — single-shot command
./tcp_client.exe 127.0.0.1 12346 "status"

# Terminal 2 — parse telemetry frames from the bridge
./tcp_client.exe 127.0.0.1 12346 | ./log_parser.exe
```

The bridge retries its connection to Renode every 2 seconds, so start it
before or after Renode — just wait for it to connect.

## 5. GDB debugging (optional)

1. Start Renode as in step 3 (it starts a GDB stub on port 3333).
2. In VS Code, press **F5** and select **Debug Firmware (Renode GDB)**.

Breakpoints, stepping, variable inspection, and memory/register views work
through the Cortex-M4 GDB stub. Useful one-liners:

```
(gdb) break main
(gdb) continue
(gdb) break shell_poll
(gdb) next
(gdb) print uptime_ms
(gdb) print tx_frames
```

## 6. Run automated tests

```bash
renode-test renode/test.robot
```

Boots the firmware for each test case, sends commands to USART1, and asserts
expected output lines.

## Troubleshooting

See `docs/debug-notes.md` for common issues (silent firmware, garbled UART,
`read_spi` returning zeroes, bridge/GDB connection failures, flaky tests) and
a Renode quick-reference (`pause`, `start`, `emulation RunFor`, `machine Reset`).
