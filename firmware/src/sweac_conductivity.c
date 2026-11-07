#include "sweac_conductivity.h"
#include <math.h>

static sweac_cond_result failed(sweac_cond_fault fault) {
    sweac_cond_result result={0};
    result.fault=fault;
    return result;
}

sweac_cond_result sweac_cond_evaluate(const sweac_cond_sample *s,
    const sweac_rtd_result *water_j29,
    const sweac_cond_calibration *c, uint32_t now_ms) {
    if (!c || !c->provisioned || !c->calibration_id)
        return failed(SWEAC_COND_UNPROVISIONED);
    if (!isfinite(c->cell_k_per_cm) || c->cell_k_per_cm<0.1 ||
        c->cell_k_per_cm>10.0 || !isfinite(c->offset_us_cm) ||
        fabs(c->offset_us_cm)>500.0 || !isfinite(c->gain) ||
        c->gain<0.5 || c->gain>2.0 || !isfinite(c->alpha_per_c) ||
        c->alpha_per_c<0.001 || c->alpha_per_c>0.035)
        return failed(SWEAC_COND_CONFIG_FAULT);
    if (!s || !s->acquisition_ok || !s->excitation_ok)
        return failed(SWEAC_COND_ACQUISITION_FAULT);
    if (s->saturated) return failed(SWEAC_COND_SATURATED);
    if ((uint32_t)(now_ms-s->sampled_ms)>SWEAC_COND_SAMPLE_MAX_AGE_MS)
        return failed(SWEAC_COND_STALE);
    if (!water_j29 || !water_j29->valid || water_j29->fault!=SWEAC_RTD_OK ||
        !isfinite(water_j29->celsius) || water_j29->celsius<0.0 ||
        water_j29->celsius>100.0)
        return failed(SWEAC_COND_TEMP_FAULT);
    if ((uint32_t)(now_ms-water_j29->sampled_ms)>SWEAC_RTD_SAMPLE_MAX_AGE_MS ||
        ((uint32_t)(s->sampled_ms-water_j29->sampled_ms)>
             SWEAC_COND_RTD_MAX_SKEW_MS &&
         (uint32_t)(water_j29->sampled_ms-s->sampled_ms)>
             SWEAC_COND_RTD_MAX_SKEW_MS))
        return failed(SWEAC_COND_STALE);
    if (!s->phase_coherent || !isfinite(s->voltage_cos_v) ||
        !isfinite(s->voltage_sin_v) || !isfinite(s->current_cos_a) ||
        !isfinite(s->current_sin_a) || !isfinite(s->excitation_hz) ||
        fabs(s->excitation_hz-SWEAC_COND_EXCITATION_HZ)>10.0)
        return failed(SWEAC_COND_INCOHERENT);

    double v=hypot(s->voltage_cos_v,s->voltage_sin_v);
    double i=hypot(s->current_cos_a,s->current_sin_a);
    if (!isfinite(v) || !isfinite(i) || v>1.0 || i>0.005)
        return failed(SWEAC_COND_OUT_OF_RANGE);
    if (v<0.02 && i>=0.0000001) return failed(SWEAC_COND_SHORT);
    if (v>=0.02 && i<0.0000001) return failed(SWEAC_COND_OPEN);
    /* Neither voltage nor current was observed: this is not evidence of an
     * open cell, and could be a failed excitation or acquisition chain. */
    if (v<0.02) return failed(SWEAC_COND_ACQUISITION_FAULT);

    /* Re(I / V): rotate current by -arg(V); a capacitive or inverted
     * quadrature signal must never masquerade as a resistive water sample. */
    double in_phase=(s->current_cos_a*s->voltage_cos_v+
                     s->current_sin_a*s->voltage_sin_v)/v;
    double quadrature=(s->current_sin_a*s->voltage_cos_v-
                       s->current_cos_a*s->voltage_sin_v)/v;
    if (!(in_phase>0.0) || fabs(quadrature)>0.1*in_phase)
        return failed(SWEAC_COND_INCOHERENT);
    double raw_us_cm=(in_phase/v)*c->cell_k_per_cm*1000000.0;
    double corrected=(raw_us_cm-c->offset_us_cm)*c->gain;
    double coefficient=1.0+c->alpha_per_c*(water_j29->celsius-25.0);
    double at_25=corrected/coefficient;
    if (!isfinite(corrected) || !isfinite(at_25) || corrected<10.0 ||
        corrected>5000.0 || at_25<10.0 || at_25>5000.0 ||
        !(coefficient>0.0))
        return failed(SWEAC_COND_OUT_OF_RANGE);
    sweac_cond_result result={0};
    result.valid=true;
    result.fault=SWEAC_COND_OK;
    result.calibration_id=c->calibration_id;
    result.sampled_ms=s->sampled_ms;
    result.temperature_c=water_j29->celsius;
    result.conductivity_us_cm=corrected;
    result.conductivity_25_us_cm=at_25;
    return result;
}
