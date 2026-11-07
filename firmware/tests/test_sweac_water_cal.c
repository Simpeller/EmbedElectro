#include "sweac_water_cal.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

/* Synthetic in-memory fixture. This verifier checks exact known bytes, NOT a
 * cryptographic signature: NEVER use this callback in production firmware. */
typedef struct {
    uint8_t record[SWEAC_WATER_CAL_BYTES];
    uint8_t authorized_body[SWEAC_WATER_CAL_BODY_BYTES];
    uint32_t floor;
    bool key_available, storage_ok, floor_ok, commit_ok;
    unsigned commits;
} fixture;
static void u32(uint8_t *p,uint32_t n) {
    for (unsigned j=0;j<4;j++)p[j]=(uint8_t)(n>>(8u*j));
}
static void u64(uint8_t *p,uint64_t n) {
    for (unsigned j=0;j<8;j++)p[j]=(uint8_t)(n>>(8u*j));
}
static void binary64(uint8_t *p,double n) {
    uint64_t bits=0;memcpy(&bits,&n,sizeof(bits));u64(p,bits);
}
static void authorize(fixture *f) {
    memcpy(f->authorized_body,f->record,SWEAC_WATER_CAL_BODY_BYTES);
}
static fixture initial(void) {
    fixture f={0};
    memcpy(f.record,"SWC1",4);
    f.record[4]=1;f.record[6]=SWEAC_WATER_CAL_BYTES;
    u32(f.record+8,7);
    u64(f.record+12,123u);u64(f.record+20,456u);
    u32(f.record+28,89);u32(f.record+32,33);
    binary64(f.record+36,4020.0);binary64(f.record+44,2.0);
    binary64(f.record+52,1.5);binary64(f.record+60,1.01);
    binary64(f.record+68,1.0);binary64(f.record+76,12.0);
    binary64(f.record+84,1.02);binary64(f.record+92,0.02);
    memset(f.record+SWEAC_WATER_CAL_BODY_BYTES,0xa5,SWEAC_WATER_CAL_SIG_BYTES);
    f.key_available=true;f.storage_ok=true;f.floor_ok=true;f.commit_ok=true;
    authorize(&f);
    return f;
}
static bool read_record(void *ctx,uint8_t out[SWEAC_WATER_CAL_BYTES]) {
    fixture *f=ctx;
    if (!f->storage_ok)return false;
    memcpy(out,f->record,SWEAC_WATER_CAL_BYTES);
    return true;
}
static bool verify(void *ctx,const uint8_t *domain,size_t dn,
    const uint8_t *body,size_t bn,const uint8_t sig[SWEAC_WATER_CAL_SIG_BYTES]) {
    fixture *f=ctx;
    if (!f->key_available || dn!=strlen(SWEAC_WATER_CAL_DOMAIN) ||
        memcmp(domain,SWEAC_WATER_CAL_DOMAIN,dn) ||
        bn!=SWEAC_WATER_CAL_BODY_BYTES ||
        memcmp(body,f->authorized_body,bn))return false;
    for (unsigned j=0;j<SWEAC_WATER_CAL_SIG_BYTES;j++)
        if (sig[j]!=0xa5) return false;
    return true;
}
static bool get_floor(void *ctx,uint32_t *floor) {
    fixture *f=ctx;
    if (!f->floor_ok)return false;
    *floor=f->floor;return true;
}
static bool commit(void *ctx,uint32_t generation) {
    fixture *f=ctx;
    if (!f->commit_ok || generation<f->floor)return false;
    f->commits++;f->floor=generation;return true;
}
static sweac_water_cal_trust callbacks(fixture *f) {
    sweac_water_cal_trust t={.ctx=f,.read_record=read_record,
        .verify_signature=verify,.read_generation_floor=get_floor,
        .commit_generation_floor=commit};return t;
}
static bool load(fixture *f,sweac_water_cal_view *v) {
    sweac_water_cal_trust t=callbacks(f);
    return sweac_water_cal_load(v,&t,123,456,33);
}
static void rejected(fixture *f) {
    sweac_water_cal_view v={.valid=true,.calibration_id=999};
    assert(!load(f,&v) && !v.valid && !v.calibration_id &&
           !v.rtd.metrology_verified && !v.conductivity.provisioned);
}
int main(void) {
    fixture f=initial();sweac_water_cal_view v={0};
    sweac_rtd_conversion rtd={0};sweac_cond_calibration cond={0};
    assert(!sweac_water_cal_get_rtd(&v,&rtd));
    assert(!sweac_water_cal_get_conductivity(&v,&cond));
    assert(load(&f,&v) && v.valid && f.floor==7 && f.commits==1);
    assert(v.board_id==123 && v.probe_id==456 && v.solution_id==33);
    assert(sweac_water_cal_get_rtd(&v,&rtd) &&
        rtd.metrology_verified && !rtd.calibrated && rtd.gain==1 &&
        !rtd.bipolar && fabs(rtd.lead_ohm-2.0)<1e-12);
    assert(sweac_water_cal_get_conductivity(&v,&cond) &&
        cond.provisioned && cond.calibration_id==89 &&
        fabs(cond.alpha_per_c-0.02)<1e-12);
    assert(load(&f,&v) && f.commits==1); /* same signed record, no floor change */
    f.record[84]^=1u;rejected(&f); /* body tampering, original signed bytes */
    f=initial();f.record[163]^=1u;rejected(&f); /* signature tampering */
    f=initial();f.key_available=false;rejected(&f); /* no trusted key */
    f=initial();f.floor=8;rejected(&f); /* anti-rollback */
    f=initial();f.floor_ok=false;rejected(&f);
    f=initial();f.commit_ok=false;rejected(&f);
    f=initial();f.storage_ok=false;rejected(&f);
    f=initial();f.record[4]=2;authorize(&f);rejected(&f); /* future schema */
    f=initial();u32(f.record+28,0);authorize(&f);rejected(&f); /* no cal ID */
    f=initial();binary64(f.record+92,NAN);authorize(&f);rejected(&f);
    f=initial();binary64(f.record+36,0);authorize(&f);rejected(&f);
    f=initial();binary64(f.record+68,INFINITY);authorize(&f);rejected(&f);
    f=initial();binary64(f.record+44,50.0);authorize(&f);rejected(&f);
    f=initial();binary64(f.record+84,-1.0);authorize(&f);rejected(&f);
    f=initial();u64(f.record+12,999);authorize(&f);rejected(&f);
    f=initial();u64(f.record+20,999);authorize(&f);rejected(&f);
    f=initial();u32(f.record+32,999);authorize(&f);rejected(&f);
    f=initial();
    sweac_water_cal_trust trust=callbacks(&f);
    assert(!sweac_water_cal_load(&v,&trust,0,456,33));
    assert(!sweac_water_cal_load(&v,&trust,123,999,33));
    assert(!sweac_water_cal_load(&v,&trust,123,456,999));
    trust.verify_signature=NULL;
    assert(!sweac_water_cal_load(&v,&trust,123,456,33));
    assert(!sweac_water_cal_load(&v,NULL,123,456,33));
    puts("signed water calibration contract tests passed (test-only verifier)");
    return 0;
}
