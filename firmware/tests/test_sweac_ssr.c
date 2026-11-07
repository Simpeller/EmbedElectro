#include "sweac_ssr.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef struct { char events[100]; unsigned n, fail_on; bool master, ch[SWEAC_CHANNELS]; } io;
static bool config(void *c) { io *p=c; p->master=false; for(unsigned j=0;j<SWEAC_CHANNELS;j++) p->ch[j]=true;return true; }
static bool record(io *p,char event) {
    assert(p->n < sizeof(p->events)); p->events[p->n++]=event;
    return p->fail_on != p->n;
}
static bool write_master(void *c,bool high) { io *p=c; bool ok=record(p,high?'E':'e');if(ok)p->master=high;return ok; }
static bool write_channel(void *c,unsigned pin,bool high) {
    io *p=c;assert(pin==0||(pin>=6&&pin<=9));
    unsigned channel=pin==0?4u:pin-6;
    bool ok=record(p,(char)((high?'A':'a')+channel));if(ok)p->ch[channel]=high;return ok;
}
static void assert_off(const io *p) {
    assert(!p->master);for(unsigned j=0;j<SWEAC_CHANNELS;j++)assert(p->ch[j]);
}
int main(void) {
    io pins={0};sweac_ssr_driver driver;
    sweac_ssr_gpio gpio={config,write_master,write_channel,&pins};
    assert(sweac_ssr_init(&driver,gpio)); assert_off(&pins);
    uint8_t nonce[16]={1};uint8_t key[32]={2};
    sweac_state s;sweac_init(&s,nonce);
    sweac_interlocks health={true,true,true,true,true,true,true};
    sweac_heartbeat(&s,100,true,true);
    sweac_grant grant={.seq=1,.lease_ms=200,.requested_mask=5};
    sweac_grant_mac(key,&grant,nonce,grant.mac);
    assert(!sweac_authorize(&s,&grant,key,101)); /* Signed grant alone cannot turn ON. */
    sweac_local_request(&s,5);
    assert(sweac_authorize(&s,&grant,key,101));
    pins.n=0;assert(sweac_ssr_update(&driver,&s,&health,102));
    assert(pins.n==7&&pins.events[0]=='e'&&pins.events[5]=='E'&&pins.events[6]=='E');
    assert(pins.master&&!pins.ch[0]&&pins.ch[1]&&!pins.ch[2]&&pins.ch[3]&&pins.ch[4]);
    assert(driver.commanded_mask==5);
    pins.n=0;
    for (unsigned t=102;t<200;t++) {
        assert(sweac_ssr_update(&driver,&s,&health,t));
        assert(pins.master && driver.commanded_mask==5);
    }
    assert(pins.n==0); /* 1-kHz policy loop must not chatter the SSR input. */
    grant.seq=2;grant.requested_mask=16;
    sweac_local_request(&s,16);
    sweac_grant_mac(key,&grant,nonce,grant.mac);
    assert(sweac_authorize(&s,&grant,key,200));
    assert(sweac_ssr_update(&driver,&s,&health,200));
    assert(pins.events[0]=='e' && pins.events[pins.n-1]=='E');
    assert(pins.master && driver.commanded_mask==16);
    health.network_ok=false;pins.n=0;
    assert(sweac_ssr_update(&driver,&s,&health,201));
    assert(pins.events[0]=='e');assert_off(&pins);
    health.network_ok=true;
    assert(sweac_ssr_update(&driver,&s,&health,202));assert_off(&pins); /* fault latched */
    grant.seq=3;grant.requested_mask=31;
    sweac_local_request(&s,31);
    sweac_grant_mac(key,&grant,nonce,grant.mac);
    assert(sweac_authorize(&s,&grant,key,203));
    pins.n=0;pins.fail_on=6; /* SSR5, pump 3 on PC0, fails while master held OFF; SSR3/4 are valves. */
    assert(!sweac_ssr_update(&driver,&s,&health,204));
    assert_off(&pins);assert(!s.had_grant);assert(driver.commanded_mask==0);
    pins.fail_on=0;pins.n=0;
    assert(sweac_ssr_update(&driver,&s,&health,205));assert_off(&pins);
    grant.seq=4;sweac_grant_mac(key,&grant,nonce,grant.mac);
    assert(sweac_authorize(&s,&grant,key,206));
    assert(sweac_ssr_update(&driver,&s,&health,207));assert(pins.master);
    pins.n=0;assert(sweac_ssr_update(&driver,&s,&health,401));assert_off(&pins);
    grant.seq=5;grant.requested_mask=16;
    sweac_local_request(&s,16);
    sweac_heartbeat(&s,402,true,true);
    sweac_grant_mac(key,&grant,nonce,grant.mac);
    assert(sweac_authorize(&s,&grant,key,402));
    assert(sweac_ssr_update(&driver,&s,&health,403));
    assert(pins.master&&!pins.ch[4]&&pins.ch[0]&&pins.ch[1]&&pins.ch[2]&&pins.ch[3]);
    assert(sweac_ssr_emergency_off(&driver));assert_off(&pins);
    puts("SSR GPIO sequencing and authorization tests passed");return 0;
}
