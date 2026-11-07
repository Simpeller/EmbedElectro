#include "sweac_inputs.h"
#include <string.h>

void sweac_inputs_init(sweac_inputs *s) { if (s) memset(s,0,sizeof(*s)); }
void sweac_inputs_flow_rising(sweac_inputs *s,uint32_t now_ms) {
    if (!s) return;
    /* A 2-ms minimum interval rejects chatter. Configure PA4 EXTI only on
     * rising edges and qualify external pulse-width and ISR worst latency. */
    if (s->seen_edge && (uint32_t)(now_ms-s->last_edge_ms)<2u) return;
    s->last_edge_ms=now_ms;
    s->seen_edge=true;
    if (s->pulses!=UINT32_MAX) ++s->pulses;
}
void sweac_inputs_sample(sweac_inputs *s,uint32_t now_ms,
                         bool leak_nc_closed,bool level_nc_closed) {
    if (!s) return;
    /* LOW faults immediately; HIGH must be stable for 10 ms before
     * clearing a fault. A closed/shorted NC cable is NOT diagnosed. */
    if (!leak_nc_closed) { s->leak_closed=false; s->leak_high_pending=false; }
    else {
        if (!s->leak_high_pending) s->leak_high_since_ms=now_ms;
        s->leak_high_pending=true;
        if ((uint32_t)(now_ms-s->leak_high_since_ms)>=10u) s->leak_closed=true;
    }
    if (!level_nc_closed) { s->level_closed=false; s->level_high_pending=false; }
    else {
        if (!s->level_high_pending) s->level_high_since_ms=now_ms;
        s->level_high_pending=true;
        if ((uint32_t)(now_ms-s->level_high_since_ms)>=10u) s->level_closed=true;
    }
    s->last_sample_ms=now_ms;
    s->sampled=true;
}
sweac_input_status sweac_inputs_status(sweac_inputs *s,uint32_t now_ms,
                                       bool expected_flow) {
    sweac_input_status out={0};
    if (!s) return out;
    out.samples_fresh=s->sampled && (uint32_t)(now_ms-s->last_sample_ms)<=50u;
    out.leak_safe=out.samples_fresh && s->leak_closed;
    out.level_safe=out.samples_fresh && s->level_closed;
    if (expected_flow && !s->flow_required) {
        s->flow_required_since_ms=now_ms;
        s->flow_required=true;
    } else if (!expected_flow) s->flow_required=false;
    out.flow_present=!expected_flow ||
        (uint32_t)(now_ms-s->flow_required_since_ms)<=5000u ||
        (s->seen_edge && (uint32_t)(now_ms-s->last_edge_ms)<=5000u);
    /* ISR may increment pulses between reads: one aligned 32-bit load is
     * atomic on G474; status is advisory, never a pulse-consumption reset. */
    out.pulses=s->pulses;
    return out;
}
