#include "sweac_controller.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
typedef struct {
    uint64_t now;
    sweac_interlocks health;
    bool healthy,nonce_ok,key_ok,gpio_ok,watchdog_ok;
    bool pa8, pc[SWEAC_CHANNELS];
    unsigned feeds;
} fixture;
static uint64_t clock_ms(void *p) {return ((fixture*)p)->now;}
static bool read_health(void *p,sweac_interlocks *i) {
    fixture *f=p;if (!f->healthy) return false;*i=f->health;return true;
}
static bool nonce(void *p,uint8_t b[16]) {
    if (!((fixture*)p)->nonce_ok) return false;
    for(unsigned n=0;n<16;n++)b[n]=(uint8_t)(n+1u);return true;
}
static bool key(void *p,uint8_t b[32]) {
    if (!((fixture*)p)->key_ok) return false;memset(b,0x0b,32);return true;
}
static bool wd(void *p) {fixture *f=p;f->feeds++;return f->watchdog_ok;}
static bool config(void *p) {
    fixture *f=p;f->pa8=false;
    for(unsigned j=0;j<SWEAC_CHANNELS;j++)f->pc[j]=true;return f->gpio_ok;
}
static bool master(void *p,bool hi) {
    fixture *f=p;if(!f->gpio_ok)return false;f->pa8=hi;return true;
}
static bool channel(void *p,unsigned pin,bool hi) {
    fixture *f=p;if(!f->gpio_ok||(pin!=0&&(pin<6||pin>9)))return false;
    f->pc[pin==0?4u:pin-6]=hi;return true;
}
static fixture good(void) {
    fixture f={0};f.healthy=f.nonce_ok=f.key_ok=f.gpio_ok=f.watchdog_ok=true;
    f.health=(sweac_interlocks){true,true,true,true,true,true,true};return f;
}
static sweac_platform platform(fixture *f) {
    sweac_platform p={f,clock_ms,read_health,nonce,key,wd,{config,master,channel,f}};
    return p;
}
static void grant(sweac_controller *c,fixture *f,unsigned seq) {
    uint8_t k[32];memset(k,0x0b,32);
    sweac_grant g={.seq=seq,.lease_ms=200,.requested_mask=5};
    sweac_grant_mac(k,&g,c->policy.boot_nonce,g.mac);
    assert(sweac_controller_heartbeat(c,true,true));
    assert(sweac_controller_local_request(c,5)); /* MCU-local fixture only. */
    assert(sweac_controller_grant(c,&g));
    (void)f;
}
int main(void) {
    fixture f=good();sweac_controller c;
    f.nonce_ok=false;
    assert(!sweac_controller_start(&c,platform(&f)));assert(!f.pa8);
    f.nonce_ok=true;f.key_ok=false;
    assert(!sweac_controller_start(&c,platform(&f)));assert(!f.pa8);
    f.key_ok=true;
    assert(sweac_controller_start(&c,platform(&f)));assert(!f.pa8);
    f.now=1;assert(sweac_controller_tick(&c));assert(!f.pa8);
    f.now=2;grant(&c,&f,1);assert(sweac_controller_tick(&c));
    assert(f.pa8 && !f.pc[0] && f.pc[1] && !f.pc[2] && f.pc[3] && f.pc[4]);
    assert(sweac_controller_local_request(&c,16));assert(!f.pa8);
    assert(!c.policy.had_grant && c.policy.local_request_mask==16);
    assert(sweac_controller_tick(&c));assert(!f.pa8);
    f.now=3;f.health.sensors_fresh=false;
    assert(sweac_controller_tick(&c));assert(!f.pa8);
    f.health.sensors_fresh=true;f.now=4;assert(sweac_controller_tick(&c));assert(!f.pa8);
    f.now=5;grant(&c,&f,2);assert(sweac_controller_tick(&c));assert(f.pa8);
    f.now=6;assert(sweac_controller_heartbeat(&c,true,false));assert(!f.pa8);
    f.now=7;grant(&c,&f,3);assert(sweac_controller_tick(&c));assert(f.pa8);
    f.now=18;assert(!sweac_controller_tick(&c));assert(!f.pa8 && c.fault);
    f.now=19;assert(!sweac_controller_tick(&c));assert(!f.pa8);
    f=good();assert(sweac_controller_start(&c,platform(&f)));
    f.now=1;f.healthy=false;assert(!sweac_controller_tick(&c));assert(!f.pa8);
    f=good();assert(sweac_controller_start(&c,platform(&f)));
    f.now=1;grant(&c,&f,1);f.gpio_ok=false;
    assert(!sweac_controller_tick(&c));assert(c.fault && f.feeds==0);
    f=good();assert(sweac_controller_start(&c,platform(&f)));
    f.now=1;grant(&c,&f,1);f.watchdog_ok=false;
    assert(!sweac_controller_tick(&c));assert(c.fault && !f.pa8);
    f=good();assert(sweac_controller_start(&c,platform(&f)));
    f.now=1;grant(&c,&f,1);assert(sweac_controller_tick(&c));assert(f.pa8);
    /* Replay during a live lease must immediately remove master power and
     * cannot silently restore the earlier grant on the next scheduler tick. */
    sweac_grant replay={.seq=1,.lease_ms=200,.requested_mask=5};
    memset(replay.mac,0,sizeof replay.mac);
    f.now=2;assert(!sweac_controller_grant(&c,&replay));assert(!f.pa8);
    f.now=3;assert(sweac_controller_tick(&c));assert(!f.pa8);
    f.now=4;grant(&c,&f,2);assert(sweac_controller_tick(&c));assert(f.pa8);
    sweac_grant forged={.seq=3,.lease_ms=200,.requested_mask=5};
    f.now=5;assert(!sweac_controller_grant(&c,&forged));assert(!f.pa8);
    f.now=6;assert(sweac_controller_tick(&c));assert(!f.pa8);
    /* Every independent interlock must revoke the master and prior grant;
     * restoring the contact or link must not replay the prior authorization.
     * The host key below is a test fixture ONLY; the MCU load_key fails. */
    for(unsigned fault=0;fault<7;fault++) {
        f=good();assert(sweac_controller_start(&c,platform(&f)));
        f.now=1;grant(&c,&f,1);assert(sweac_controller_tick(&c));
        assert(f.pa8);
        bool *interlocks[]={&f.health.supply_ok,&f.health.sbc_ok,
            &f.health.network_ok,&f.health.authorizer_ok,
            &f.health.sensors_fresh,&f.health.levels_safe,
            &f.health.local_enable};
        *interlocks[fault]=false;
        f.now=2;assert(sweac_controller_tick(&c));assert(!f.pa8);
        assert(c.ssr.commanded_mask==0 && !c.policy.had_grant);
        *interlocks[fault]=true;
        f.now=3;assert(sweac_controller_tick(&c));assert(!f.pa8);
    }
    puts("controller fail-closed scheduling tests passed");
    return 0;
}
