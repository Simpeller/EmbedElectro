#include "sweac_optical.h"
#include <assert.h>
#include <stdio.h>
int main(void) {
    sweac_optical_config c={.min_reference_delta=100,.saturation_threshold=0xFFFF00,
      .max_age_ms=20,.max_triplet_span_ms=15,.calibration_id=17,
      .gain_id=2,.integration_us=4000};
    sweac_optical_reading d={1000,9,100,true,true};
    sweac_optical_reading r={11000,9,105,true,false};
    sweac_optical_reading s={6000,9,108,true,false};
    sweac_optical_frame f;
    assert(sweac_optical_evaluate(&c,d,r,s,109,&f) && f.valid);
    assert(f.sample_delta==5000 && f.reference_delta==10000 && f.calibration_id==17);
    r.counts=1050;
    assert(!sweac_optical_evaluate(&c,d,r,s,109,&f));
    assert((f.flags&SWEAC_OPTICAL_LOW_REFERENCE) && !f.valid);
    r.counts=11000;s.counts=SWEAC_OPTICAL_ADC_MAX;
    assert(!sweac_optical_evaluate(&c,d,r,s,109,&f) && (f.flags&SWEAC_OPTICAL_SATURATION));
    s.counts=6000;s.connected=false;
    assert(!sweac_optical_evaluate(&c,d,r,s,109,&f) && (f.flags&SWEAC_OPTICAL_DISCONNECT));
    s.connected=true;s.sequence=8;
    assert(!sweac_optical_evaluate(&c,d,r,s,109,&f) && (f.flags&SWEAC_OPTICAL_SEQUENCE));
    s.sequence=9;d.source_off=false;
    assert(!sweac_optical_evaluate(&c,d,r,s,109,&f) && (f.flags&SWEAC_OPTICAL_SEQUENCE));
    d.source_off=true;s.timestamp_ms=108;
    assert(!sweac_optical_evaluate(&c,d,r,s,130,&f) && (f.flags&SWEAC_OPTICAL_STALE));
    s.timestamp_ms=108;s.counts=900;
    assert(!sweac_optical_evaluate(&c,d,r,s,109,&f) && (f.flags&SWEAC_OPTICAL_INVALID));
    assert(!sweac_optical_evaluate(&c,d,r,s,109,0));
    puts("optical portable validation tests passed; no hardware acquisition exercised");
    return 0;
}
