#include "sweac_trios_tturb.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
/* Synthetic transport fixtures are NOT vendor evidence of real word order. */
static uint16_t crc(const uint8_t *b,unsigned n) {
    uint16_t x=0xffff;
    for(unsigned i=0;i<n;i++) {
        x^=b[i];
        for(unsigned j=0;j<8;j++) x=(uint16_t)((x>>1)^((x&1)?0xa001:0));
    }
    return x;
}
static void stamp(uint8_t *p,unsigned n) {
    uint16_t c=crc(p,n-2);
    p[n-2]=(uint8_t)c;p[n-1]=(uint8_t)(c>>8);
}
static void reply(sweac_trios_tturb *s,const uint8_t *p,unsigned n,uint32_t t) {
    for(unsigned i=0;i<n;i++) sweac_trios_rx_byte(s,p[i],t+i);
}
static void frame(uint8_t p[9],uint32_t bits,bool low_first) {
    p[0]=40;p[1]=3;p[2]=4;
    uint32_t w0=low_first?bits&0xffffu:bits>>16;
    uint32_t w1=low_first?bits>>16:bits&0xffffu;
    p[3]=(uint8_t)(w0>>8);p[4]=(uint8_t)w0;
    p[5]=(uint8_t)(w1>>8);p[6]=(uint8_t)w1;
    stamp(p,9);
}
static sweac_trios_profile fixture_profile(sweac_trios_order o) {
    sweac_trios_profile p={0};
    p.slave=40;p.unit=SWEAC_TRIOS_FNU;p.order=o;
    p.firmware_1_0_7_or_newer_verified=true;
    p.word_order_verified=true;p.interval_verified=true;
    p.calibration_verified=true;p.measurement_interval_ms=3000;
    return p;
}
static void start(sweac_trios_tturb *s,uint32_t t) {
    uint8_t req[8];
    assert(sweac_trios_begin(s,t,req));
    assert(req[0]==40 && req[1]==3 && req[2]==3 && req[3]==0xe8 &&
           req[4]==0 && req[5]==2 && req[6]==(uint8_t)crc(req,6) &&
           req[7]==(uint8_t)(crc(req,6)>>8));
    sweac_trios_tx_done(s,t+10);
    assert(s->phase==SWEAC_TRIOS_RX);
}
static void diag_frame(uint8_t p[13],uint16_t pe,uint16_t te,uint16_t pw,uint16_t tw) {
    const uint16_t w[4]={pe,te,pw,tw};
    p[0]=40;p[1]=3;p[2]=8;
    for (unsigned i=0;i<4;i++) {
        p[3+2*i]=(uint8_t)(w[i]>>8);
        p[4+2*i]=(uint8_t)w[i];
    }
    stamp(p,13);
}
static void start_diag(sweac_trios_tturb *s,uint32_t t) {
    uint8_t req[8];
    assert(sweac_trios_begin_diagnostics(s,t,req));
    assert(req[0]==40 && req[1]==3 && req[2]==0x13 && req[3]==0x8b &&
           req[4]==0 && req[5]==4 && req[6]==(uint8_t)crc(req,6) &&
           req[7]==(uint8_t)(crc(req,6)>>8));
    sweac_trios_tx_done(s,t+10);
}
static void clean_diag(sweac_trios_tturb *s,uint32_t t) {
    uint8_t d[13];diag_frame(d,0,0,0,0);
    start_diag(s,t);reply(s,d,13,t+12);
}
static void test_diagnostic_faults(void) {
    sweac_trios_tturb s;
    const sweac_trios_profile p=fixture_profile(SWEAC_TRIOS_HIGH_WORD_FIRST);
    uint8_t m[9],d[13],req[8];
    float v=-999.f;
    sweac_trios_diagnostics got={0};
    /* A syntactically valid float is never published without fresh diagnostics. */
    assert(sweac_trios_provision(&s,&p));
    start(&s,10);frame(m,0x42f60000u,false);reply(&s,m,9,30);
    assert(!sweac_trios_get(&s,40,&v));
    assert(!sweac_trios_begin(&s,3050,req));
    assert(s.status==SWEAC_TRIOS_DIAGNOSTIC_REQUIRED);
    start_diag(&s,3060);diag_frame(d,0x8000u,0u,0x12u,0x3456u);
    assert(!sweac_trios_begin(&s,3061,req) && s.status==SWEAC_TRIOS_BUSY);
    reply(&s,d,13,3072);
    assert(s.status==SWEAC_TRIOS_SENSOR_FAULT &&
           sweac_trios_sensor_status(&s,3085)==SWEAC_TRIOS_SENSOR_ERROR);
    assert(sweac_trios_get_diagnostics(&s,3085,&got));
    assert(got.permanent_errors==0x8000u && got.temporary_errors==0u &&
           got.permanent_warnings==0x12u && got.temporary_warnings==0x3456u);
    assert(!sweac_trios_get(&s,3085,&v) && v==-999.f);
    assert(sweac_trios_calibration_status(&s)==SWEAC_TRIOS_CAL_UNKNOWN);
    assert(sweac_trios_provision(&s,&p));
    start(&s,10);reply(&s,m,9,30);
    start_diag(&s,42);diag_frame(d,0u,0x0002u,0u,0u);reply(&s,d,13,54);
    assert(s.status==SWEAC_TRIOS_SENSOR_FAULT && !sweac_trios_get(&s,67,&v));
    assert(sweac_trios_sensor_status(&s,67)==SWEAC_TRIOS_SENSOR_ERROR);
    assert(sweac_trios_provision(&s,&p));
    start(&s,10);reply(&s,m,9,30);
    start_diag(&s,42);diag_frame(d,0u,0u,0x8000u,0x0001u);reply(&s,d,13,54);
    assert(sweac_trios_get(&s,67,&v) && v==123.f);
    assert(sweac_trios_sensor_status(&s,67)==SWEAC_TRIOS_SENSOR_WARNING);
    assert(sweac_trios_get_diagnostics(&s,67,&got));
    assert(got.permanent_warnings==0x8000u && got.temporary_warnings==1u);
    assert(!sweac_trios_get_diagnostics(&s,12067,&got));
    assert(sweac_trios_sensor_status(&s,12067)==SWEAC_TRIOS_SENSOR_UNKNOWN);
    assert(!sweac_trios_get(&s,12067,&v));
    /* Each malformed diagnostic must revoke the pending float, even if its
     * raw measurements were finite, within range, and correctly CRC'd. */
    for (unsigned bad=0;bad<6;bad++) {
        assert(sweac_trios_provision(&s,&p));
        start(&s,10);reply(&s,m,9,30);
        start_diag(&s,42);diag_frame(d,0,0,0,0);
        if (bad==0) { d[11]^=1u;reply(&s,d,13,54);
            assert(s.status==SWEAC_TRIOS_CRC); }
        if (bad==1) { d[0]=41;reply(&s,d,1,54);
            assert(s.status==SWEAC_TRIOS_ADDRESS); }
        if (bad==2) { d[1]=6;reply(&s,d,2,54);
            assert(s.status==SWEAC_TRIOS_FUNCTION); }
        if (bad==3) { d[2]=6;reply(&s,d,3,54);
            assert(s.status==SWEAC_TRIOS_LENGTH); }
        if (bad==4) { uint8_t ex[5]={40,0x83,3,0,0};stamp(ex,5);
            reply(&s,ex,5,54);
            assert(s.status==SWEAC_TRIOS_EXCEPTION && s.exception_code==3); }
        if (bad==5) { reply(&s,d,3,54);sweac_trios_rx_byte(&s,d[3],62);
            assert(s.status==SWEAC_TRIOS_FRAMING); }
        assert(!sweac_trios_get(&s,70,&v));
        assert(!sweac_trios_get_diagnostics(&s,70,&got));
        assert(sweac_trios_sensor_status(&s,70)==SWEAC_TRIOS_SENSOR_UNKNOWN);
    }
    assert(sweac_trios_provision(&s,&p));
    start(&s,10);reply(&s,m,9,30);
    start_diag(&s,42);sweac_trios_poll(&s,343);
    assert(!sweac_trios_get(&s,343,&v));
    assert(sweac_trios_sensor_status(&s,343)==SWEAC_TRIOS_SENSOR_UNKNOWN);
    assert(!sweac_trios_get_diagnostics(&s,343,&got));
    /* Standalone diagnostics cannot make an old or nonexistent measurement valid. */
    assert(sweac_trios_provision(&s,&p));
    start_diag(&s,10);diag_frame(d,0,0,0,0);reply(&s,d,13,22);
    assert(sweac_trios_sensor_status(&s,35)==SWEAC_TRIOS_SENSOR_CLEAR);
    assert(!sweac_trios_get(&s,35,&v));
    assert(!sweac_trios_begin_diagnostics(&s,35,req));
    assert(sweac_trios_begin_diagnostics(&s,3010,req));
    assert(sweac_trios_provision(&s,&s.profile)); /* alias-safe reset */
    assert(!sweac_trios_get(&s,3011,&v));
}
int main(void) {
    sweac_trios_tturb s;
    uint8_t req[8],resp[9];
    float v=-999.f;
    sweac_trios_init(&s);
    assert(s.profile.slave==40 && s.status==SWEAC_TRIOS_UNPROVISIONED);
    assert(!sweac_trios_begin(&s,0,req));
    assert(s.status==SWEAC_TRIOS_UNPROVISIONED);
    assert(!sweac_trios_get(&s,0,&v) && v==-999.f);
    assert(sweac_trios_calibration_status(&s)==SWEAC_TRIOS_CAL_UNKNOWN);
    assert(!sweac_trios_begin_diagnostics(&s,0,req));
    assert(sweac_trios_build_diagnostics(40,req));
    assert(req[2]==0x13 && req[3]==0x8b && req[4]==0 && req[5]==4 &&
           req[6]==(uint8_t)crc(req,6) && req[7]==(uint8_t)(crc(req,6)>>8));
    assert(!sweac_trios_build_diagnostics(0,req));
    assert(!sweac_trios_build_diagnostics(248,req));
    assert(sweac_trios_build_read(40,SWEAC_TRIOS_FNU,req));
    assert(req[0]==40 && req[1]==3 && req[2]==3 && req[3]==0xe8 &&
           req[4]==0 && req[5]==2 && req[6]==(uint8_t)crc(req,6) &&
           req[7]==(uint8_t)(crc(req,6)>>8));
    assert(sweac_trios_build_read(40,SWEAC_TRIOS_NTU,req));
    assert(req[2]==3 && req[3]==0xec && req[1]==3);
    assert(!sweac_trios_build_read(0,SWEAC_TRIOS_FNU,req));
    assert(!sweac_trios_build_read(248,SWEAC_TRIOS_FNU,req));
    assert(!sweac_trios_build_read(40,(sweac_trios_unit)2,req));
    sweac_trios_profile p=fixture_profile(SWEAC_TRIOS_HIGH_WORD_FIRST);
    p.word_order_verified=false;
    assert(!sweac_trios_provision(&s,&p));
    assert(!sweac_trios_begin(&s,0,req));
    p=fixture_profile(SWEAC_TRIOS_ORDER_UNKNOWN);
    assert(!sweac_trios_provision(&s,&p));
    p=fixture_profile(SWEAC_TRIOS_HIGH_WORD_FIRST);
    p.interval_verified=false;
    assert(!sweac_trios_provision(&s,&p));
    p=fixture_profile(SWEAC_TRIOS_HIGH_WORD_FIRST);
    p.measurement_interval_ms=2999;
    assert(!sweac_trios_provision(&s,&p));
    p.measurement_interval_ms=86400001u;
    assert(!sweac_trios_provision(&s,&p));
    p=fixture_profile(SWEAC_TRIOS_HIGH_WORD_FIRST);
    p.firmware_1_0_7_or_newer_verified=false;
    assert(!sweac_trios_provision(&s,&p));
    p=fixture_profile(SWEAC_TRIOS_HIGH_WORD_FIRST);
    p.calibration_verified=false;
    assert(!sweac_trios_provision(&s,&p));
    assert(s.status==SWEAC_TRIOS_CALIBRATION_MISSING);
    assert(!sweac_trios_begin(&s,0,req));
    assert(s.status==SWEAC_TRIOS_CALIBRATION_MISSING);
    /* Only these synthetic fixtures explicitly qualify a mock profile;
     * production has no such profile provisioner or UART integration. */
    p=fixture_profile(SWEAC_TRIOS_HIGH_WORD_FIRST);
    assert(sweac_trios_provision(&s,&p));
    start(&s,10);
    assert(!sweac_trios_begin(&s,11,req) && s.status==SWEAC_TRIOS_BUSY);
    assert(!sweac_trios_get(&s,11,&v));
    frame(resp,0x42f60000u,false); /* synthetic 123.0f */
    reply(&s,resp,9,30);
    assert(s.status==SWEAC_TRIOS_DIAGNOSTIC_REQUIRED);
    assert(!sweac_trios_get(&s,39,&v));
    clean_diag(&s,42);
    assert(sweac_trios_get(&s,67,&v) && v==123.f);
    assert(sweac_trios_sensor_status(&s,67)==SWEAC_TRIOS_SENSOR_CLEAR);
    assert(!sweac_trios_begin(&s,100,req));
    assert(sweac_trios_get(&s,9040,&v)); /* < 2 intervals + T100 */
    start(&s,9041);
    resp[7]^=1;
    reply(&s,resp,9,9060);
    assert(s.status==SWEAC_TRIOS_CRC && !sweac_trios_get(&s,9070,&v));
    assert(!sweac_trios_begin(&s,9100,req));
    start(&s,12060);
    {uint8_t ex[5]={40,0x83,2,0,0};stamp(ex,5);reply(&s,ex,5,12080);}
    assert(s.status==SWEAC_TRIOS_EXCEPTION && s.exception_code==2);
    start(&s,15080);
    frame(resp,0x7fc00000u,false); /* NaN */
    reply(&s,resp,9,15100);
    assert(s.status==SWEAC_TRIOS_INVALID_FLOAT);
    start(&s,18100);
    frame(resp,0x7f800000u,false); /* infinity */
    reply(&s,resp,9,18120);
    assert(s.status==SWEAC_TRIOS_INVALID_FLOAT);
    start(&s,21120);
    frame(resp,0xbf800000u,false); /* -1 */
    reply(&s,resp,9,21140);
    assert(s.status==SWEAC_TRIOS_RANGE);
    start(&s,24140);
    frame(resp,0x447a4000u,false); /* 1001 */
    reply(&s,resp,9,24160);
    assert(s.status==SWEAC_TRIOS_RANGE);
    start(&s,27160);
    frame(resp,0x42f60000u,false);
    resp[2]=2;reply(&s,resp,3,27180);
    assert(s.status==SWEAC_TRIOS_LENGTH);
    start(&s,30180);
    frame(resp,0x42f60000u,false);
    resp[0]=41;reply(&s,resp,1,30200);
    assert(s.status==SWEAC_TRIOS_ADDRESS);
    start(&s,33200);
    frame(resp,0x42f60000u,false);
    resp[1]=6;reply(&s,resp,2,33220);
    assert(s.status==SWEAC_TRIOS_FUNCTION);
    start(&s,36220);
    frame(resp,0x42f60000u,false);
    reply(&s,resp,3,36240);
    sweac_trios_rx_byte(&s,resp[3],36248);
    assert(s.status==SWEAC_TRIOS_FRAMING);
    start(&s,39248);
    sweac_trios_poll(&s,39549);
    assert(s.status==SWEAC_TRIOS_STALE && !sweac_trios_get(&s,39549,&v));
    reply(&s,resp,9,39550);
    assert(!sweac_trios_get(&s,39560,&v));
    start(&s,42550);
    sweac_trios_poll(&s,42851);
    assert(s.status==SWEAC_TRIOS_DISCONNECTED && !sweac_trios_get(&s,42851,&v));
    start(&s,45851);
    sweac_trios_abort(&s,45852);
    assert(s.status==SWEAC_TRIOS_FRAMING);
    /* Unsolicited bytes revoke old samples. Reprovision also cancels a
     * pending request, so a previous reply cannot yield a reading. */
    start(&s,48852);
    frame(resp,0x42f60000u,false);reply(&s,resp,9,48870);
    clean_diag(&s,48882);
    assert(sweac_trios_get(&s,48907,&v));
    sweac_trios_rx_byte(&s,0,48908);
    assert(!sweac_trios_get(&s,48909,&v));
    p=fixture_profile(SWEAC_TRIOS_LOW_WORD_FIRST);
    assert(sweac_trios_provision(&s,&p));
    start(&s,100);
    frame(resp,0x42f60000u,true);reply(&s,resp,9,120);
    clean_diag(&s,132);
    assert(sweac_trios_get(&s,157,&v) && v==123.f);
    assert(!sweac_trios_get(&s,12129,&v) && s.status==SWEAC_TRIOS_STALE);
    start(&s,12130);
    assert(sweac_trios_provision(&s,&p)); /* cancel pending transaction */
    frame(resp,0x42f60000u,true);
    reply(&s,resp,9,12150);
    assert(!sweac_trios_get(&s,12160,&v));
    /* Simulated 32-bit monotonic clock wraps while a valid response arrives. */
    assert(sweac_trios_provision(&s,&p));
    start(&s,0xfffffff0u);
    reply(&s,resp,9,0xfffffffeu);
    clean_diag(&s,10);
    assert(sweac_trios_get(&s,35,&v) && v==123.f);
    assert(sweac_trios_provision(&s,0)==false && !sweac_trios_get(&s,131,&v));
    test_diagnostic_faults();
    puts("TriOS read-only offline profile and fault tests passed; field transport remains OFF");
    return 0;
}
