#include "sweac_cm4_link.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
typedef struct {uint8_t bytes[256]; unsigned len, next; bool error;} mock;
static bool rx(void *ctx,uint8_t *b) {
    mock *m=ctx;
    if (m->next==m->len) return false;
    *b=m->bytes[m->next++];return true;
}
static bool error(void *ctx) {
    mock *m=ctx;bool e=m->error;m->error=false;return e;
}
static uint16_t ccitt(const uint8_t *b,unsigned n) {
    uint16_t crc=0xffffu;
    for (unsigned i=0;i<n;i++) {
        crc^=(uint16_t)b[i]<<8;
        for (unsigned j=0;j<8;j++)crc=(uint16_t)((crc<<1)^((crc&0x8000u)?0x1021u:0u));
    }
    return crc;
}
/* Test-side frame encoder independent of the parser state machine. */
static unsigned frame(uint8_t *b,uint8_t kind,uint8_t len,uint32_t seq,
                      const uint8_t *payload) {
    b[0]=0xa5;b[1]=0x5a;b[2]=1;b[3]=kind;b[4]=len;
    for (unsigned i=0;i<4;i++)b[5+i]=(uint8_t)(seq>>(8*i));
    for (unsigned i=0;i<len;i++)b[9+i]=payload?payload[i]:0;
    uint16_t c=ccitt(b+2,7u+len);
    b[9+len]=(uint8_t)c;b[10+len]=(uint8_t)(c>>8);
    return 11u+len;
}
static void feed(sweac_cm4_link *p,const uint8_t *b,unsigned n,uint32_t t) {
    for (unsigned i=0;i<n;i++)sweac_cm4_link_rx(p,b[i],t);
}
int main(void) {
    assert(ccitt((const uint8_t *)"123456789",9)==0x29b1u);
    sweac_cm4_link p;sweac_cm4_link_init(&p);
    uint8_t b[128],telemetry[48];for (unsigned i=0;i<48;i++)telemetry[i]=(uint8_t)i;
    unsigned n=frame(b,1,48,UINT32_MAX-1u,telemetry);
    feed(&p,b,n,100u);
    assert(p.accepted_telemetry==1 && p.telemetry_valid &&
           p.telemetry_length==48 && p.telemetry_sequence==UINT32_MAX-1u &&
           memcmp(p.telemetry,telemetry,48)==0);
    /* Neither repeated nor older frame may replace last accepted telemetry. */
    feed(&p,b,n,101u);assert(p.rejected==1 && !p.telemetry_valid);
    n=frame(b,1,1,UINT32_MAX-2u,telemetry);feed(&p,b,n,102u);
    assert(p.rejected==2 && p.last_sequence==UINT32_MAX-1u);
    n=frame(b,1,1,UINT32_MAX,telemetry);feed(&p,b,n,103u);
    n=frame(b,1,1,0u,telemetry);feed(&p,b,n,104u);
    assert(p.accepted_telemetry==3 && p.last_sequence==0u);
    n=frame(b,2,0,1u,0);feed(&p,b,n,105u);
    assert(p.status_requests==1 && p.last_sequence==1u && p.telemetry_sequence==0u);
    /* Read-only request may not carry a purported command payload. */
    n=frame(b,2,1,2u,telemetry);feed(&p,b,n,106u);
    assert(p.rejected==3 && p.status_requests==1);
    n=frame(b,3,1,2u,telemetry);feed(&p,b,n,107u);
    assert(p.rejected==4);
    n=frame(b,1,49,2u,0);feed(&p,b,5u,108u); /* reject length BEFORE copying */
    assert(p.rejected==5 && p.accepted_telemetry==3);
    n=frame(b,1,1,2u,telemetry);b[n-1]^=0x80u;feed(&p,b,n,109u);
    assert(p.rejected==6 && p.last_sequence==1u);
    n=frame(b,1,1,2u,telemetry);b[2]=2;feed(&p,b,n,110u);
    assert(p.rejected==7);
    /* Header timeout drops partial frame; a new frame resynchronizes. */
    n=frame(b,1,1,2u,telemetry);
    feed(&p,b,5u,111u);feed(&p,b+5,n-5u,162u);
    assert(p.timeouts==1 && p.accepted_telemetry==3);
    feed(&p,b,n,163u);assert(p.accepted_telemetry==4);
    /* Status requests cannot keep an earlier telemetry measurement fresh. */
    sweac_cm4_link independent;sweac_cm4_link_init(&independent);
    n=frame(b,1,1,1u,telemetry);feed(&independent,b,n,10u);
    n=frame(b,2,0,2u,0);feed(&independent,b,n,1000u);
    assert(independent.status_requests==1 &&
           !sweac_cm4_link_telemetry_fresh(&independent,1011u));
    n=frame(b,1,1,2u,telemetry);
    assert(sweac_cm4_link_telemetry_fresh(&p,1163u));
    assert(!sweac_cm4_link_telemetry_fresh(&p,1164u));
    /* Freshness expiry does not reset replay history. */
    feed(&p,b,n,1165u);assert(p.rejected==8 && p.last_sequence==2u);
    n=frame(b,1,1,3u,telemetry);feed(&p,b,n,UINT32_MAX-5u);
    assert(sweac_cm4_link_telemetry_fresh(&p,UINT32_MAX-1u));
    assert(!sweac_cm4_link_telemetry_fresh(&p,1000u)); /* tick wraps */
    /* Mock a stream flooded faster than loop polls: bounded 33 reads, drop
     * partial frame, no accepted telemetry even if a suffix resembles one. */
    mock m={0};sweac_cm4_link_io io={rx,error,&m};
    sweac_cm4_link_init(&p);
    for (unsigned i=0;i<sizeof m.bytes;i++)m.bytes[i]=0xa5u;
    m.len=sizeof m.bytes;
    sweac_cm4_link_poll(&p,io,200u);
    assert(m.next==33u && p.overruns==1 && !p.telemetry_valid && p.state==0);
    m.len=m.next;
    n=frame(m.bytes,1,1,4u,telemetry);m.len=n;m.next=0;
    sweac_cm4_link_poll(&p,io,201u);
    assert(p.accepted_telemetry==1 && p.telemetry_sequence==4u);
    m.error=true;m.len=0;m.next=0;
    sweac_cm4_link_poll(&p,io,202u);
    assert(p.overruns==2 && !p.telemetry_valid);
    /* Poll-driven interbyte timeout even when no new bytes arrive. */
    sweac_cm4_link_rx(&p,0xa5,203u);
    sweac_cm4_link_poll(&p,io,254u);
    assert(p.timeouts==1 && p.state==0);
    puts("CM4 RX-only parser: CRC, bounds, timeout, stale, wrap, replay, flood and fault passed");
    return 0;
}
