#ifndef SWEAC_OPTICAL_H
#define SWEAC_OPTICAL_H
#include <stdbool.h>
#include <stdint.h>
/* Portable validation of one acquired dark/reference/sample triplet. Not a
 * hardware scheduler, ADC driver, emitter driver or UV safety certification. */
#define SWEAC_OPTICAL_ADC_MAX 0xFFFFFFu
#define SWEAC_OPTICAL_LOW_REFERENCE 0x0001u
#define SWEAC_OPTICAL_SATURATION    0x0002u
#define SWEAC_OPTICAL_STALE         0x0004u
#define SWEAC_OPTICAL_DISCONNECT    0x0008u
#define SWEAC_OPTICAL_SEQUENCE      0x0010u
#define SWEAC_OPTICAL_INVALID       0x0020u

typedef struct {
    uint32_t counts;
    uint32_t sequence;
    uint64_t timestamp_ms;
    bool connected;
    bool source_off;
} sweac_optical_reading;

typedef struct {
    uint32_t min_reference_delta;  /* counts above dark, calibration-dependent */
    uint32_t saturation_threshold; /* raw ADC counts, must be <= ADC_MAX */
    uint32_t max_age_ms;            /* accepted acquisition age */
    uint32_t max_triplet_span_ms;   /* maximum dark-to-lit interval */
    uint32_t calibration_id;        /* version/identity, not integrity proof */
    uint32_t gain_id;               /* actual analog gain configuration ID */
    uint32_t integration_us;        /* actual ADC integration setting */
} sweac_optical_config;

typedef struct {
    sweac_optical_reading dark;
    sweac_optical_reading reference;
    sweac_optical_reading sample;
    uint32_t calibration_id, gain_id, integration_us, sequence;
    uint64_t timestamp_ms;
    uint32_t reference_delta, sample_delta;
    uint16_t flags;
    bool valid;
} sweac_optical_frame;

/* Source must have been OFF for dark, ON for both lit samples. Call only
 * after independent ADC/data-integrity validation. Every invalid case
 * generates flags and a non-valid frame; no normalized reading is emitted. */
bool sweac_optical_evaluate(const sweac_optical_config *cfg,
                            sweac_optical_reading dark,
                            sweac_optical_reading reference,
                            sweac_optical_reading sample,
                            uint64_t now_ms, sweac_optical_frame *out);
#endif
