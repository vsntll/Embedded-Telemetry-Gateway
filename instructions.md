# Virtual Embedded Protocol Gateway

A simulation-based embedded systems project built in C that demonstrates UART, SPI, and TCP/IP style communication without requiring any physical hardware. The project runs firmware inside Renode, uses virtual peripherals for protocol interaction, and connects the simulated embedded target to host-side tools for debugging, testing, and end-to-end message flow. [cite:82][cite:56]

## Overview

This project simulates a microcontroller-based protocol gateway that reads data from a virtual SPI device, exposes a UART command-line interface for configuration and diagnostics, and forwards framed telemetry to a host-side TCP service. The goal is to practice embedded firmware architecture, protocol handling, buffer management, state machines, and debugger-driven validation in a realistic but zero-cost development environment. [cite:82][cite:56]

Rather than building a toy demo around one interface, this project combines several common embedded patterns into one system: peripheral communication, serial diagnostics, packet parsing, command handling, and host integration. Renode supports ELF loading, GDB debugging, UART analyzers, and scripted platform setup, which makes it a strong fit for a portfolio project centered on firmware development before real hardware exists. [cite:73][cite:56]

## Why this project

This project is designed to showcase the kinds of skills expected in embedded and firmware roles:

- Writing modular embedded C code with clear driver boundaries.
- Implementing UART command parsing and diagnostic logging. [cite:82]
- Interfacing with a simulated SPI peripheral or SPI flash device. [cite:78]
- Using ring buffers, packet framing, checksums, and finite-state parsing.
- Running firmware in a simulation environment and debugging with GDB through VS Code. [cite:56][cite:53]
- Building repeatable tests without needing a board, debugger, or sensors. [cite:76]

This makes the project useful both as a learning platform and as a portfolio artifact for embedded software or hardware-adjacent firmware roles.

## System architecture

The system is split into three major components:

### 1. Firmware

The firmware is written in C and runs as an ELF inside Renode. It is responsible for:

- Initializing the virtual platform and communication layers.
- Reading data from a simulated SPI device.
- Handling UART shell commands from the user.
- Packing telemetry into framed messages.
- Managing internal buffers, parser state, and error counters. [cite:73][cite:82]

### 2. Simulated hardware

Renode provides the virtual target board, scriptable platform configuration, UART analyzers, and a GDB server for source-level debugging. The simulation is configured through `.resc` platform scripts and launched either directly or through VS Code. [cite:56][cite:73][cite:53]

### 3. Host-side network bridge

A host utility written in C receives messages from the firmware path and forwards them to a TCP client/server workflow on the PC. This lets the project demonstrate TCP/IP-style integration and end-to-end protocol handling even though the embedded target itself is fully simulated.

## Core features

- **UART shell** for commands such as `help`, `status`, `read_spi`, `dump_stats`, and `send_frame`. [cite:82]
- **SPI communication layer** that reads structured data from a virtual peripheral or flash model. [cite:78]
- **Packet framing** with headers, payload length, checksum, and error handling.
- **Ring-buffered transport paths** for UART RX/TX and telemetry staging.
- **Finite-state parser** for robust command and frame decoding.
- **Host TCP bridge** to visualize or log outgoing embedded telemetry.
- **VS Code + GDB debugging** with breakpoints, stepping, and variable inspection. [cite:56][cite:53]
- **Automated simulator-based tests** to validate logs, parser behavior, and protocol responses. [cite:76]

## Learning goals

This project is designed to build practical embedded engineering skills in a way that mirrors real firmware work:

- Driver abstraction and clean module separation.
- Byte-oriented protocol design.
- Nonblocking communication patterns.
- Error detection and recovery.
- Debugging firmware without real hardware. [cite:56]
- Writing code that is testable under simulation. [cite:76]
- Moving from “just code that works” to “firmware with tooling, tests, and observability.” [cite:76]

## Tools and stack

- **Language:** C.
- **Simulator:** Renode. [cite:56]
- **Editor/Debugging:** VS Code + GDB integration. [cite:56][cite:53]
- **Virtual interfaces:** UART analyzer, simulated SPI peripheral, scripted platform configuration. [cite:73][cite:82]
- **Host-side networking:** TCP client/server utility written in C.
- **Build/debug artifacts:** ELF firmware image, `.resc` simulation script, VS Code launch/tasks configuration. [cite:56]

## Example workflow

1. Build the firmware into an ELF.
2. Launch Renode with the project’s `.resc` script. [cite:73]
3. Open a UART analyzer or expose UART to the host. [cite:82]
4. Attach GDB from VS Code and start stepping through initialization. [cite:56]
5. Send UART shell commands to trigger SPI reads and status dumps. [cite:82]
6. Forward outgoing telemetry to the host TCP tool and inspect packet behavior.
7. Run scripted tests to verify expected logs, responses, and parser correctness. [cite:76]

## Example repository structure

```text
virtual-embedded-protocol-gateway/
├── README.md
├── docs/
│   ├── architecture.md
│   ├── protocol.md
│   ├── debug-notes.md
│   └── screenshots/
├── firmware/
│   ├── inc/
│   │   ├── uart.h
│   │   ├── spi.h
│   │   ├── packet.h
│   │   ├── ring_buffer.h
│   │   ├── shell.h
│   │   └── telemetry.h
│   ├── src/
│   │   ├── main.c
│   │   ├── uart.c
│   │   ├── spi.c
│   │   ├── packet.c
│   │   ├── ring_buffer.c
│   │   ├── shell.c
│   │   └── telemetry.c
│   └── tests/
├── host/
│   ├── tcp_bridge.c
│   ├── tcp_client.c
│   └── log_parser.c
├── renode/
│   ├── platform.resc
│   ├── platform.repl
│   └── test.robot
└── .vscode/
    ├── launch.json
    └── tasks.json
```

This layout keeps firmware, host tooling, simulator configuration, and documentation clearly separated, which makes the repository easier to read and more professional for recruiters and engineers reviewing your work. [cite:56]

## What each file does

This setup is intentionally modular so each file has a clear responsibility, which is a good fit for embedded C development and easier to explain in interviews. [cite:6]

### Top level

- `README.md` - Main project overview, setup instructions, architecture summary, and usage guide.

### docs/

- `docs/architecture.md` - Describes the system at a high level, including data flow between the firmware, simulated peripherals, UART shell, and host TCP bridge.
- `docs/protocol.md` - Documents the UART command format, telemetry frame layout, checksum rules, and any SPI register map or message structure you define.
- `docs/debug-notes.md` - Stores debugging tips, common Renode commands, GDB notes, and screenshots or examples of expected UART output.
- `docs/screenshots/` - Holds UART analyzer screenshots, VS Code debug screenshots, and diagrams used in the README or portfolio writeup.

### firmware/inc/

- `firmware/inc/uart.h` - Declares the UART interface used by the firmware, including init, transmit, receive, and logging helpers.
- `firmware/inc/spi.h` - Declares the SPI abstraction layer so the rest of the firmware can talk to a simulated peripheral without hardcoding low-level details everywhere.
- `firmware/inc/packet.h` - Defines packet structures, frame constants, checksum helpers, and encode/decode function declarations.
- `firmware/inc/ring_buffer.h` - Declares a reusable ring buffer used for UART RX/TX queues and possibly telemetry staging.
- `firmware/inc/shell.h` - Declares the UART shell interface, command parser entry points, and command handler registration if you choose to support multiple commands cleanly.
- `firmware/inc/telemetry.h` - Declares telemetry collection and formatting functions that package sensor or status data into outbound frames.

### firmware/src/

- `firmware/src/main.c` - Entry point for the firmware; performs initialization, starts the main loop, polls or services modules, and coordinates overall program flow.
- `firmware/src/uart.c` - Implements UART send/receive behavior, buffering, and debug print support for the Renode UART path. [cite:82]
- `firmware/src/spi.c` - Implements reads and writes to the virtual SPI peripheral or flash model and translates raw device data into firmware-friendly values. [cite:78]
- `firmware/src/packet.c` - Implements frame creation, parsing, checksum validation, and any byte-stuffing or framing rules used between modules.
- `firmware/src/ring_buffer.c` - Implements the fixed-size circular buffer used to manage byte streams safely and efficiently.
- `firmware/src/shell.c` - Implements the UART command shell, including tokenizing input, matching commands, validating arguments, and printing responses.
- `firmware/src/telemetry.c` - Collects system status, packet counters, error counters, and SPI-derived data, then builds outbound telemetry messages.

### firmware/tests/

- `firmware/tests/` - Contains unit-style or host-built tests for individual firmware modules such as ring buffers, packet parsing, and checksum logic.

### host/

- `host/tcp_bridge.c` - Main host-side bridge program that receives data from the firmware path and forwards it to a TCP client or server workflow.
- `host/tcp_client.c` - Small client utility used to connect to the bridge, inspect messages, and verify end-to-end communication.
- `host/log_parser.c` - Optional helper that parses captured telemetry or UART logs into a human-readable form for testing and debugging.

### renode/

- `renode/platform.resc` - Main Renode startup script that creates the machine, loads the platform description, loads the ELF, opens analyzers, and starts execution. [cite:73]
- `renode/platform.repl` - Platform description file that defines the machine layout and attached virtual devices, such as the MCU, UART, and SPI-backed components.
- `renode/test.robot` - Automated Renode test script used to boot the firmware, capture output, send commands, and verify expected behavior. [cite:76]

### .vscode/

- `.vscode/launch.json` - Debug configuration used by VS Code to attach GDB to Renode for breakpoints, stepping, and register or memory inspection. [cite:56][cite:53]
- `.vscode/tasks.json` - Build and run tasks so VS Code can compile firmware, launch Renode, and streamline the edit-build-debug cycle. [cite:56]

## Suggested implementation order

If building this from scratch, the cleanest order is:

1. `ring_buffer.c` and `ring_buffer.h` - build the byte queue first because UART and packet parsing depend on it.
2. `packet.c` and `packet.h` - define the frame format next so you know what data is moving through the system.
3. `uart.c` and `uart.h` - get a working UART path and print debug output in Renode. [cite:82]
4. `shell.c` and `shell.h` - add simple commands like `help`, `status`, and `ping`.
5. `spi.c` and `spi.h` - connect the shell to a simulated SPI read path. [cite:78]
6. `telemetry.c` and `telemetry.h` - build outbound status frames and counters.
7. `main.c` - tie all modules together in the main loop.
8. `tcp_bridge.c` and `tcp_client.c` - add the host integration layer.
9. `platform.resc`, `platform.repl`, and `launch.json` - finalize simulator and debugger setup. [cite:73][cite:56]
10. `test.robot` - automate the main demo path. [cite:76]

## Suggested milestones

### Milestone 1: UART shell

Implement a basic UART command interface and expose startup logs in Renode’s UART analyzer. This gives you a visible “firmware is alive” milestone very early. [cite:82]

### Milestone 2: Packet layer

Add ring buffers, frame headers, checksums, and parser state machines so the firmware can safely process structured messages. This is one of the most interview-relevant parts of the project.

### Milestone 3: SPI integration

Add a simulated SPI-backed sensor or flash interaction and expose it through shell commands like `read_spi` and `dump_regs`. This demonstrates peripheral-level embedded work beyond simple serial I/O. [cite:78]

### Milestone 4: Host TCP bridge

Create a host-side TCP tool in C that receives telemetry or commands and displays them in a human-readable way. This ties the project back to TCP/IP and systems integration.

### Milestone 5: Debug and tests

Add VS Code debugging, GDB attachment, simulator scripts, and automated tests for common command and packet paths. This is where the project starts looking like engineering work rather than just a code demo. [cite:56][cite:76]

## Resume-ready summary

> Built a C-based virtual embedded gateway in Renode that simulated UART diagnostics, SPI peripheral communication, and host-side TCP integration, with VS Code + GDB debugging and automated simulator-driven testing. [cite:56][cite:82]

## Future extensions

- Add CRC instead of a simple checksum.
- Add configuration persistence in simulated flash. [cite:78]
- Add fault injection and timeout recovery tests. [cite:76]
- Add a second node in Renode for multi-device communication.
- Replace the host logger with a small dashboard or packet visualizer.
- Add CI that builds firmware and runs Renode-based tests automatically. [cite:76]
