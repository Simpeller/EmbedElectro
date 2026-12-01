#include "sweac_cm4_link.h"
#include <assert.h>

int main(void) {
    sweac_cm4_link link;
    sweac_cm4_link_init(&link);
    uint8_t wire[SWEAC_CM4_ACQUISITION_WIRE_BYTES];
    sweac_cm4_acquisition s={.sensor_id=4,.acquisition_id=UINT64_C(0x0102030405060708),
        .timestamp_ms=UINT64_C(0x100000021),.raw=0x4321,.calibration_id=17,
        .value_milli=-2,.flags=0x100,.valid=true};
    assert(!sweac_cm4_encode_acquisition(wire,sizeof wire-1,12,&s));
    assert(sweac_cm4_encode_acquisition(wire,sizeof wire,12,&s)==sizeof wire);
    for (size_t i=0;i<sizeof wire;++i) sweac_cm4_link_rx(&link,wire[i],2);
    assert(link.telemetry_valid && link.telemetry_sequence==12);
    const uint8_t *p=link.telemetry;
    assert(p[0]=='A' && p[1]==1 && p[2]==4 && p[3]==1 && p[5]==1);
    assert(p[6]==8 && p[13]==1 && p[14]==0x21 && p[18]==1);
    assert(p[22]==0x21 && p[23]==0x43 && p[26]==17);
    assert(p[30]==0xfe && p[33]==0xff);
    s.calibration_id=0;
    assert(sweac_cm4_encode_acquisition(wire,sizeof wire,13,&s)==sizeof wire);
    for (size_t i=0;i<sizeof wire;++i) sweac_cm4_link_rx(&link,wire[i],3);
    assert(link.telemetry_sequence==13 && p[3]==0 && p[30]==0 && p[33]==0);
    return 0;
}