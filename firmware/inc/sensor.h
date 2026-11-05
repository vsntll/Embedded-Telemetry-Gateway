#ifndef SENSOR_H
#define SENSOR_H

#include <stdint.h>

#define SENSOR_FLAG_OVERSPEED_FAULT 0x01
#define SENSOR_FLAG_OVERTEMP_FAULT  0x02
#define SENSOR_FLAG_VALVE_SATURATED 0x04

typedef enum { FAULT_NONE, FAULT_OVERSPEED, FAULT_OVERTEMP } sensor_fault_t;

typedef struct {
    uint16_t shaft_rpm;
    int16_t exhaust_decic;   /* 0.1 degC */
    uint8_t fuel_valve_pct;
    int16_t setpoint_err_rpm;
    uint8_t flags;
} sensor_reading_t;

void sensor_init(void);
void sensor_update(void);               /* call every 100 ms */
void sensor_inject(sensor_fault_t fault);
sensor_reading_t sensor_read(void);

#endif
