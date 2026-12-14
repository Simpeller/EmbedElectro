#include "sweac_cm4_link.h"
#include <assert.h>

int main(void) {
    sweac_aux_trigger_bank bank = {0};
    sweac_aux_trigger_event events[SWEAC_AUX_INPUT_COUNT];
    sweac_aux_trigger_config cfg = {
        .debounce_ms = 10,
        .edges = SWEAC_AUX_EDGE_RISING | SWEAC_AUX_EDGE_FALLING,
        .destinations = SWEAC_AUX_TO_CAMERA | SWEAC_AUX_TO_CM4,
        .active_low = true,
    };
    assert(!sweac_aux_trigger_configure(&bank, 0, cfg));
    assert(!sweac_aux_trigger_configure(&bank, 7, cfg));
    for (uint8_t port = 1; port <= SWEAC_AUX_INPUT_COUNT; ++port)
        assert(sweac_aux_trigger_configure(&bank, port, cfg));
    assert(sweac_aux_trigger_sample(&bank, 0x3f, 0x3f, 100, events) == 0);
    assert(sweac_aux_trigger_sample(&bank, 0, 0x3f, 101, events) == 0);
    assert(sweac_aux_trigger_sample(&bank, 0x3f, 0x3f, 105, events) == 0);
    assert(sweac_aux_trigger_sample(&bank, 0, 0x3f, 106, events) == 0);
    assert(sweac_aux_trigger_sample(&bank, 0, 0x3f, 115, events) == 0);
    assert(sweac_aux_trigger_sample(&bank, 0, 0x3f, 116, events) == 6);

    for (uint8_t i = 0; i < SWEAC_AUX_INPUT_COUNT; ++i) {
        assert(events[i].port == i + 1u && events[i].event_id == i + 1u);
        assert(events[i].timestamp_ms == 106 && events[i].edge == SWEAC_AUX_EDGE_RISING);
        uint8_t wire[SWEAC_CM4_AUX_EVENT_WIRE_BYTES];
        assert(sweac_cm4_encode_aux_event(wire, sizeof wire, i, &events[i]) == sizeof wire);
        sweac_cm4_link link;
        sweac_cm4_link_init(&link);
        for (size_t j = 0; j < sizeof wire; ++j)
            sweac_cm4_link_rx(&link, wire[j], 117);
        assert(link.telemetry_valid && link.telemetry_length == SWEAC_CM4_AUX_EVENT_PAYLOAD);
        assert(link.telemetry[0] == 'E' && link.telemetry[2] == i + 1u);
    }

    assert(sweac_aux_trigger_sample(&bank, 0x3f, 0x3d, 117, events) == 0);
    assert(sweac_aux_trigger_sample(&bank, 0x3f, 0x3f, 127, events) == 5);
    assert(events[0].edge == SWEAC_AUX_EDGE_FALLING && events[1].port == 3);
    return 0;
}
