#ifndef SWEAC_FLOW_H
#define SWEAC_FLOW_H
#include <stdbool.h>
#include <stdint.h>

#define SWEAC_FLOW_CHANNELS 3u
typedef struct {
    uint32_t calibration_id, pulses_per_litre, min_period_us, stale_us;
} sweac_flow_config;
typedef struct {
    sweac_flow_config config;
    uint64_t count;
    uint32_t last_us, period_us;
    bool configured, seen, have_period;
} sweac_flow_channel;
typedef struct { sweac_flow_channel channel[SWEAC_FLOW_CHANNELS]; } sweac_flow;
typedef struct {
    uint64_t count, millilitres_per_minute;
    uint32_t calibration_id;
    bool valid;
} sweac_flow_reading;

/* Zero-initialize first. Serialize all access (including 64-bit counts) if
 * an ISR is used. Time is a wrapping 1 MHz clock; poll within stale_us even
 * with no edges so expiration cannot be missed across a full counter wrap. */
bool sweac_flow_configure(sweac_flow *, unsigned channel, sweac_flow_config);
void sweac_flow_edge(sweac_flow *, unsigned channel, uint32_t now_us);
/* Call with false on any electrical/acquisition fault: clear period history
 * immediately and require two new edges. Does not grant actuator permission. */
sweac_flow_reading sweac_flow_sample(sweac_flow *, unsigned channel,
                                    uint32_t now_us, bool electrical_ok);
#endif