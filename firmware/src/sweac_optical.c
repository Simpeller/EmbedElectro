#include "sweac_optical.h"
#include <string.h>

bool sweac_optical_evaluate(const sweac_optical_config *cfg,
                            sweac_optical_reading dark,
                            sweac_optical_reading reference,
                            sweac_optical_reading sample,
                            uint64_t now_ms, sweac_optical_frame *out) {
    if (!out) return false;
    memset(out, 0, sizeof(*out));
    out->dark=dark;
    out->reference=reference;
    out->sample=sample;
    out->timestamp_ms=sample.timestamp_ms;
    out->sequence=sample.sequence;
    if (!cfg || !cfg->min_reference_delta || !cfg->saturation_threshold ||
        cfg->saturation_threshold>SWEAC_OPTICAL_ADC_MAX || !cfg->max_age_ms ||
        !cfg->max_triplet_span_ms || !cfg->integration_us || !cfg->calibration_id) {
        out->flags=SWEAC_OPTICAL_INVALID;
        return false;
    }
    out->calibration_id=cfg->calibration_id;
    out->gain_id=cfg->gain_id;
    out->integration_us=cfg->integration_us;
    if (!dark.connected || !reference.connected || !sample.connected)
        out->flags |= SWEAC_OPTICAL_DISCONNECT;
    if (dark.counts>=cfg->saturation_threshold ||
        reference.counts>=cfg->saturation_threshold ||
        sample.counts>=cfg->saturation_threshold ||
        dark.counts>SWEAC_OPTICAL_ADC_MAX ||
        reference.counts>SWEAC_OPTICAL_ADC_MAX ||
        sample.counts>SWEAC_OPTICAL_ADC_MAX)
        out->flags |= SWEAC_OPTICAL_SATURATION;
    if (!dark.source_off || reference.source_off || sample.source_off ||
        !dark.sequence || reference.sequence!=dark.sequence ||
        sample.sequence!=dark.sequence)
        out->flags |= SWEAC_OPTICAL_SEQUENCE;
    if (now_ms<sample.timestamp_ms || sample.timestamp_ms<reference.timestamp_ms ||
        reference.timestamp_ms<dark.timestamp_ms ||
        now_ms-sample.timestamp_ms>cfg->max_age_ms ||
        sample.timestamp_ms-dark.timestamp_ms>cfg->max_triplet_span_ms)
        out->flags |= SWEAC_OPTICAL_STALE;
    if (reference.counts<=dark.counts ||
        reference.counts-dark.counts<cfg->min_reference_delta)
        out->flags |= SWEAC_OPTICAL_LOW_REFERENCE;
    if (sample.counts<dark.counts) out->flags |= SWEAC_OPTICAL_INVALID;
    if (out->flags) return false;
    out->reference_delta=reference.counts-dark.counts;
    out->sample_delta=sample.counts-dark.counts;
    out->valid=true;
    return true;
}
