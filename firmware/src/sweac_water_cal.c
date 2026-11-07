#include "sweac_water_cal.h"
#include <float.h>
#include <math.h>
#include <string.h>

static uint16_t le16(const uint8_t *p) {
    return (uint16_t)((uint16_t)p[0]|((uint16_t)p[1]<<8));
}
static uint32_t le32(const uint8_t *p) {
    uint32_t n=0;
    for (unsigned k=0;k<4;k++) n|=(uint32_t)p[k]<<(8u*k);
    return n;
}
static uint64_t le64(const uint8_t *p) {
    uint64_t n=0;
    for (unsigned k=0;k<8;k++) n|=(uint64_t)p[k]<<(8u*k);
    return n;
}
static double binary64(const uint8_t *p) {
    uint64_t bits=le64(p);
    double n=0;
    memcpy(&n,&bits,sizeof(n));
    return n;
}
static void wipe(uint8_t *p,size_t size) {
    volatile uint8_t *v=(volatile uint8_t *)p;
    while (size--) *v++=0;
}

bool sweac_water_cal_load(sweac_water_cal_view *out,
    const sweac_water_cal_trust *t,
    uint64_t expected_board_id,uint64_t expected_probe_id,
    uint32_t expected_solution_id) {
    if (!out) return false;
    memset(out,0,sizeof(*out));
#if DBL_MANT_DIG != 53 || DBL_MAX_EXP != 1024
    return false; /* canonical wire encoding requires IEEE-754 binary64 */
#else
    if (sizeof(double)!=8u || !t || !t->read_record || !t->verify_signature ||
        !t->read_generation_floor || !t->commit_generation_floor ||
        !expected_board_id || !expected_probe_id || !expected_solution_id)
        return false;
    uint8_t bytes[SWEAC_WATER_CAL_BYTES]={0};
    bool ok=false;
    if (!t->read_record(t->ctx,bytes)) goto done;
    if (memcmp(bytes,"SWC1",4)!=0 ||
        le16(bytes+4)!=SWEAC_WATER_CAL_SCHEMA ||
        le16(bytes+6)!=SWEAC_WATER_CAL_BYTES ||
        !le32(bytes+8) || le64(bytes+12)!=expected_board_id ||
        le64(bytes+20)!=expected_probe_id || !le32(bytes+28) ||
        le32(bytes+32)!=expected_solution_id)
        goto done;
    static const uint8_t domain[]=SWEAC_WATER_CAL_DOMAIN;
    if (!t->verify_signature(t->ctx,domain,sizeof(domain)-1u,
                             bytes,SWEAC_WATER_CAL_BODY_BYTES,
                             bytes+SWEAC_WATER_CAL_BODY_BYTES)) goto done;
    uint32_t floor=0;
    if (!t->read_generation_floor(t->ctx,&floor) || le32(bytes+8)<floor)
        goto done;
    sweac_water_cal_view view={0};
    view.generation=le32(bytes+8);
    view.board_id=le64(bytes+12);
    view.probe_id=le64(bytes+20);
    view.calibration_id=le32(bytes+28);
    view.solution_id=le32(bytes+32);
    view.rtd.ref_ohm=binary64(bytes+36);
    view.rtd.lead_ohm=binary64(bytes+44);
    view.rtd.electrical_offset_ohm=binary64(bytes+52);
    view.rtd.electrical_gain=binary64(bytes+60);
    view.conductivity.cell_k_per_cm=binary64(bytes+68);
    view.conductivity.offset_us_cm=binary64(bytes+76);
    view.conductivity.gain=binary64(bytes+84);
    view.conductivity.alpha_per_c=binary64(bytes+92);
    if (!isfinite(view.rtd.ref_ohm) ||
        view.rtd.ref_ohm<3800.0 || view.rtd.ref_ohm>4250.0 ||
        !isfinite(view.rtd.lead_ohm) ||
        view.rtd.lead_ohm<0.0 || view.rtd.lead_ohm>20.0 ||
        !isfinite(view.rtd.electrical_offset_ohm) ||
        fabs(view.rtd.electrical_offset_ohm)>100.0 ||
        !isfinite(view.rtd.electrical_gain) ||
        view.rtd.electrical_gain<0.5 || view.rtd.electrical_gain>1.5 ||
        !isfinite(view.conductivity.cell_k_per_cm) ||
        view.conductivity.cell_k_per_cm<0.1 ||
        view.conductivity.cell_k_per_cm>10.0 ||
        !isfinite(view.conductivity.offset_us_cm) ||
        fabs(view.conductivity.offset_us_cm)>500.0 ||
        !isfinite(view.conductivity.gain) ||
        view.conductivity.gain<0.5 || view.conductivity.gain>2.0 ||
        !isfinite(view.conductivity.alpha_per_c) ||
        view.conductivity.alpha_per_c<0.001 ||
        view.conductivity.alpha_per_c>0.035) goto done;
    if (view.generation>floor &&
        !t->commit_generation_floor(t->ctx,view.generation)) goto done;
    view.rtd.gain=1u; /* actual AD7124 J29 AIN10 near ground */
    view.rtd.bipolar=false;
    view.rtd.calibrated=false; /* only ADC startup can establish this */
    view.rtd.metrology_verified=true;
    view.conductivity.calibration_id=view.calibration_id;
    view.conductivity.provisioned=true;
    view.valid=true;
    *out=view;
    ok=true;
done:
    wipe(bytes,sizeof(bytes));
    return ok;
#endif
}

bool sweac_water_cal_get_rtd(const sweac_water_cal_view *view,
    sweac_rtd_conversion *out) {
    if (!out) return false;
    memset(out,0,sizeof(*out));
    if (!view || !view->valid) return false;
    *out=view->rtd;
    return true;
}
bool sweac_water_cal_get_conductivity(const sweac_water_cal_view *view,
    sweac_cond_calibration *out) {
    if (!out) return false;
    memset(out,0,sizeof(*out));
    if (!view || !view->valid) return false;
    *out=view->conductivity;
    return true;
}
