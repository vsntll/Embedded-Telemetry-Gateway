#include "uart.h"
#include "spi.h"
#include "shell.h"
#include "telemetry.h"
#include "sensor.h"
#include <stdint.h>

#define SYSTICK_CTRL (*(volatile uint32_t *)0xE000E010)
#define SYSTICK_LOAD (*(volatile uint32_t *)0xE000E014)
#define SYSTICK_VAL  (*(volatile uint32_t *)0xE000E018)

volatile uint32_t uptime_ms = 0;

void SysTick_Handler(void) {
    uptime_ms++;
}

void Default_Handler(void) {
    while (1);
}

extern unsigned int _estack;
extern unsigned int _sdata;
extern unsigned int _edata;
extern unsigned int _la_data;
extern unsigned int _sbss;
extern unsigned int _ebss;

void Reset_Handler(void);
int main(void);

__attribute__((section(".vector_table")))
void (* const vector_table[])(void) = {
    (void (*)(void))&_estack,
    Reset_Handler,
    Default_Handler,
    Default_Handler,
    Default_Handler,
    Default_Handler,
    Default_Handler,
    0, 0, 0, 0,
    Default_Handler,
    Default_Handler,
    0,
    Default_Handler,
    SysTick_Handler
};

void Reset_Handler(void) {
    unsigned int *src = &_la_data;
    unsigned int *dest = &_sdata;
    while (dest < &_edata) {
        *dest++ = *src++;
    }

    dest = &_sbss;
    while (dest < &_ebss) {
        *dest++ = 0;
    }

    main();

    while (1);
}

void systick_init(void) {
    SYSTICK_LOAD = 72000 - 1;
    SYSTICK_VAL = 0;
    SYSTICK_CTRL = 0x07;
}

int main(void) {
    systick_init();
    uart_init();
    uart2_init();
    spi_init();
    telemetry_init();
    sensor_init();

    uart_printf("\r\nSystem Initialized!\r\n");
    shell_init();

    uint32_t last_telemetry_time = 0;
    uint32_t last_model_time = 0;
    uint32_t last_sensor_time = 0;

    while (1) {
        uart_poll();
        shell_poll();

        if (uptime_ms - last_telemetry_time >= 5000) {
            telemetry_send_status();
            last_telemetry_time = uptime_ms;
        }

        if (uptime_ms - last_model_time >= 100) {
            sensor_update();
            last_model_time += 100;
        }

        if (uptime_ms - last_sensor_time >= 1000) {
            telemetry_send_sensor();
            last_sensor_time = uptime_ms;
        }
    }

    return 0;
}
