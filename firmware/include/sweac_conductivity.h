#ifndef SWEAC_CONDUCTIVITY_H
#define SWEAC_CONDUCTIVITY_H

#include <stdbool.h>
#include <stdint.h>
#include "sweac_rtd.h"

/* Numerical-only conductivity estimator: NO probe excitation, ADC, calibration
 * storage, actuator control, or TDS conversion. Chosen prototype lock-in profile
 * (not a claim about the unfinished physical analog chain): sinusoidal 1 kHz
 * +/-10 Hz; complex fundamental RMS voltage at the cell in V and current
 * through it in A, both relative to the SAME phase reference. Voltage and
 * current sign conventions must be passive (positive in-phase conductance).
 * Acquisition must first reject ADC clipping, lost excitation, and unsynchronised
 * samples and set the flags below accordingly. These flags are not generated
 * from the numerical data and cannot by themselves verify physical wiring.
 * Electrical envelope: 0.02..1 V RMS, 0.1 uA..5 mA RMS, 10..5000 uS/cm;
 * bounded quadrature/in-phase ratio <=0.1 (|phase| <=5.71 degrees).
 * Cell constant K is cm^-1: uS/cm = (A/V)*K*1e6.
 * Temperature: 0..100 deg C; linear solution-specific compensation to 25 C.
 * Calibration and limits here are chosen numerical prototype acceptance rules,
 * not sensor accuracy, range, excitation-safety, or commissioning evidence. */
#define SWEAC_COND_EXCITATION_HZ 1000.0
#define SWEAC_COND_SAMPLE_MAX_AGE_MS 500u
#define SWEAC_COND_RTD_MAX_SKEW_MS 250u

typedef struct {
    double voltage_cos_v, voltage_sin_v;  /* signed in-phase/quadrature V RMS */
    double current_cos_a, current_sin_a;  /* signed in-phase/quadrature A RMS */
    double excitation_hz;
    uint32_t sampled_ms;
    bool acquisition_ok;  /* waveform and channel chain qualified by caller */
    bool excitation_ok;   /* stimulus independently observed, not merely commanded */
    bool phase_coherent;  /* same reference, frequency and acquisition window */
    bool saturated;       /* any analog/ADC stage clipped, including current */
} sweac_cond_sample;

typedef struct {
    /* Each boot begins zero-initialized and unprovisioned. Caller must load and
     * authenticate a calibration record bound to this exact probe, front end,
     * solution and cell. This struct alone cannot authenticate its provenance. */
    bool provisioned;
    uint32_t calibration_id;  /* nonzero, not a generic/default identity */
    double cell_k_per_cm;     /* measured cell constant cm^-1 */
    double offset_us_cm;      /* subtract electrical blank from raw uS/cm */
    double gain;              /* multiplicative conductivity standard correction */
    double alpha_per_c;       /* EXPLICIT solution-specific fraction / deg C */
} sweac_cond_calibration;

typedef enum {
    SWEAC_COND_OK=0,
    SWEAC_COND_UNPROVISIONED,
    SWEAC_COND_CONFIG_FAULT,
    SWEAC_COND_ACQUISITION_FAULT,
    SWEAC_COND_SATURATED,
    SWEAC_COND_STALE,
    SWEAC_COND_TEMP_FAULT,
    SWEAC_COND_INCOHERENT,
    SWEAC_COND_OPEN,
    SWEAC_COND_SHORT,
    SWEAC_COND_OUT_OF_RANGE
} sweac_cond_fault;

typedef struct {
    bool valid;
    sweac_cond_fault fault;
    uint32_t calibration_id;
    uint32_t sampled_ms;
    double temperature_c;
    double conductivity_us_cm;    /* measured-temperature conductivity */
    double conductivity_25_us_cm; /* solution-specific linear 25 C correction */
    /* No TDS output: mass concentration requires separate solution calibration. */
} sweac_cond_result;

/* water_j29 MUST be sweac_rtd_latest(&water_rtd, now_ms), not a board
 * temperature/TMP102 or substituted nominal 25 C. Caller owns actual J29
 * identity and RTD provisioning. Every fault returns valid=false with zeroed
 * numbers; no downstream code should use values without checking valid. */
sweac_cond_result sweac_cond_evaluate(const sweac_cond_sample *sample,
    const sweac_rtd_result *water_j29,
    const sweac_cond_calibration *calibration, uint32_t now_ms);

#endif
