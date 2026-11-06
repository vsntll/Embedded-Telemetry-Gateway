#ifndef TELEMETRY_H
#define TELEMETRY_H

#include <stdint.h>
#include "packet.h"

void telemetry_init(void);
void telemetry_inc_tx(void);
void telemetry_inc_rx(void);
void telemetry_inc_err(void);

uint32_t telemetry_get_uptime(void);
uint16_t telemetry_get_tx_count(void);
uint16_t telemetry_get_rx_count(void);
uint16_t telemetry_get_err_count(void);

void telemetry_send_status(void);
void telemetry_send_sensor(void);
void telemetry_send_spi_data(const uint8_t *data, uint8_t len);
void telemetry_send_custom_frame(uint8_t type, const uint8_t *payload, uint8_t len);
void telemetry_dump_stats(void);

#endif // TELEMETRY_H
