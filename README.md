# Virtual Embedded Gateway

A simulated embedded system: bare-metal ARM Cortex-M4 firmware running inside
[Renode](https://renode.io/), plus host-side C tools that talk to it over TCP.
See `docs/architecture.md` for the full system design and `docs/protocol.md`
for the wire protocol and shell command reference.

```
Renode (firmware.elf)  --USART1-->  interactive shell (UART analyzer / GDB)
                        --USART2-->  TCP :12345 --> tcp_bridge --> TCP :12346 --> tcp_client / log_parser
```

These instructions have been verified end-to-end on Windows with Git Bash /
MSYS2 (see `scripts/smoke-test.sh`, which automates and re-checks all of the
steps below).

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

## 1. Build the firmware

```bash
export PATH="/c/msys64/ucrt64/bin:$PATH"
export TMP="C:\\Users\\<you>\\AppData\\Local\\Temp"
export TEMP="$TMP"
cd firmware
mingw32-make.exe clean
mingw32-make.exe
```

Produces `firmware/firmware.elf`. The linker prints several `_close`/`_fstat`/
`_isatty`/`_kill`/`_lseek`/`_read`/`_write` "not implemented" warnings from
`--specs=nosys.specs` — these are expected and harmless (there's no OS to
back those syscalls in a bare-metal build).

## 2. Build the host tools

```bash
export PATH="/c/msys64/ucrt64/bin:$PATH"
cd host
gcc.exe -o tcp_bridge.exe tcp_bridge.c  -lws2_32 -Wall
gcc.exe -o tcp_client.exe tcp_client.c  -lws2_32 -Wall
gcc.exe -o log_parser.exe log_parser.c  -Wall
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
before or after Renode — just wait for it to connect. Note that USART2 is
telemetry-only (STATUS frames sent automatically every 5s, plus anything sent
via `send_frame`); the interactive shell only exists on USART1, so shell
commands can't be sent through the bridge.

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
pip install -r renode/requirements.txt
renode-test renode/test.robot
```

Boots the firmware for each test case, sends commands to USART1, and asserts
expected output lines. All 8 cases pass in under 10 seconds on a normal
machine.

## Quick smoke test

`scripts/smoke-test.sh` runs steps 1, 2, and 6 back to back from a clean
build, as a single command to sanity-check the whole toolchain:

```bash
./scripts/smoke-test.sh
```

## Troubleshooting

See `docs/debug-notes.md` for common issues (silent firmware, garbled UART,
`read_spi` returning zeroes, bridge/GDB connection failures) and a Renode
quick-reference (`pause`, `start`, `emulation RunFor`, `machine Reset`).

Two additional issues fixed in this repo, worth knowing about if you ever
touch `renode/platform.repl` or `renode/test.robot` again:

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
