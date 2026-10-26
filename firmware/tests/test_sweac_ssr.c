#include "sweac_ssr.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef struct { char events[100]; unsigned n, fail_on; bool master, ch[4]; } io;
static bool config(void *c) { io *p=c; p->master=false; for(unsigned j=0;j<4;j++) p->ch[j]=true;return true; }
static bool record(io *p,char event) {
    assert(p->n < sizeof(p->events)); p->events[p->n++]=event;
    return p->fail_on != p->n;
}
static bool write_master(void *c,bool high) { io *p=c; bool ok=record(p,high?'E':'e');if(ok)p->master=high;return ok; }
static bool write_channel(void *c,unsigned pin,bool high) {
    io *p=c;assert(pin>=6&&pin<=9);
    bool ok=record(p,(char)((high?'A':'a')+pin-6));if(ok)p->ch[pin-6]=high;return ok;
}
static void assert_off(const io *p) {
    assert(!p->master);for(unsigned j=0;j<4;j++)assert(p->ch[j]);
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
    assert(sweac_authorize(&s,&grant,key,101));
    pins.n=0;assert(sweac_ssr_update(&driver,&s,&health,102));
    assert(pins.n==6&&pins.events[0]=='e'&&pins.events[5]=='E');
    assert(pins.master&&!pins.ch[0]&&pins.ch[1]&&!pins.ch[2]&&pins.ch[3]);
    assert(driver.commanded_mask==5);
    health.network_ok=false;pins.n=0;
    assert(sweac_ssr_update(&driver,&s,&health,103));
    assert(pins.events[0]=='e');assert_off(&pins);
    health.network_ok=true;
    assert(sweac_ssr_update(&driver,&s,&health,104));assert_off(&pins); /* fault latched */
    grant.seq=2;grant.requested_mask=15;
    sweac_grant_mac(key,&grant,nonce,grant.mac);
    assert(sweac_authorize(&s,&grant,key,105));
    pins.n=0;pins.fail_on=4; /* PC8 fails while master held OFF */
    assert(!sweac_ssr_update(&driver,&s,&health,106));
    assert_off(&pins);assert(!s.had_grant);assert(driver.commanded_mask==0);
    pins.fail_on=0;pins.n=0;
    assert(sweac_ssr_update(&driver,&s,&health,107));assert_off(&pins);
    grant.seq=3;sweac_grant_mac(key,&grant,nonce,grant.mac);
    assert(sweac_authorize(&s,&grant,key,108));
    assert(sweac_ssr_update(&driver,&s,&health,109));assert(pins.master);
    pins.n=0;assert(sweac_ssr_update(&driver,&s,&health,309));assert_off(&pins);
    puts("SSR GPIO sequencing and authorization tests passed");return 0;
}
