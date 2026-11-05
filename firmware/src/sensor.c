/* Gas-turbine governor model, ported from vsntll/Gas-Turbine-Speed-Governor
   (firmware/arm/pid_loop.c): fuel/combustor lag 1/(tau_f s + 1), rotor
   1/(J s + D), PID tuned by pidtune, RK4 integration, all per-unit deviation
   from rated. Added here: rated rpm, valve range and an exhaust-temp model,
   which the governor project (speed-only) does not define. */

#include "sensor.h"

#define TAU_F 0.4f
#define J     5.0f
#define D     0.5f
#define KP    4.2224f
#define KI    1.0444f
#define KD    1.9975f
#define NFILT 100.0f

#define DT          0.01f   /* RK4 step; 10 steps per 100 ms update */
#define RATED_RPM   3600.0f /* 60 Hz generator set */
#define VALVE_BASE  50.0f   /* % open at rated speed, no load step */
#define VALVE_GAIN  100.0f  /* % per p.u. fuel deviation */
#define EGT_BASE_C  400.0f  /* exhaust temp at 0% valve */
#define EGT_GAIN_C  3.0f    /* degC per % valve */
#define OVERTEMP_C  200.0f  /* hot-section fault offset */
#define LOAD_PERIOD 200     /* updates (20 s) between 10% load steps */

typedef struct { float Tf, N, xi, xd; } state_t;

static state_t st;
static float wf_cmd;
static float load;
static uint32_t ticks;
static sensor_fault_t fault;

static float valve_pct(float wf) {
    float v = VALVE_BASE + VALVE_GAIN * wf;
    return v < 0.0f ? 0.0f : (v > 100.0f ? 100.0f : v);
}

static state_t deriv(state_t s, float *wf_out) {
    float e = 0.0f - s.N;
    float wf = KP * e + KI * s.xi + KD * NFILT * (e - s.xd);
    if (fault == FAULT_OVERSPEED) wf = (100.0f - VALVE_BASE) / VALVE_GAIN; /* valve stuck fully open */
    state_t d = {
        (wf - s.Tf) / TAU_F,
        (s.Tf - load - D * s.N) / J,
        e,
        NFILT * (e - s.xd),
    };
    if (wf_out) *wf_out = wf;
    return d;
}

static state_t add(state_t a, state_t k, float h) {
    state_t r = {a.Tf + h * k.Tf, a.N + h * k.N, a.xi + h * k.xi, a.xd + h * k.xd};
    return r;
}

static void rk4_step(void) {
    state_t k1 = deriv(st, &wf_cmd);
    state_t k2 = deriv(add(st, k1, DT / 2), 0);
    state_t k3 = deriv(add(st, k2, DT / 2), 0);
    state_t k4 = deriv(add(st, k3, DT), 0);
    st.Tf += DT / 6 * (k1.Tf + 2 * k2.Tf + 2 * k3.Tf + k4.Tf);
    st.N  += DT / 6 * (k1.N + 2 * k2.N + 2 * k3.N + k4.N);
    st.xi += DT / 6 * (k1.xi + 2 * k2.xi + 2 * k3.xi + k4.xi);
    st.xd += DT / 6 * (k1.xd + 2 * k2.xd + 2 * k3.xd + k4.xd);
}

void sensor_init(void) {
    st = (state_t){0, 0, 0, 0};
    wf_cmd = load = 0.0f;
    ticks = 0;
    fault = FAULT_NONE;
}

void sensor_update(void) {
    /* Alternate 0% / 10% load steps (the governor project's design point). */
    load = ((ticks / LOAD_PERIOD) % 2) ? 0.10f : 0.0f;
    ticks++;
    for (int i = 0; i < 10; i++) rk4_step();
}

void sensor_inject(sensor_fault_t f) {
    fault = f;
    if (f == FAULT_NONE) st.xi = 0.0f; /* drop windup from the stuck-valve period */
}

sensor_reading_t sensor_read(void) {
    float rpm = RATED_RPM * (1.0f + st.N);
    float valve = valve_pct(wf_cmd);
    float egt = EGT_BASE_C + EGT_GAIN_C * valve + (fault == FAULT_OVERTEMP ? OVERTEMP_C : 0.0f);
    sensor_reading_t r;
    r.shaft_rpm = rpm < 0.0f ? 0 : (rpm > 65535.0f ? 65535 : (uint16_t)(rpm + 0.5f));
    r.exhaust_decic = (int16_t)(egt * 10.0f);
    r.fuel_valve_pct = (uint8_t)(valve + 0.5f);
    r.setpoint_err_rpm = (int16_t)(RATED_RPM - rpm);
    r.flags = (fault == FAULT_OVERSPEED ? SENSOR_FLAG_OVERSPEED_FAULT : 0)
            | (fault == FAULT_OVERTEMP ? SENSOR_FLAG_OVERTEMP_FAULT : 0)
            | ((valve <= 0.0f || valve >= 100.0f) ? SENSOR_FLAG_VALVE_SATURATED : 0);
    return r;
}
