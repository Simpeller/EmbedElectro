#include "sweac_rtd.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static sweac_rtd_conversion model(void) {
    /* Synthetic bench-standard fixture, NOT valid commissioning evidence. */
    sweac_rtd_conversion c={.ref_ohm=4020.0,.lead_ohm=0.0,
        .electrical_offset_ohm=0.0,.electrical_gain=1.0,.gain=1u,
        .bipolar=false,.calibrated=true,.metrology_verified=true};
    return c;
}
static uint32_t code_for(double ohms,unsigned gain,bool bipolar) {
    double ratio=ohms/4020.0*(double)gain;
    return (uint32_t)llround(bipolar ? 8388608.0*(1.0+ratio) :
                                             16777216.0*ratio);
}
static void conversion_tests(void) {
    sweac_rtd_conversion c=model();
    double fit_gain=0,fit_offset=0;
    /* Two known resistance standards at the terminals, no installed lead. */
    assert(sweac_rtd_fit_electronics(code_for(1012.0,1,false),1000.0,
        code_for(1385.055*1.01+2,1,false),1385.055,4020.0,
        &fit_gain,&fit_offset));
    assert(fabs(fit_gain-1.01)<0.00001 && fabs(fit_offset-2.0)<0.01);
    c.electrical_gain=fit_gain;c.electrical_offset_ohm=fit_offset;
    sweac_rtd_result corrected=sweac_rtd_decode(code_for(1012.0,1,false),
        0,0,100,100,c);
    assert(corrected.valid && fabs(corrected.celsius)<0.001);
    assert(!sweac_rtd_fit_electronics(code_for(1000,1,false),1000.0,
        code_for(1100,1,false),1100.0,4020.0,&fit_gain,&fit_offset));
    assert(!sweac_rtd_fit_electronics(0,1000.0,code_for(1385.055,1,false),
        1385.055,4020.0,&fit_gain,&fit_offset));
    c=model(); /* fitting a synthetic pair cannot qualify production data */
    uint32_t z=code_for(1000,1,false);
    sweac_rtd_result r=sweac_rtd_decode(z,0,0,100,100,c);
    assert(r.valid && r.fault==SWEAC_RTD_OK && fabs(r.celsius)<0.001);
    uint32_t top=code_for(1385.055,1,false);
    r=sweac_rtd_decode(top,0,0,100,100,c);
    assert(r.valid && fabs(r.celsius-100.0)<0.001);
    r=sweac_rtd_decode(code_for(1005,1,false),0,0,100,100,c);
    assert(r.valid && r.celsius>1.27 && r.celsius<1.29); /* 5ohm leads bias temp */
    c.lead_ohm=5.0;
    r=sweac_rtd_decode(code_for(1005,1,false),0,0,100,100,c);
    assert(r.valid && fabs(r.celsius)<0.001);
    c=model();c.electrical_offset_ohm=2;c.electrical_gain=1.01;
    r=sweac_rtd_decode(code_for(1012,1,false),0,0,100,100,c);
    assert(r.valid && fabs(r.celsius)<0.001); /* 2ohm offset, 1% gain */
    c=model();
    c.metrology_verified=false;
    r=sweac_rtd_decode(z,0,0,100,100,c);
    assert(!r.valid && r.fault==SWEAC_RTD_UNQUALIFIED);
    c=model();c.calibrated=false;
    assert(sweac_rtd_decode(z,0,0,100,100,c).fault==SWEAC_RTD_CAL_FAULT);
    c=model();
    assert(sweac_rtd_decode(z,0,0,100,601,c).fault==SWEAC_RTD_STALE);
    assert(sweac_rtd_decode(z,0x80u,0,100,100,c).fault==SWEAC_RTD_ADC_FAULT);
    assert(sweac_rtd_decode(z,0x10u,0,100,100,c).fault==SWEAC_RTD_ADC_FAULT);
    assert(sweac_rtd_decode(z,1u,0,100,100,c).fault==SWEAC_RTD_ADC_FAULT);
    assert(sweac_rtd_decode(z,0,1u<<11,100,100,c).fault==SWEAC_RTD_ADC_FAULT);
    assert(sweac_rtd_decode(0,0,0,100,100,c).fault==SWEAC_RTD_INVALID_CODE);
    assert(sweac_rtd_decode(0xffffffu,0,0,100,100,c).fault==SWEAC_RTD_OPEN);
    assert(sweac_rtd_decode(code_for(20,1,false),0,0,100,100,c).fault==SWEAC_RTD_SHORT);
    assert(sweac_rtd_decode(code_for(2100,1,false),0,0,100,100,c).fault==SWEAC_RTD_OPEN);
    assert(sweac_rtd_decode(code_for(1500,1,false),0,0,100,100,c).fault==SWEAC_RTD_OUT_OF_RANGE);
    c.ref_ohm=0;
    assert(sweac_rtd_decode(z,0,0,100,100,c).fault==SWEAC_RTD_CONFIG_FAULT);
    /* Portable decoder supports setup gain and offset-binary polarity;
     * actual near-AVSS hardware MUST remain gain 1 / unipolar. */
    c=model();c.gain=2;
    r=sweac_rtd_decode(code_for(1000,2,false),0,0,100,100,c);
    assert(r.valid && fabs(r.celsius)<0.001);
    c=model();c.bipolar=true;
    r=sweac_rtd_decode(code_for(1000,1,true),0,0,100,100,c);
    assert(r.valid && fabs(r.celsius)<0.001);
}
typedef struct {
    uint32_t regs[64];
    bool calibrated_ready,conversion_ready,fail_next,bad_id;
    bool por,ignore_cal_write;
    uint32_t sticky_error;
    uint32_t conversion;
    unsigned transactions, resets;
} fake_adc;
static bool fake_transfer(void *ctx,const uint8_t *tx,uint8_t *rx,size_t n) {
    fake_adc *m=ctx;
    if (m->fail_next) {m->fail_next=false;return false;}
    assert(tx && rx && n>=2 && n<=9);
    ++m->transactions;
    memset(rx,0,n);
    if (n==8 && tx[0]==0xff) {
        for (size_t i=0;i<8;i++) assert(tx[i]==0xff);
        memset(m->regs,0,sizeof(m->regs));
        m->regs[0x05]=m->bad_id?0x00u:0x17u;
        m->por=true;
        ++m->resets;
        return true;
    }
    uint8_t a=tx[0]&0x3fu;
    assert(a<64);
    if (tx[0]&0x40u) {
        uint32_t v=m->regs[a];
        if (a==0x00) {
            v=(m->calibrated_ready || m->conversion_ready ? 0u : 0x80u) |
              (m->por ? 0x10u : 0u) | (m->sticky_error ? 0x40u : 0u);
            m->por=false; /* Rev F Table 66: STATUS read clears POR. */
        }
        if (a==0x06) {
            v=m->sticky_error;
            m->sticky_error=0; /* reading ERROR clears transient error bits */
        }
        if (a==0x02) {v=m->conversion;m->conversion_ready=false;}
        if (a==0x29) v=m->calibrated_ready?0x800020u:0;
        for (size_t i=1;i<n;i++) rx[i]=(uint8_t)(v>>(8u*(unsigned)(n-i-1)));
    } else {
        uint32_t v=0;
        for (size_t i=1;i<n;i++) v=(v<<8)|tx[i];
        if (a==0x01 && v==0x0014u && m->ignore_cal_write) return true;
        m->regs[a]=v;
        if (a==0x01 && (v==0x0014 || v==0)) m->calibrated_ready=false;
    }
    return true;
}
static void driver_tests(void) {
    sweac_rtd adc;
    fake_adc mock={0};
    sweac_rtd_spi bus={&mock,fake_transfer};
    mock.bad_id=true;
    assert(!sweac_rtd_start(&adc,bus,0));
    assert(adc.phase==SWEAC_RTD_FAILED && adc.fault==SWEAC_RTD_ID_FAULT);
    mock.bad_id=false;
    assert(sweac_rtd_start(&adc,bus,0));
    assert(adc.phase==SWEAC_RTD_CALIBRATING && mock.resets==2);
    assert(mock.regs[0x03]==0x000300u && mock.regs[0x19]==0x0180u);
    assert(mock.regs[0x09]==0x812au && mock.regs[0x21]==0x60u);
    assert(mock.regs[0x07]==0x070840u && mock.regs[0x01]==0x0014u);
    sweac_rtd_poll(&adc,10);
    assert(adc.phase==SWEAC_RTD_CALIBRATING);
    mock.calibrated_ready=true;
    sweac_rtd_poll(&adc,110);
    assert(adc.phase==SWEAC_RTD_RUNNING && adc.conversion.calibrated);
    assert(!mock.por); /* initial POR was consumed at startup */
    assert(adc.offset==0x800020u && mock.regs[0x01]==0u);
    mock.conversion_ready=true;
    mock.conversion=code_for(1000,1,false);
    sweac_rtd_poll(&adc,130);
    assert(adc.last.code==mock.conversion && adc.last.fault==SWEAC_RTD_UNQUALIFIED);
    assert(!sweac_rtd_latest(&adc,130).valid); /* no installed standard calibration */
    /* Even with synthetic qualification, a subsequent SPI failure must
     * immediately revoke an earlier valid sample. */
    adc.conversion.metrology_verified=true;
    mock.conversion_ready=true;
    sweac_rtd_poll(&adc,150);
    assert(sweac_rtd_latest(&adc,150).valid);
    assert(sweac_rtd_latest(&adc,651).fault==SWEAC_RTD_STALE);
    mock.fail_next=true;
    sweac_rtd_poll(&adc,170);
    assert(adc.phase==SWEAC_RTD_FAILED && !sweac_rtd_latest(&adc,170).valid);
    assert(adc.fault==SWEAC_RTD_SPI_FAULT);
    mock=(fake_adc){0};
    assert(sweac_rtd_start(&adc,bus,0));
    sweac_rtd_poll(&adc,10); /* observe ADC busy before completion */
    mock.calibrated_ready=true;
    sweac_rtd_poll(&adc,100);
    assert(adc.phase==SWEAC_RTD_RUNNING);
    mock.por=true; /* a SECOND reset after startup is a hard fault */
    sweac_rtd_poll(&adc,110);
    assert(adc.phase==SWEAC_RTD_FAILED && adc.fault==SWEAC_RTD_ADC_FAULT);
    mock=(fake_adc){0};
    assert(sweac_rtd_start(&adc,bus,0));
    sweac_rtd_poll(&adc,10);
    mock.calibrated_ready=true;
    sweac_rtd_poll(&adc,100);
    mock.sticky_error=1u<<11; /* lost external reference, clears when read */
    sweac_rtd_poll(&adc,110);
    assert(adc.phase==SWEAC_RTD_FAILED && adc.fault==SWEAC_RTD_ADC_FAULT);
    assert(mock.sticky_error==0);
    mock=(fake_adc){0};
    mock.ignore_cal_write=true; /* ignored config cannot pass readback */
    assert(!sweac_rtd_start(&adc,bus,0));
    assert(adc.phase==SWEAC_RTD_FAILED && adc.fault==SWEAC_RTD_CONFIG_FAULT);
    mock=(fake_adc){0};
    assert(sweac_rtd_start(&adc,bus,0));
    sweac_rtd_poll(&adc,751);
    assert(adc.phase==SWEAC_RTD_FAILED && adc.fault==SWEAC_RTD_CAL_FAULT);
    mock=(fake_adc){0};
    assert(sweac_rtd_start(&adc,bus,0));
    sweac_rtd_poll(&adc,10);
    mock.calibrated_ready=true;
    sweac_rtd_poll(&adc,100);
    assert(adc.phase==SWEAC_RTD_RUNNING);
    sweac_rtd_poll(&adc,851);
    assert(adc.phase==SWEAC_RTD_FAILED && adc.fault==SWEAC_RTD_STALE);
}
int main(void) {
    conversion_tests();driver_tests();
    puts("AD7124 RTD math, config, calibration, stale and fault host tests passed");
    return 0;
}
