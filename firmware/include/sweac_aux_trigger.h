#ifndef SWEAC_AUX_TRIGGER_H
#define SWEAC_AUX_TRIGGER_H

#include <stdbool.h>
#include <stdint.h>

#define SWEAC_AUX_INPUT_COUNT 6u
#define SWEAC_AUX_EDGE_RISING 1u
#define SWEAC_AUX_EDGE_FALLING 2u
#define SWEAC_AUX_TO_CAMERA 1u
#define SWEAC_AUX_TO_OUTPUT 2u
#define SWEAC_AUX_TO_CM4 4u

typedef struct {
    uint16_t debounce_ms;
    uint8_t edges;
    uint8_t destinations;
    bool active_low;
} sweac_aux_trigger_config;

typedef struct {
    uint64_t event_id;
    uint64_t timestamp_ms;
    uint8_t port;
    uint8_t edge;
    uint8_t destinations;
} sweac_aux_trigger_event;

typedef struct {
    sweac_aux_trigger_config config;
    uint64_t candidate_since;
    bool initialized;
    bool stable;
    bool candidate;
} sweac_aux_trigger_input;

typedef struct {
    sweac_aux_trigger_input input[SWEAC_AUX_INPUT_COUNT];
    uint64_t last_event_id;
    uint64_t last_sample_ms;
    bool sampled;
} sweac_aux_trigger_bank;

/* Zero initialization disables all destinations. Configuration must come
 * from trusted local policy. Port numbers match J1 through J6. */
bool sweac_aux_trigger_configure(sweac_aux_trigger_bank *bank, uint8_t port,
                                 sweac_aux_trigger_config config);

/* Call from a single STM32 acquisition context with monotonic time. Bit zero
 * corresponds to J1. Invalid inputs lose their baseline and re-arm quietly.
 * events must hold six records; simultaneous qualified edges are all returned.
 * Edge selection applies after polarity inversion. Timestamp is the first
 * sample of the qualified level, with resolution bounded by sample cadence. */
uint8_t sweac_aux_trigger_sample(sweac_aux_trigger_bank *bank, uint8_t levels,
                                 uint8_t valid, uint64_t now_ms,
                                 sweac_aux_trigger_event events[SWEAC_AUX_INPUT_COUNT]);

#endif
