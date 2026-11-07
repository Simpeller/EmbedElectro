/* Host fake GPIO and test-only MAC. No connected loads or device credentials. */
#include "sweac_process.h"
#include "sweac_controller.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
typedef struct {
    uint64_t now;
    sweac_interlocks i;
    bool master, cathode[SWEAC_CHANNELS];
    unsigned feeds;
} bench;
static uint64_t time_ms(void *p){return ((bench*)p)->now;}
static bool read_i(void *p,sweac_interlocks *out){*out=((bench*)p)->i;return true;}
static bool nonce(void *p,uint8_t out[16]){
    (void)p;for(unsigned n=0;n<16;n++)out[n]=(uint8_t)(n+1);return true;
}
static bool key(void *p,uint8_t out[32]){
    (void)p;memset(out,0x0b,32);return true; /* TEST FIXTURE ONLY. */
}
static bool wd(void *p){((bench*)p)->feeds++;return true;}
static bool config(void *p){
    bench *b=p;b->master=false;
    for(unsigned n=0;n<SWEAC_CHANNELS;n++)b->cathode[n]=true;
    return true;
}
static bool master(void *p,bool on){((bench*)p)->master=on;return true;}
static bool channel(void *p,unsigned pin,bool high){
    bench *b=p;assert(pin==0||(pin>=6&&pin<=9));
    b->cathode[pin==0?4:pin-6]=high;return true;
}
static void issue(sweac_controller *c,uint32_t sequence,uint8_t mask){
    sweac_grant g={.seq=sequence,.lease_ms=100,.requested_mask=mask};
    sweac_grant_mac(c->key,&g,c->policy.boot_nonce,g.mac);
    assert(sweac_controller_heartbeat(c,true,true));
    assert(sweac_controller_grant(c,&g));
}
int main(void){
    sweac_process p;sweac_process_init(&p);
    sweac_process_inputs measured={0};
    assert(!sweac_process_start(&p,SWEAC_PROCESS_SENSOR_EVENT,&measured,0));
    measured=(sweac_process_inputs){true,true,true,true,true,true,true};
    assert(!sweac_process_start(&p,SWEAC_PROCESS_BOOT_PROOF,&measured,0));
    assert(!sweac_process_start(&p,SWEAC_PROCESS_CM4_ADVICE,&measured,0));
    assert(p.phase==SWEAC_PROCESS_IDLE && sweac_process_demand(&p)==0);
    bench b={0};b.i=(sweac_interlocks){true,true,true,true,true,true,true};
    sweac_platform hw={&b,time_ms,read_i,nonce,key,wd,
                       {config,master,channel,&b}};
    sweac_controller c;
    assert(sweac_controller_start(&c,hw));
    sweac_grant g={.seq=1,.lease_ms=100,.requested_mask=0x05};
    sweac_grant_mac(c.key,&g,c.policy.boot_nonce,g.mac);
    assert(sweac_controller_heartbeat(&c,true,true));
    assert(!sweac_controller_grant(&c,&g)); /* Signed grant is insufficient. */
    assert(sweac_controller_tick(&c) && !b.master);
    assert(sweac_process_start(&p,SWEAC_PROCESS_SENSOR_EVENT,&measured,b.now));
    assert(sweac_process_demand(&p)==0x05);
    assert(sweac_controller_local_request(&c,sweac_process_demand(&p)));
    issue(&c,2,0x05);
    assert(sweac_controller_tick(&c) && b.master);
    b.now=1;measured.leak_safe=false;
    sweac_process_tick(&p,&measured,b.now);
    assert(p.phase==SWEAC_PROCESS_FAULT && sweac_process_demand(&p)==0);
    assert(sweac_controller_local_request(&c,sweac_process_demand(&p)) && !b.master);
    assert(!sweac_process_local_reset(&p,&measured,b.now));
    measured.leak_safe=true;
    assert(sweac_process_local_reset(&p,&measured,b.now));
    assert(p.phase==SWEAC_PROCESS_IDLE && sweac_process_demand(&p)==0);
    assert(sweac_controller_tick(&c) && !b.master); /* No auto restart. */
    assert(sweac_process_start(&p,SWEAC_PROCESS_LOCAL,&measured,b.now));
    assert(sweac_controller_local_request(&c,sweac_process_demand(&p)));
    issue(&c,3,0x05);assert(sweac_controller_tick(&c) && b.master);
    /* A real controller runs <=10ms; simulate phase timeout in 10ms steps. */
    for(uint64_t t=2;t<60001;t+=10){
        b.now=t;sweac_process_tick(&p,&measured,t);
        assert(sweac_controller_tick(&c));
        /* 100ms lease lapses; old demand stays OFF until refreshed. */
    }
    b.now=60001;sweac_process_tick(&p,&measured,b.now);
    assert(p.phase==SWEAC_PROCESS_PUMP2 && sweac_process_demand(&p)==0x0a);
    assert(sweac_controller_local_request(&c,sweac_process_demand(&p)) && !b.master);
    /* The old 0x05 MAC cannot authorize the next phase. */
    g.seq=4;g.requested_mask=0x05;sweac_grant_mac(c.key,&g,c.policy.boot_nonce,g.mac);
    assert(!sweac_controller_grant(&c,&g) && !b.master);
    issue(&c,5,0x0a);assert(sweac_controller_tick(&c) && b.master);
    sweac_process_stop(&p);
    assert(sweac_process_demand(&p)==0);
    assert(sweac_controller_local_request(&c,0) && !b.master);
    assert(sweac_controller_tick(&c) && !b.master);
    printf("PASS: boot/advice OFF; local MCU flow gating; phase regrant; leak and stop OFF; hardware pending\n");
    return 0;
}
