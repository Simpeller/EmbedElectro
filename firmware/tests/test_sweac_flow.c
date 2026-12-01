#include <assert.h>
#include "sweac_flow.h"

int main(void)
{
    sweac_flow flow = {0};
    for (unsigned i = 0; i < SWEAC_FLOW_CHANNELS; ++i) {
        assert(!sweac_flow_sample(&flow, i, 0, true).valid);
        assert(sweac_flow_configure(&flow, i,
               (sweac_flow_config){i+1, 100*(i+1), 100, 2000}));
        sweac_flow_edge(&flow, i, UINT32_MAX-499);
        sweac_flow_edge(&flow, i, UINT32_MAX-450); /* reject bounce */
    }
    sweac_flow_edge(&flow, 0, 500);  /* 1000 us, wraps */
    sweac_flow_edge(&flow, 1, 0);    /* 500 us */
    sweac_flow_edge(&flow, 2, 1000); /* 1500 us */
    const uint32_t rates[] = {600000, 600000, 133333};
    for (unsigned i = 0; i < SWEAC_FLOW_CHANNELS; ++i) {
        sweac_flow_reading r = sweac_flow_sample(&flow, i, 1100, true);
        assert(r.valid && r.count == 2 && r.calibration_id == i+1);
        assert(r.millilitres_per_minute == rates[i]);
    }
    assert(!sweac_flow_sample(&flow, 1, 1100, false).valid);
    assert(!sweac_flow_sample(&flow, 1, 1101, true).valid);
    assert(!sweac_flow_sample(&flow, 0, 2500, true).valid);
    sweac_flow_edge(&flow, 0, 2501);
    assert(!sweac_flow_sample(&flow, 0, 2501, true).valid);
    sweac_flow_edge(&flow, 0, 2601);
    assert(sweac_flow_sample(&flow, 0, 2601, true).valid);
    assert(!sweac_flow_configure(&flow, 2, (sweac_flow_config){0}));
    assert(!sweac_flow_sample(&flow, 2, 1100, true).valid);
    assert(!sweac_flow_sample(&flow, 3, 0, true).valid);
}