#include "shell.h"
#include "uart.h"
#include "spi.h"
#include "telemetry.h"
#include "sensor.h"
#include <string.h>
#include <stdlib.h>

#define SHELL_MAX_LINE_LEN 80

static char line_buf[SHELL_MAX_LINE_LEN];
static uint8_t line_idx = 0;

void shell_init(void) {
    line_idx = 0;
    memset(line_buf, 0, sizeof(line_buf));
    uart_printf("\r\n--- Virtual Embedded Gateway Shell ---\r\n> ");
}

static void handle_command(char *line) {
    char *cmd = strtok(line, " ");
    if (cmd == NULL) {
        uart_printf("\r\n> ");
        return;
    }

    if (strcmp(cmd, "help") == 0) {
        uart_printf("\r\nAvailable commands:\r\n");
        uart_printf("  help       - Show this help message\r\n");
        uart_printf("  status     - Show gateway status\r\n");
        uart_printf("  read_spi   - Read simulated SPI Flash ID\r\n");
        uart_printf("  dump_stats - Dump communication and packet stats\r\n");
        uart_printf("  send_frame <type> <data> - Send a framed packet (data is string)\r\n");
        uart_printf("  sensor     - Show governor sensor readings\r\n");
        uart_printf("  inject <overspeed|overtemp|off> - Force a sensor fault\r\n");
    } else if (strcmp(cmd, "status") == 0) {
        uart_printf("\r\nGateway Status:\r\n");
        uart_printf("  Uptime:       %lu ms\r\n", telemetry_get_uptime());
        uart_printf("  Tx Frames:    %u\r\n", telemetry_get_tx_count());
        uart_printf("  Rx Frames:    %u\r\n", telemetry_get_rx_count());
        uart_printf("  Err Frames:   %u\r\n", telemetry_get_err_count());
    } else if (strcmp(cmd, "read_spi") == 0) {
        uint8_t mid, mt, cap;
        spi_read_flash_id(&mid, &mt, &cap);
        uart_printf("\r\nSPI Flash Identification:\r\n");
        uart_printf("  Manufacturer ID: 0x%02X\r\n", mid);
        uart_printf("  Memory Type:     0x%02X\r\n", mt);
        uart_printf("  Capacity ID:     0x%02X\r\n", cap);
    } else if (strcmp(cmd, "dump_stats") == 0) {
        telemetry_dump_stats();
    } else if (strcmp(cmd, "send_frame") == 0) {
        char *type_str = strtok(NULL, " ");
        char *data_str = strtok(NULL, "");
        if (!type_str || !data_str) {
            uart_printf("\r\nUsage: send_frame <type> <data_string>\r\n");
        } else {
            uint8_t type = (uint8_t)atoi(type_str);
            telemetry_send_custom_frame(type, (const uint8_t *)data_str, strlen(data_str));
            uart_printf("\r\nFrame sent successfully.\r\n");
        }
    } else if (strcmp(cmd, "sensor") == 0) {
        sensor_reading_t r = sensor_read();
        uart_printf("\r\nSensor:\r\n");
        uart_printf("  Shaft:   %u rpm\r\n", r.shaft_rpm);
        uart_printf("  Exhaust: %d dC\r\n", r.exhaust_decic);
        uart_printf("  Valve:   %u pct\r\n", r.fuel_valve_pct);
        uart_printf("  SpErr:   %d rpm\r\n", r.setpoint_err_rpm);
        uart_printf("  Flags:   0x%02X\r\n", r.flags);
    } else if (strcmp(cmd, "inject") == 0) {
        char *arg = strtok(NULL, " ");
        if (arg && strcmp(arg, "overspeed") == 0) {
            sensor_inject(FAULT_OVERSPEED);
        } else if (arg && strcmp(arg, "overtemp") == 0) {
            sensor_inject(FAULT_OVERTEMP);
        } else if (arg && strcmp(arg, "off") == 0) {
            sensor_inject(FAULT_NONE);
        } else {
            uart_printf("\r\nUsage: inject <overspeed|overtemp|off>\r\n");
            arg = NULL;
        }
        if (arg) uart_printf("\r\nFault injected: %s (flags=0x%02X)\r\n", arg, sensor_read().flags);
    } else {
        uart_printf("\r\nUnknown command: '%s'. Type 'help' for options.\r\n", cmd);
    }
    uart_printf("\r\n> ");
}

void shell_poll(void) {
    char c;
    while (uart_getc(&c)) {
        if (c == '\r' || c == '\n') {
            line_buf[line_idx] = '\0';
            handle_command(line_buf);
            line_idx = 0;
        } else if (c == '\b' || c == 127) {
            if (line_idx > 0) {
                line_idx--;
                uart_putc('\b');
                uart_putc(' ');
                uart_putc('\b');
            }
        } else {
            if (line_idx < SHELL_MAX_LINE_LEN - 1) {
                line_buf[line_idx++] = c;
                uart_putc(c);
            }
        }
    }
}
