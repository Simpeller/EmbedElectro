#ifndef SWEAC_INPUTS_H
#define SWEAC_INPUTS_H
#include <stdbool.h>
#include <stdint.h>
/* Draft 3.3V-only digital inputs, NOT a qualified cable-fault receiver.
 * PA4 = flow rising EXTI, PA5 = leak NC loop, PC1 = level NC loop.
 * LOW or unsampled leak/level = fault. A short across a NC loop is NOT detected.
 * min_edge_ms=2 permits <=500 rising pulses/s subject to ISR latency and
 * verified field pulse width; sensor maximum and pulses/litre remain unknown. */
typedef struct {
    volatile uint32_t pulses;
    volatile uint32_t last_edge_ms;
    volatile bool seen_edge;
    uint32_t last_sample_ms;
    uint32_t flow_required_since_ms;
    uint32_t leak_high_since_ms, level_high_since_ms;
    bool sampled, leak_closed, level_closed, flow_required;
    bool leak_high_pending, level_high_pending;
} sweac_inputs;
typedef struct {
    uint32_t pulses;
    bool samples_fresh, leak_safe, level_safe, flow_present;
} sweac_input_status;
void sweac_inputs_init(sweac_inputs *s);
/* Invoke in PA4 rising-edge IRQ; timestamps are the 32-bit monotonic HAL tick. */
void sweac_inputs_flow_rising(sweac_inputs *s, uint32_t now_ms);
/* Invoke after reading PA5 and PC1 as GPIO inputs, at least once / 50 ms. */
void sweac_inputs_sample(sweac_inputs *s, uint32_t now_ms,
                         bool leak_nc_closed, bool level_nc_closed);
/* When expected_flow=true, allow 5 s start-up; thereafter require a pulse
 * within 5 s. Never use flow-present alone as a pumping permission. */
sweac_input_status sweac_inputs_status(sweac_inputs *s, uint32_t now_ms,
                                       bool expected_flow);
#endif
