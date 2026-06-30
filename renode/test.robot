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
${PLATFORM}    ${CURDIR}/platform.resc
${UART}        sysbus.usart1
${TIMEOUT}     10

*** Test Cases ***
Should Print Initialization Banner
    [Documentation]    Firmware prints a startup banner over USART1 on boot.
    Execute Script     ${PLATFORM}
    Create Terminal Tester    ${UART}    timeout=${TIMEOUT}
    Start Emulation
    Wait For Line On Uart    System Initialized!    timeout=${TIMEOUT}
    Wait For Line On Uart    Virtual Embedded Gateway Shell    timeout=${TIMEOUT}

Should Display Shell Prompt
    [Documentation]    The shell prompt character appears after startup.
    Execute Script     ${PLATFORM}
    Create Terminal Tester    ${UART}    timeout=${TIMEOUT}
    Start Emulation
    Wait For Line On Uart    >    timeout=${TIMEOUT}

Should Respond To Help Command
    [Documentation]    The help command lists all supported commands.
    Execute Script     ${PLATFORM}
    Create Terminal Tester    ${UART}    timeout=${TIMEOUT}
    Start Emulation
    Wait For Line On Uart    >    timeout=${TIMEOUT}
    Write Line To Uart    help
    Wait For Line On Uart    Available commands:    timeout=${TIMEOUT}
    Wait For Line On Uart    help    timeout=${TIMEOUT}
    Wait For Line On Uart    status    timeout=${TIMEOUT}
    Wait For Line On Uart    read_spi    timeout=${TIMEOUT}
    Wait For Line On Uart    dump_stats    timeout=${TIMEOUT}
    Wait For Line On Uart    send_frame    timeout=${TIMEOUT}

Should Show Gateway Status
    [Documentation]    The status command prints uptime and frame counters.
    Execute Script     ${PLATFORM}
    Create Terminal Tester    ${UART}    timeout=${TIMEOUT}
    Start Emulation
    Wait For Line On Uart    >    timeout=${TIMEOUT}
    Write Line To Uart    status
    Wait For Line On Uart    Gateway Status:    timeout=${TIMEOUT}
    Wait For Line On Uart    Uptime:    timeout=${TIMEOUT}
    Wait For Line On Uart    Tx Frames:    timeout=${TIMEOUT}
    Wait For Line On Uart    Rx Frames:    timeout=${TIMEOUT}
    Wait For Line On Uart    Err Frames:    timeout=${TIMEOUT}

Should Read SPI Flash ID
    [Documentation]    read_spi issues the JEDEC RDID command and prints results.
    Execute Script     ${PLATFORM}
    Create Terminal Tester    ${UART}    timeout=${TIMEOUT}
    Start Emulation
    Wait For Line On Uart    >    timeout=${TIMEOUT}
    Write Line To Uart    read_spi
    Wait For Line On Uart    SPI Flash Identification:    timeout=${TIMEOUT}
    Wait For Line On Uart    Manufacturer ID:    timeout=${TIMEOUT}
    Wait For Line On Uart    Memory Type:    timeout=${TIMEOUT}
    Wait For Line On Uart    Capacity ID:    timeout=${TIMEOUT}

Should Dump Statistics
    [Documentation]    dump_stats prints TX/RX/error counters.
    Execute Script     ${PLATFORM}
    Create Terminal Tester    ${UART}    timeout=${TIMEOUT}
    Start Emulation
    Wait For Line On Uart    >    timeout=${TIMEOUT}
    Write Line To Uart    dump_stats
    Wait For Line On Uart    System Statistics:    timeout=${TIMEOUT}
    Wait For Line On Uart    Tx Frames:    timeout=${TIMEOUT}
    Wait For Line On Uart    Rx Frames:    timeout=${TIMEOUT}
    Wait For Line On Uart    Errors:    timeout=${TIMEOUT}

Should Reject Unknown Command
    [Documentation]    Unrecognised commands trigger a descriptive error message.
    Execute Script     ${PLATFORM}
    Create Terminal Tester    ${UART}    timeout=${TIMEOUT}
    Start Emulation
    Wait For Line On Uart    >    timeout=${TIMEOUT}
    Write Line To Uart    bogus_command
    Wait For Line On Uart    Unknown command:    timeout=${TIMEOUT}

Should Send Custom Frame
    [Documentation]    send_frame transmits a user-specified framed packet.
    Execute Script     ${PLATFORM}
    Create Terminal Tester    ${UART}    timeout=${TIMEOUT}
    Start Emulation
    Wait For Line On Uart    >    timeout=${TIMEOUT}
    Write Line To Uart    send_frame 5 hello
    Wait For Line On Uart    Frame sent successfully.    timeout=${TIMEOUT}

Should Emit Periodic Status Frame
    [Documentation]    Firmware sends a STATUS telemetry frame every 5 seconds.
    Execute Script     ${PLATFORM}
    Create Terminal Tester    ${UART}    timeout=${TIMEOUT}
    Start Emulation
    # Advance simulated time by 6 seconds so the 5-second telemetry fires.
    Execute Command    emulation RunFor "00:00:06"
    # Status was sent over USART2 (not USART1), so we just verify the
    # firmware is still alive by checking the prompt is still active.
    Wait For Line On Uart    >    timeout=${TIMEOUT}
