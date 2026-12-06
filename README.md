# Embedded Telemetry Gateway - (Renode/ARM Cortex-M4)

[![CI](https://github.com/vsntll/Embedded-Telemetry-Gateway/actions/workflows/ci.yml/badge.svg)](https://github.com/vsntll/Embedded-Telemetry-Gateway/actions/workflows/ci.yml)

## What this is

A simulated embedded gateway device: bare-metal C firmware for an ARM
Cortex-M4, running entirely inside the [Renode](https://renode.io/)
simulator — no physical microcontroller or dev board involved. The firmware
boots, brings up a UART shell, talks to a simulated SPI NOR flash chip, and
periodically reports telemetry over a second UART. Host-side C tools
(`host/`) connect to that telemetry stream over TCP the same way you'd talk
to a real device over a serial-to-Ethernet bridge.

## Why it exists

This project exists to actually *build* the protocols instead of just
reading about them: a hand-rolled UART line shell, the JEDEC RDID SPI
identification handshake, and a custom checksummed packet-framing protocol
(`docs/protocol.md`) for telemetry over UART. Renode makes it possible to run
and test all of that — real firmware, a real (simulated) memory-mapped
peripheral map, real timing — without owning the hardware. `docs/protocol.md`
documents the wire format in full detail; `docs/architecture.md` documents
how the pieces fit together.

```
Renode (firmware.elf)  --USART1-->  interactive shell (UART analyzer window)
                        --USART2-->  TCP :12345 --> tcp_bridge --> TCP :12346 --> ground-station-service
                                                                                      (or tcp_client / log_parser)
```

The ground side lives in
[ground-station-service](https://github.com/vsntll/ground-station-service): a
Spring Boot service that verifies each frame (CRC, HMAC, sequence count),
stores the telemetry in Postgres, raises limit alerts and serves it over HTTP.

- **USART1** is the human-facing shell — type commands, get text back. Only
  reachable through the Renode UART analyzer window (see below); there's no
  TCP path onto it.
- **USART2** is machine-facing telemetry — framed binary packets, sent
  automatically every 5 seconds and on demand. This is the one the host TCP
  tools talk to.

## Quick start (Docker)

The whole system, device and ground side, starts with one command from the
ground-station-service repo, which builds the Renode and bridge images straight
from this repo:

```bash
git clone https://github.com/vsntll/ground-station-service && cd ground-station-service
docker compose up
nc localhost 12346 | xxd                         # raw frames: 7e 0a 02 ... 7f every 5 s
curl localhost:8080/api/telemetry/latest         # decoded telemetry
nc localhost 12347                               # firmware shell, e.g. "inject overspeed"
```

The containers use `renode/headless.resc`, which exposes the USART1 shell on
TCP 12347 instead of a GUI window. CI publishes prebuilt images as
`ghcr.io/vsntll/gateway-renode` and `ghcr.io/vsntll/gateway-bridge`; the
Kubernetes and AWS deployment in ground-station-service pulls those.

The rest of this README covers building and running natively. The Windows
steps below have been run end-to-end; on Linux, use the commands CI runs
(see "Continuous integration").

## Prerequisites

| Tool | Required version | Notes |
|------|-----------------|-------|
| Renode | 1.14+ | `renode` and `renode-test` on PATH (tested with 1.16.1) |
| arm-none-eabi-gcc | 10+ | Expected at `C:/msys64/ucrt64/bin/` |
| MinGW gcc/make | Any | ucrt64 build (`C:/msys64/ucrt64/bin`) for building host tools |
| Python 3 + pip | 3.9+ | For `renode-test`'s dependencies, see `renode/requirements.txt` |
| VS Code | Any | Optional, with C/C++ extension (ms-vscode.cpptools) for GDB debugging |

### Windows / Git Bash gotchas

- **Use `mingw32-make.exe`, not plain `make`.** MSYS2's own `/usr/bin/make`
  mismanages the `TMP`/`TEMP` environment variables it passes to child
  processes, which makes `arm-none-eabi-gcc` fail with `Cannot create
  temporary file in C:\WINDOWS\: Permission denied`. Use ucrt64's
  `mingw32-make.exe` instead (`C:/msys64/ucrt64/bin/mingw32-make.exe`).
- **Set `TMP`/`TEMP` explicitly** before building, in the same shell
  invocation as the build command (environment variables set in an earlier,
  separate command do not carry over to the next one in some shells/tools):
  ```bash
  export TMP="C:\\Users\\<you>\\AppData\\Local\\Temp"
  export TEMP="$TMP"
  ```

## Starting it up, step by step

### 1. Build the firmware

```bash
export PATH="/c/msys64/ucrt64/bin:$PATH"
export TMP="C:\\Users\\<you>\\AppData\\Local\\Temp"
export TEMP="$TMP"
cd firmware
mingw32-make.exe clean
mingw32-make.exe
```

Produces `firmware/firmware.elf` — this is the binary Renode loads into
simulated flash. The linker prints several `_close`/`_fstat`/`_isatty`/
`_kill`/`_lseek`/`_read`/`_write` "not implemented" warnings from
`--specs=nosys.specs` — expected and harmless, there's no OS underneath to
back those syscalls in a bare-metal build.

### 2. Build the host tools

```bash
export PATH="/c/msys64/ucrt64/bin:$PATH"
cd host
gcc.exe -o tcp_bridge.exe tcp_bridge.c  -lws2_32 -Wall
gcc.exe -o tcp_client.exe tcp_client.c  -lws2_32 -Wall
gcc.exe -o log_parser.exe log_parser.c  -Wall
```

Three executables: `tcp_bridge.exe` (relays Renode's telemetry TCP server to
a second port for clients), `tcp_client.exe` (a generic TCP send/receive
tool), and `log_parser.exe` (decodes the framed packet protocol from a byte
stream — see `docs/protocol.md`).

### 3. Launch the simulator

```bash
renode renode/platform.resc
```

This single script (see `renode/platform.resc`) does everything needed to
bring the machine up:

1. Creates the machine and loads `renode/platform.repl` (the hardware
   description — CPU, RAM/flash, UART1/UART2, SPI1 + simulated flash chip).
2. Loads `firmware/firmware.elf` into simulated flash.
3. Opens a **UART analyzer window** for USART1 — this is the actual GUI
   window you interact with. It behaves like a serial terminal.
4. Exposes USART2 as a TCP server on port `12345` for the telemetry path.
5. Starts a GDB server on port `3333`.
6. Starts the simulation running.

A new window should appear titled after the USART1 analyzer, showing:

```
System Initialized!

--- Virtual Embedded Gateway Shell ---
>
```

That window is where you type. There is no other way to reach the shell —
it isn't exposed over TCP, only USART2 (telemetry) is.

## Interacting with the shell

Click into the UART analyzer window and type a command, then press Enter.
The shell echoes what you type and prints a response, then a fresh `>`
prompt (with no newline after it — that's intentional, so your next command
types on the same line).

| Command | What it does | Example output |
|---|---|---|
| `help` | Lists all commands | `Available commands:` followed by one line per command |
| `status` | Uptime + frame counters | `Gateway Status: Uptime: 12345 ms, Tx Frames: 3, Rx Frames: 0, Err Frames: 0` |
| `read_spi` | Issues the JEDEC RDID command (`0x9F`) to the simulated SPI flash and prints the reply | `Manufacturer ID: 0x20, Memory Type: 0xBB, Capacity ID: 0x18` |
| `dump_stats` | TX/RX/error counters only, no uptime | `System Statistics: Tx Frames: 3, Rx Frames: 0, Errors: 0` |
| `send_frame <type> <data>` | Builds a v2 frame (CCSDS header, payload, HMAC tag, CRC-16) with the given type byte and ASCII payload, and transmits it over USART2 | `send_frame 5 hello` → `Frame sent successfully.` |
| `sensor` | Current gas-turbine governor readings (shaft rpm, exhaust temp, fuel valve, setpoint error, fault flags) | `Shaft: 3600 rpm` … |
| `inject <overspeed\|overtemp\|off>` | Forces a sensor fault so the ground side raises an alert; `off` clears it | `Fault injected: overspeed (flags=0x01)` |
| anything else | Rejected | `Unknown command: '<word>'. Type 'help' for options.` |

Full byte-level detail on `send_frame`'s packet format, the checksum
algorithm, and the SPI register sequence behind `read_spi` is in
`docs/protocol.md`.

## Watching the telemetry (optional, needs the host tools)

The firmware sends a STATUS frame over USART2 automatically every 5 seconds,
regardless of what you're doing in the shell — this is what the bridge/client
tools below let you observe from outside Renode:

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
before or after Renode — just wait for it to connect. Remember: this path
only carries USART2 telemetry, not the USART1 shell, so you can't send shell
commands through it.

## GDB debugging (optional)

1. Renode is already running a GDB stub on port 3333 (started automatically
   by `platform.resc`).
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

## Frame security (v2)

Frames carry a CCSDS primary header, a truncated HMAC-SHA256 tag and a
CRC-16-CCITT (layout in `docs/protocol.md`). The CRC catches line noise; the
HMAC catches tampering and forgery; per-APID sequence counts let the ground
side reject replays.

- **Key:** compiled in from a build flag: `make HMAC_KEY=...` (default
  `dev-only-hmac-key-change-me`). The ground service must use the same value
  in `GATEWAY_HMAC_KEY`. **Known limitation:** a compiled-in key is a demo
  shortcut. Real flight systems load keys from secure storage and rotate them.
- **SHA-256:** `firmware/src/sha256.c` is based on Brad Conte's public-domain
  [crypto-algorithms](https://github.com/B-Con/crypto-algorithms).
- **Forged-frame demo:** if the bridge is started with `INJECT_PORT` set, any
  bytes sent to that port are forwarded to the ground client as if they came
  from the device, which stands in for an attacker transmitting on the downlink.
  `python scripts/forge_frame.py [host] [port]` (default `localhost 12348`) sends
  a well-formed frame signed with the wrong key; the ground service drops it and
  counts it under `gateway.frames.rejected{reason=hmac}`. Leave `INJECT_PORT`
  unset outside demos.

## Running the automated tests

```bash
pip install -r renode/requirements.txt
renode-test renode/test.robot
```

This boots the firmware fresh for each of 9 test cases, types commands into
USART1 the same way you would by hand, and asserts the expected response —
i.e. it's an automated version of the "Interacting with the shell" table
above, plus a check that `inject overspeed` sets the fault flag.

## Continuous integration

`.github/workflows/ci.yml` runs on pushes to `master` and on pull requests
(docs-only changes are skipped; it can also be started by hand from the
Actions tab):

1. **build** — in a `debian:bookworm-slim` container, builds the firmware with
   `make -C firmware CC=arm-none-eabi-gcc OBJCOPY=arm-none-eabi-objcopy` and the
   host tools with `gcc -Wall -Wextra -Werror`, and uploads `firmware.elf` as an
   artifact.
2. **renode-test** — runs `renode-test renode/test.robot` in the
   `antmicro/renode` image against that ELF.
3. **images** (master only) — builds and pushes the Renode and bridge images to
   ghcr.io.

Built binaries are not committed; get `firmware.elf` from the CI artifact or
build it yourself.

## What `scripts/smoke-test.sh` does

This script (Windows / Git Bash only; CI is the Linux equivalent) is the fully automated, from-scratch version of everything
above except the interactive shell/GDB parts (those need a human or VS
Code). Running `./scripts/smoke-test.sh` does, in order:

1. **Sets `TMP`/`TEMP`/`PATH`** the same way step 1 above does, so the
   compiler doesn't hit the Windows temp-file permission error.
2. **`cd firmware && mingw32-make.exe clean && mingw32-make.exe`** — full
   clean rebuild of the firmware from source, proving the toolchain and
   source are both in a working state (not relying on a stale
   `firmware.elf` left over from a previous build).
3. **`cd host` and compiles all three host tools** with the exact `gcc`
   invocations from step 2 above.
4. **Deletes any leftover `renode-test` output** (`logs/`, `snapshots/`,
   `robot_output.xml`, `log.html`, `report.html`) so the next run's results
   aren't confused with an old run's.
5. **Runs `renode-test renode/test.robot`**, which boots the just-built
   firmware and drives the shell through all 8 test cases.
6. Exits non-zero (via `set -e`) the moment any step fails, so "the script
   passed" means the firmware compiled clean, the host tools compiled clean,
   and the shell behaves exactly as `docs/protocol.md` says it should.

## Troubleshooting

See `docs/debug-notes.md` for common issues (silent firmware, garbled UART,
`read_spi` returning zeroes, bridge/GDB connection failures) and a Renode
quick-reference (`pause`, `start`, `emulation RunFor`, `machine Reset`).

Two additional issues were found and fixed in this repo while verifying the
instructions above — worth knowing about if you ever touch
`renode/platform.repl` or `renode/test.robot` again:

- **`platform.repl` peripheral registration.** Depending on Renode version,
  `UART.STM32_UART` may require a ranged bus registration
  (`@ sysbus <0x40011000, +0x100>`) rather than a bare address, and
  `SPI.Micron_MT25Q` registers directly on its SPI controller with no chip
  -select index (`@ spi1`, not `@ spi1 0`). Symptom if wrong: `Error E21:
  Could not find any suitable constructor for this registration point.`
- **`test.robot` prompt matching.** The shell prints its `> ` prompt with no
  trailing newline (by design, so the cursor stays on the same line for
  typed input). Renode's `Wait For Line On Uart` only matches complete,
  newline-terminated lines, so waiting on `>` with that keyword hangs until
  timeout, every time. Use `Wait For Prompt On Uart` instead for the bare
  prompt (already done in `test.robot`).
