#include "telemetry.h"
#include "uart.h"
#include "sensor.h"
#include <string.h>

static uint16_t tx_frames = 0;
static uint16_t rx_frames = 0;
static uint16_t err_frames = 0;

extern volatile uint32_t uptime_ms;

void telemetry_init(void) {
    tx_frames = 0;
    rx_frames = 0;
    err_frames = 0;
}

void telemetry_inc_tx(void) {
    tx_frames++;
}

void telemetry_inc_rx(void) {
    rx_frames++;
}

void telemetry_inc_err(void) {
    err_frames++;
}

uint32_t telemetry_get_uptime(void) {
    return uptime_ms;
}

uint16_t telemetry_get_tx_count(void) {
    return tx_frames;
}

uint16_t telemetry_get_rx_count(void) {
    return rx_frames;
}

uint16_t telemetry_get_err_count(void) {
    return err_frames;
}

void telemetry_send_frame_to_hardware(const packet_t *pkt) {
    uint8_t buffer[128];
    uint16_t len = packet_serialize(pkt, buffer, sizeof(buffer));
    if (len > 0) {
        uart2_write(buffer, len);
        tx_frames++;
    }
}

void telemetry_send_status(void) {
    packet_t pkt;
    pkt.type = MSG_TYPE_STATUS;
    pkt.len = 10;
    
    uint32_t time = uptime_ms;
    pkt.payload[0] = (uint8_t)(time >> 24);
    pkt.payload[1] = (uint8_t)(time >> 16);
    pkt.payload[2] = (uint8_t)(time >> 8);
    pkt.payload[3] = (uint8_t)time;

    pkt.payload[4] = (uint8_t)(tx_frames >> 8);
    pkt.payload[5] = (uint8_t)tx_frames;

    pkt.payload[6] = (uint8_t)(rx_frames >> 8);
    pkt.payload[7] = (uint8_t)rx_frames;

    pkt.payload[8] = (uint8_t)(err_frames >> 8);
    pkt.payload[9] = (uint8_t)err_frames;

    pkt.checksum = packet_calculate_checksum(&pkt);

    telemetry_send_frame_to_hardware(&pkt);
}

void telemetry_send_sensor(void) {
    sensor_reading_t r = sensor_read();
    packet_t pkt;
    pkt.type = MSG_TYPE_SENSOR;
    pkt.len = 8;
    pkt.payload[0] = (uint8_t)(r.shaft_rpm >> 8);
    pkt.payload[1] = (uint8_t)r.shaft_rpm;
    pkt.payload[2] = (uint8_t)((uint16_t)r.exhaust_decic >> 8);
    pkt.payload[3] = (uint8_t)r.exhaust_decic;
    pkt.payload[4] = r.fuel_valve_pct;
    pkt.payload[5] = (uint8_t)((uint16_t)r.setpoint_err_rpm >> 8);
    pkt.payload[6] = (uint8_t)r.setpoint_err_rpm;
    pkt.payload[7] = r.flags;
    pkt.checksum = packet_calculate_checksum(&pkt);

    telemetry_send_frame_to_hardware(&pkt);
}

void telemetry_send_spi_data(const uint8_t *data, uint8_t len) {
    packet_t pkt;
    pkt.type = MSG_TYPE_SPI_DATA;
    pkt.len = len > MAX_PAYLOAD_SIZE ? MAX_PAYLOAD_SIZE : len;
    memcpy(pkt.payload, data, pkt.len);
    pkt.checksum = packet_calculate_checksum(&pkt);

    telemetry_send_frame_to_hardware(&pkt);
}

void telemetry_send_custom_frame(uint8_t type, const uint8_t *payload, uint8_t len) {
    packet_t pkt;
    pkt.type = type;
    pkt.len = len > MAX_PAYLOAD_SIZE ? MAX_PAYLOAD_SIZE : len;
    memcpy(pkt.payload, payload, pkt.len);
    pkt.checksum = packet_calculate_checksum(&pkt);

    telemetry_send_frame_to_hardware(&pkt);
}

void telemetry_dump_stats(void) {
    uart_printf("\r\nSystem Statistics:\r\n");
    uart_printf("  Tx Frames: %u\r\n", tx_frames);
    uart_printf("  Rx Frames: %u\r\n", rx_frames);
    uart_printf("  Errors:    %u\r\n", err_frames);
}
