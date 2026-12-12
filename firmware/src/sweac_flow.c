#include "sweac_flow.h"

bool sweac_flow_configure(sweac_flow *flow, unsigned index, sweac_flow_config c)
{
    if (!flow || index >= SWEAC_FLOW_CHANNELS) return false;
    bool ok = c.calibration_id && c.pulses_per_litre && c.min_period_us &&
              c.stale_us > c.min_period_us && c.stale_us <= INT32_MAX;
    flow->channel[index] = (sweac_flow_channel){.config=c, .configured=ok};
    return ok;
}

void sweac_flow_edge(sweac_flow *flow, unsigned index, uint32_t now)
{
    if (!flow || index >= SWEAC_FLOW_CHANNELS) return;
    sweac_flow_channel *c = &flow->channel[index];
    if (!c->configured) return;
    uint32_t dt = now - c->last_us;
    if (c->seen && dt < c->config.min_period_us) return;
    c->have_period = c->seen && dt < c->config.stale_us;
    c->period_us = dt;
    c->last_us = now;
    c->seen = true;
    if (c->count != UINT64_MAX) ++c->count;
}

sweac_flow_reading sweac_flow_sample(sweac_flow *flow, unsigned index,
                                    uint32_t now, bool electrical_ok)
{
    sweac_flow_reading r = {0};
    if (!flow || index >= SWEAC_FLOW_CHANNELS) return r;
    sweac_flow_channel *c = &flow->channel[index];
    if (!c->configured) return r;
    r.calibration_id = c->config.calibration_id;
    r.count = c->count;
    if (!electrical_ok || now - c->last_us >= c->config.stale_us) {
        c->seen = c->have_period = false;
        return r;
    }
    if (!c->have_period) return r;
    r.millilitres_per_minute = UINT64_C(60000000000) /
                                ((uint64_t)c->period_us * c->config.pulses_per_litre);
    r.valid = true;
    return r;
}