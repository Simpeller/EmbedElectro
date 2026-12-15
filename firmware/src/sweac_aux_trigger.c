#include "sweac_aux_trigger.h"

bool sweac_aux_trigger_configure(sweac_aux_trigger_bank *bank, uint8_t port,
                                 sweac_aux_trigger_config config) {
    if (!bank || !port || port > SWEAC_AUX_INPUT_COUNT ||
        (config.edges & ~(SWEAC_AUX_EDGE_RISING | SWEAC_AUX_EDGE_FALLING)) ||
        (config.destinations & ~(SWEAC_AUX_TO_CAMERA | SWEAC_AUX_TO_OUTPUT | SWEAC_AUX_TO_CM4)) ||
        (config.destinations && !config.edges))
        return false;
    bank->input[port - 1u] = (sweac_aux_trigger_input){.config = config};
    return true;
}

uint8_t sweac_aux_trigger_sample(sweac_aux_trigger_bank *bank, uint8_t levels,
                                 uint8_t valid, uint64_t now_ms,
                                 sweac_aux_trigger_event events[SWEAC_AUX_INPUT_COUNT]) {
    if (!bank || !events || (bank->sampled && now_ms < bank->last_sample_ms))
        return 0;
    bank->sampled = true;
    bank->last_sample_ms = now_ms;
    uint8_t count = 0;
    for (uint8_t i = 0; i < SWEAC_AUX_INPUT_COUNT; ++i) {
        sweac_aux_trigger_input *input = &bank->input[i];
        const uint8_t bit = (uint8_t)(1u << i);
        if (!(valid & bit)) {
            input->initialized = false;
            continue;
        }
        const bool active = ((levels & bit) != 0u) != input->config.active_low;
        if (!input->initialized) {
            input->initialized = true;
            input->stable = active;
            input->candidate = active;
            input->candidate_since = now_ms;
            continue;
        }
        if (input->candidate != active) {
            input->candidate = active;
            input->candidate_since = now_ms;
        }
        if (input->stable == active || now_ms - input->candidate_since < input->config.debounce_ms)
            continue;
        input->stable = active;
        const uint8_t edge = active ? SWEAC_AUX_EDGE_RISING : SWEAC_AUX_EDGE_FALLING;
        if (!(input->config.edges & edge) || !input->config.destinations)
            continue;
        events[count++] = (sweac_aux_trigger_event){
            .event_id = ++bank->last_event_id,
            .timestamp_ms = input->candidate_since,
            .port = i + 1u,
            .edge = edge,
            .destinations = input->config.destinations,
        };
    }
    return count;
}
