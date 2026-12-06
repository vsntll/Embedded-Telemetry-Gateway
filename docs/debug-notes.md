# Debug Notes

## Prerequisites

| Tool | Required version | Notes |
|------|-----------------|-------|
| Renode | 1.14+ | `renode` and `renode-test` on PATH |
| arm-none-eabi-gcc | 10+ | Expected at `C:/msys64/ucrt64/bin/` |
| VS Code | Any | With C/C++ extension (ms-vscode.cpptools) |
| MinGW gcc | Any | For building host tools (`gcc` on PATH) |

---

## Building

See the README's "Starting it up, step by step" section for the exact,
verified build commands, including two Windows/Git Bash gotchas that will
otherwise cause confusing failures:

- Use ucrt64's `mingw32-make.exe`, not MSYS2's own `/usr/bin/make` — the
  latter mismanages the `TMP`/`TEMP` env vars it passes to child processes,
  which makes `arm-none-eabi-gcc` fail with `Cannot create temporary file in
  C:\WINDOWS\: Permission denied`.
- Set `TMP`/`TEMP` explicitly in the same shell invocation as the build
  command.

### Firmware

```bash
cd firmware
mingw32-make.exe
```

Produces `firmware/firmware.elf`.  To rebuild from scratch:

```bash
mingw32-make.exe clean
mingw32-make.exe
```

### Host tools

```bash
cd host
gcc -o tcp_bridge.exe tcp_bridge.c  -lws2_32 -Wall
gcc -o tcp_client.exe tcp_client.c  -lws2_32 -Wall
gcc -o log_parser.exe log_parser.c  -Wall
```

On Linux (as CI does), `tcp_bridge` and `log_parser` build with plain
`gcc -Wall -Wextra -o tcp_bridge tcp_bridge.c`; `tcp_client` is Windows-only.

---

## Running in Renode

```bash
renode renode/platform.resc
```

Or from VS Code: **Terminal → Run Task → Launch Renode**.

### Expected USART1 startup output

```
System Initialized!

--- Virtual Embedded Gateway Shell ---
>
```

### Sending commands in the UART analyzer

Type directly into the USART1 analyzer window that Renode opens:

```
help
status
read_spi
dump_stats
send_frame 2 test
```

---

## GDB Debugging (VS Code)

1. Run `renode renode/platform.resc` (it starts a GDB stub on port 3333).
2. In VS Code press **F5** (or **Run → Start Debugging**).
3. Select **Debug Firmware (Renode GDB)**.

Breakpoints, stepping, variable inspection, and memory/register views all work through the Cortex-M4 GDB stub.

### Useful GDB one-liners

```
(gdb) break main
(gdb) continue
(gdb) break shell_poll
(gdb) next
(gdb) print uptime_ms
(gdb) print tx_frames
(gdb) x/10xb &rx_queue
```

---

## Running Host TCP Tools

Start Renode first, then:

```bash
# Terminal 1 — bridge (connects to Renode :12345, listens on :12346)
./tcp_bridge.exe

# Terminal 2 — interactive client
./tcp_client.exe

# Terminal 2 — single-shot command
./tcp_client.exe 127.0.0.1 12346 "status"

# Terminal 2 — parse telemetry frames from the bridge
./tcp_client.exe 127.0.0.1 12346 | ./log_parser.exe
```

---

## Running Automated Tests

```bash
pip install -r renode/requirements.txt
renode-test renode/test.robot
```

The test suite boots the firmware for each test case, sends commands to USART1, and asserts expected output lines.

---

## Common Issues

**Firmware prints nothing** — Check that `systick_init()` sets `SYSTICK_LOAD` and enables the counter before the UART is used.  Renode's SysTick runs at `systickFrequency` (72 MHz) set in `platform.repl`.

**UART outputs garbage on real hardware** — The BRR value `0x683` targets 72 MHz / 115200 baud.  It is ignored by Renode's UART model but must match the clock on physical silicon.

**`read_spi` returns 0x00 for all bytes** — This is expected if `platform.repl` does not include a `SPI.Micron_MT25Q` model or if the model returns default zeroes.  Add or configure the flash model in `platform.repl` to get realistic responses.

**Bridge can't connect to Renode** — Confirm Renode has started and `emulation CreateServerSocketTerminal 12345` has run.  The bridge retries every 2 seconds, so just wait until Renode is up.  On a busy host (e.g. k3s while Rancher is starting) the first connection can take a minute or more.

**Bridge pod in Kubernetes can't resolve Renode** — Kubernetes injects `RENODE_PORT=tcp://…` service-link variables that override the bridge's `RENODE_PORT`.  The manifest sets `enableServiceLinks: false` on the bridge Deployment for this reason.

**GDB says "Connection refused"** — Verify that `machine StartGdbServer 3333` ran in `platform.resc` and that the simulation has started (`start`).  Port 3333 must not be in use by another process.

**Tests fail with "No line matched"** — First check whether the failing wait is on the bare `>` shell prompt: the shell prints it as `"\r\n> "` with no trailing newline, so it must be matched with `Wait For Prompt On Uart`, not `Wait For Line On Uart` (which only resolves on complete, newline-terminated lines and will otherwise burn the full timeout on every run). If it's a different line that's not matching, increase `${TIMEOUT}` in `test.robot` in case the simulated clock is slow, or check that `platform.resc`/the test's `${PLATFORM_REPL}`/`${FIRMWARE_ELF}` variables point at the right files.

---

## Renode Quick Reference

```python
# Pause / resume
pause
start

# Advance time without real-time constraint
emulation RunFor "00:00:05"

# Inspect UART output without the analyzer
sysbus.usart1 GetLog

# Reset machine
machine Reset
```
