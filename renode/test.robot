*** Settings ***
Suite Setup       Setup
Suite Teardown    Teardown
Test Setup        Reset Emulation
Library           Renode
Library           Process
Library           String
Library           Collections
Resource          ${RENODEKEYWORDS}

*** Variables ***
${PLATFORM_REPL}    ${CURDIR}/platform.repl
${FIRMWARE_ELF}     ${CURDIR}/../firmware/firmware.elf
${UART}             sysbus.usart1
${TIMEOUT}          15

*** Keywords ***
Boot Firmware
    [Documentation]    Create the machine, load ELF, attach terminal, start.
    Execute Command    mach create "virtual-embedded-gateway"
    Execute Command    machine LoadPlatformDescription @${PLATFORM_REPL}
    Execute Command    sysbus LoadELF @${FIRMWARE_ELF}
    Create Terminal Tester    ${UART}    timeout=${TIMEOUT}
    Execute Command    start

*** Test Cases ***
Should Print Initialization Banner
    [Documentation]    Firmware prints a startup banner over USART1 on boot.
    Boot Firmware
    Wait For Line On Uart    System Initialized!    timeout=${TIMEOUT}
    Wait For Line On Uart    Virtual Embedded Gateway Shell    timeout=${TIMEOUT}

Should Display Shell Prompt
    [Documentation]    The shell prompt appears after the startup banner.
    Boot Firmware
    Wait For Prompt On Uart    >    timeout=${TIMEOUT}

Should Respond To Help Command
    [Documentation]    The help command lists all supported commands.
    Boot Firmware
    Wait For Prompt On Uart    >    timeout=${TIMEOUT}
    Write Line To Uart    help
    Wait For Line On Uart    Available commands:    timeout=${TIMEOUT}
    Wait For Line On Uart    help    timeout=${TIMEOUT}
    Wait For Line On Uart    status    timeout=${TIMEOUT}
    Wait For Line On Uart    read_spi    timeout=${TIMEOUT}
    Wait For Line On Uart    dump_stats    timeout=${TIMEOUT}
    Wait For Line On Uart    send_frame    timeout=${TIMEOUT}

Should Show Gateway Status
    [Documentation]    The status command prints uptime and frame counters.
    Boot Firmware
    Wait For Prompt On Uart    >    timeout=${TIMEOUT}
    Write Line To Uart    status
    Wait For Line On Uart    Gateway Status:    timeout=${TIMEOUT}
    Wait For Line On Uart    Uptime:    timeout=${TIMEOUT}
    Wait For Line On Uart    Tx Frames:    timeout=${TIMEOUT}
    Wait For Line On Uart    Rx Frames:    timeout=${TIMEOUT}
    Wait For Line On Uart    Err Frames:    timeout=${TIMEOUT}

Should Read SPI Flash ID
    [Documentation]    read_spi issues the JEDEC RDID command and prints results.
    Boot Firmware
    Wait For Prompt On Uart    >    timeout=${TIMEOUT}
    Write Line To Uart    read_spi
    Wait For Line On Uart    SPI Flash Identification:    timeout=${TIMEOUT}
    Wait For Line On Uart    Manufacturer ID:    timeout=${TIMEOUT}
    Wait For Line On Uart    Memory Type:    timeout=${TIMEOUT}
    Wait For Line On Uart    Capacity ID:    timeout=${TIMEOUT}

Should Dump Statistics
    [Documentation]    dump_stats prints TX/RX/error counters.
    Boot Firmware
    Wait For Prompt On Uart    >    timeout=${TIMEOUT}
    Write Line To Uart    dump_stats
    Wait For Line On Uart    System Statistics:    timeout=${TIMEOUT}
    Wait For Line On Uart    Tx Frames:    timeout=${TIMEOUT}
    Wait For Line On Uart    Rx Frames:    timeout=${TIMEOUT}
    Wait For Line On Uart    Errors:    timeout=${TIMEOUT}

Should Reject Unknown Command
    [Documentation]    Unrecognised commands trigger a descriptive error message.
    Boot Firmware
    Wait For Prompt On Uart    >    timeout=${TIMEOUT}
    Write Line To Uart    bogus_command
    Wait For Line On Uart    Unknown command:    timeout=${TIMEOUT}

Should Send Custom Frame
    [Documentation]    send_frame transmits a user-specified framed packet.
    Boot Firmware
    Wait For Prompt On Uart    >    timeout=${TIMEOUT}
    Write Line To Uart    send_frame 5 hello
    Wait For Line On Uart    Frame sent successfully.    timeout=${TIMEOUT}

Should Flag Injected Overspeed
    [Documentation]    inject overspeed sets the overspeed flag in sensor readings.
    Boot Firmware
    Wait For Prompt On Uart    >    timeout=${TIMEOUT}
    Write Line To Uart    sensor
    Wait For Line On Uart    Flags:${SPACE * 3}0x00    timeout=${TIMEOUT}
    Write Line To Uart    inject overspeed
    Wait For Line On Uart    Fault injected: overspeed (flags=0x01)    timeout=${TIMEOUT}
    Write Line To Uart    sensor
    # bit 0 = overspeed; bit 2 (valve saturated) appears after the next 100 ms model tick
    Wait For Line On Uart    Flags: +0x0[15]    timeout=${TIMEOUT}    treatAsRegex=true
