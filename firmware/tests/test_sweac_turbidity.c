#include "sweac_turbidity.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
/* Independent example from S-DTS210-01 V1.0 5.3:
 * 01 03 01 01 00 01 D4 36 => 01 03 02 03 D9 79 2E, 98.5 NTU. */
static void reply(sweac_turbidity *s,const uint8_t *p,unsigned len,uint32_t t) {
    for (unsigned i=0;i<len;i++) sweac_turbidity_rx(s,p[i],t+i);
}
static uint16_t crc(const uint8_t *p,unsigned n) {
    uint16_t c=0xffff;
    for(unsigned i=0;i<n;i++) {
        c^=p[i];
        for(unsigned j=0;j<8;j++)c=(uint16_t)((c>>1)^((c&1)?0xa001:0));
    }
    return c;
}
static void make_response(uint8_t p[7],uint8_t slave,uint16_t tenths) {
    p[0]=slave;p[1]=3;p[2]=2;p[3]=(uint8_t)(tenths>>8);p[4]=(uint8_t)tenths;
    uint16_t c=crc(p,5);p[5]=(uint8_t)c;p[6]=(uint8_t)(c>>8);
}
static void begin(sweac_turbidity *s,uint32_t t) {
    uint8_t request[8];
    assert(sweac_turbidity_begin(s,t,request));
    assert(request[0]==50 && request[1]==3 && request[2]==1 && request[3]==1 &&
           request[4]==0 && request[5]==1);
    assert(request[6]==(uint8_t)crc(request,6) && request[7]==(uint8_t)(crc(request,6)>>8));
    sweac_turbidity_tx_done(s,t+10);
}
int main(void) {
    sweac_turbidity s;uint8_t p[7],request[8];uint16_t value=7777;
    sweac_turbidity_init(&s,1);
    const uint8_t example_req[]={1,3,1,1,0,1,0xd4,0x36};
    const uint8_t example_reply[]={1,3,2,3,0xd9,0x79,0x2e};
    assert(sweac_turbidity_begin(&s,10,request));
    assert(memcmp(request,example_req,8)==0);
    assert(!sweac_turbidity_get(&s,10,&value));
    sweac_turbidity_rx(&s,1,11); /* bytes during TX are not responses */
    assert(s.result==SWEAC_TURBIDITY_FRAMING && !s.valid);
    sweac_turbidity_init(&s,1);
    assert(sweac_turbidity_begin(&s,20,request));
    sweac_turbidity_tx_done(&s,29);
    reply(&s,example_reply,7,30);
    assert(sweac_turbidity_get(&s,36,&value) && value==985);
    assert(!sweac_turbidity_get(&s,1037,&value));
    sweac_turbidity_init(&s,50);
    begin(&s,1000);
    make_response(p,50,10000);
    assert(!sweac_turbidity_begin(&s,1012,request)); /* outstanding */
    reply(&s,p,7,1011);
    assert(sweac_turbidity_get(&s,1017,&value) && value==10000); /* 1000.0 NTU */
    assert(!sweac_turbidity_begin(&s,1019,request)); /* line quiet interval */
    begin(&s,1021);
    assert(!sweac_turbidity_get(&s,1030,&value)); /* previous sample revoked */
    make_response(p,50,321);p[5]^=1;
    reply(&s,p,7,1031);
    assert(s.result==SWEAC_TURBIDITY_CRC && !sweac_turbidity_get(&s,1040,&value));
    assert(!sweac_turbidity_begin(&s,1050,request));
    begin(&s,1237);
    make_response(p,51,985);
    reply(&s,p,7,1248);
    assert(s.result==SWEAC_TURBIDITY_ADDRESS && !s.valid);
    begin(&s,1454);
    const uint8_t ex_code[3]={50,0x83,2};
    uint8_t ex[5]={ex_code[0],ex_code[1],ex_code[2],0,0};
    uint16_t c=crc(ex,3);ex[3]=(uint8_t)c;ex[4]=(uint8_t)(c>>8);
    reply(&s,ex,5,1465);
    assert(s.result==SWEAC_TURBIDITY_EXCEPTION && !s.valid);
    begin(&s,1669);
    make_response(p,50,10001);
    reply(&s,p,7,1680);
    assert(s.result==SWEAC_TURBIDITY_RANGE && !s.valid);
    begin(&s,1886);
    make_response(p,50,123);
    reply(&s,p,3,1897);
    sweac_turbidity_rx(&s,p[3],1906); /* RTU gap inside frame */
    assert(s.result==SWEAC_TURBIDITY_FRAMING && !s.valid);
    begin(&s,2106);
    make_response(p,50,985);
    sweac_turbidity_poll(&s,2307); /* stale response AFTER deadline */
    assert(s.result==SWEAC_TURBIDITY_TIMEOUT && !s.valid);
    reply(&s,p,7,2308);
    assert(!sweac_turbidity_get(&s,2316,&value));
    assert(!sweac_turbidity_begin(&s,2326,request));
    begin(&s,2514);
    sweac_turbidity_abort(&s,2515); /* TX error fails closed */
    assert(!sweac_turbidity_get(&s,2516,&value));
    sweac_turbidity_init(&s,0);
    assert(s.slave==50);
    /* CRC-valid frame on wrong slave, wrong function and wrong byte count
     * cannot be reinterpreted as the requested register value. */
    begin(&s,3000);
    sweac_turbidity_rx(&s,50,3011);
    sweac_turbidity_rx(&s,4,3012);
    assert(s.result==SWEAC_TURBIDITY_FUNCTION && !s.valid);
    begin(&s,3212);
    sweac_turbidity_rx(&s,50,3223);
    sweac_turbidity_rx(&s,3,3224);
    sweac_turbidity_rx(&s,4,3225);
    assert(s.result==SWEAC_TURBIDITY_LENGTH && !s.valid);
    begin(&s,3425);
    make_response(p,50,985);
    reply(&s,p,7,3436);
    assert(sweac_turbidity_get(&s,3442,&value) && value==985);
    sweac_turbidity_rx(&s,p[0],3443); /* replay without new request */
    assert(!sweac_turbidity_get(&s,3443,&value));
    sweac_turbidity_init(&s,50);
    begin(&s,UINT32_MAX-6u);
    make_response(p,50,1);
    reply(&s,p,7,5u); /* correct modulo-2^32 time arithmetic */
    assert(sweac_turbidity_get(&s,11u,&value) && value==1);
    puts("turbidity RTU parser/request, CRC, stale, exception, range host tests passed");
    return 0;
}
