#include "sweac_inputs.h"
#include <assert.h>
#include <stdio.h>
int main(void) {
    sweac_inputs s;sweac_inputs_init(&s);
    sweac_input_status r=sweac_inputs_status(&s,0,false);
    assert(!r.samples_fresh&&!r.leak_safe&&!r.level_safe);
    sweac_inputs_sample(&s,0,true,true);
    r=sweac_inputs_status(&s,0,false);
    assert(r.samples_fresh&&!r.leak_safe&&!r.level_safe);
    sweac_inputs_sample(&s,10,true,true);
    r=sweac_inputs_status(&s,10,false);
    assert(r.leak_safe&&r.level_safe);
    sweac_inputs_flow_rising(&s,10);
    sweac_inputs_flow_rising(&s,11); /* bounce rejected */
    sweac_inputs_flow_rising(&s,12);
    r=sweac_inputs_status(&s,12,true);
    assert(r.pulses==2&&r.flow_present);
    sweac_inputs_sample(&s,13,false,true);
    r=sweac_inputs_status(&s,13,true);
    assert(!r.leak_safe&&r.level_safe);
    sweac_inputs_sample(&s,24,true,true);
    assert(!sweac_inputs_status(&s,24,true).leak_safe);
    sweac_inputs_sample(&s,34,true,true);
    assert(sweac_inputs_status(&s,34,true).leak_safe);
    assert(!sweac_inputs_status(&s,85,true).samples_fresh);
    sweac_inputs_sample(&s,5014,true,true);
    assert(!sweac_inputs_status(&s,5014,true).flow_present);
    sweac_inputs_flow_rising(&s,5015);
    assert(sweac_inputs_status(&s,5015,true).flow_present);
    sweac_inputs_sample(&s,5016,true,false);
    r=sweac_inputs_status(&s,5016,true);
    assert(!r.level_safe&&r.leak_safe); /* PC1 level opens while PA5 leak remains closed. */
    sweac_inputs_sample(&s,5026,true,true);
    assert(!sweac_inputs_status(&s,5026,false).level_safe);
    sweac_inputs_sample(&s,5036,true,true);
    r=sweac_inputs_status(&s,5036,false);
    assert(r.level_safe&&r.leak_safe);
    sweac_inputs_sample(&s,5037,false,true);
    r=sweac_inputs_status(&s,5037,false);
    assert(!r.leak_safe&&r.level_safe); /* PA5 leak opens independently of PC1. */
    sweac_inputs_sample(&s,5047,true,true);
    assert(!sweac_inputs_status(&s,5047,false).leak_safe);
    sweac_inputs_sample(&s,5057,true,true);
    assert(sweac_inputs_status(&s,5057,false).leak_safe);
    sweac_inputs_sample(&s,5058,false,false);
    r=sweac_inputs_status(&s,5058,false);
    assert(!r.leak_safe&&!r.level_safe);
    assert(sweac_inputs_status(&s,10000,false).flow_present);
    puts("input acquisition / debounce / timeout host tests passed");
    return 0;
}
