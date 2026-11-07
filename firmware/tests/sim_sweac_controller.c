/* Host-only deterministic policy/GPIO simulation. This is NOT a sensor, SSR,
 * electrical, RF, power, HAL or physical watchdog simulation. No field key. */
#include "sweac_controller.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    uint64_t now;
    sweac_interlocks health;
    bool read_ok, key_ok, gpio_ok, watchdog_ok;
    bool master, cathode[SWEAC_CHANNELS];
    unsigned feeds;
} bench;

static uint64_t time_ms(void *p) { return ((bench *)p)->now; }
static bool read_interlocks(void *p, sweac_interlocks *out) {
    bench *b=p;
    if (!b->read_ok) return false;
    *out=b->health;
    return true;
}
static bool entropy(void *p, uint8_t out[16]) {
    (void)p;
    for (unsigned i=0;i<16;i++) out[i]=(uint8_t)(i+1u);
    return true; /* Deterministic TEST FIXTURE; never use as device RNG. */
}
static bool load_test_key(void *p, uint8_t out[32]) {
    if (!((bench *)p)->key_ok) return false;
    memset(out,0x0b,32); /* Test-only key; main.c deliberately has no key. */
    return true;
}
static bool feed(void *p) {
    bench *b=p;
    if (!b->watchdog_ok) return false;
    b->feeds++;
    return true;
}
static bool configure(void *p) {
    bench *b=p;
    b->master=false;
    for (unsigned i=0;i<SWEAC_CHANNELS;i++) b->cathode[i]=true;
    return b->gpio_ok;
}
static bool write_master(void *p, bool high) {
    bench *b=p;
    if (!b->gpio_ok) return false;
    b->master=high;
    return true;
}
static bool write_channel(void *p, unsigned pin, bool high) {
    bench *b=p;
    if (!b->gpio_ok || (pin!=0 && (pin<6 || pin>9))) return false;
    b->cathode[pin==0 ? 4u : pin-6u]=high;
    return true;
}
static sweac_platform platform(bench *b) {
    sweac_platform p={b,time_ms,read_interlocks,entropy,load_test_key,feed,
                      {configure,write_master,write_channel,b}};
    return p;
}
static bench fresh(void) {
    bench b={0};
    b.key_ok=b.gpio_ok=b.read_ok=b.watchdog_ok=true;
    b.health=(sweac_interlocks){true,true,true,true,true,true,true};
    return b;
}
static void expect_mask(const bench *b, uint8_t expected) {
    if (!expected) assert(!b->master);
    else assert(b->master);
    for (unsigned i=0;i<SWEAC_CHANNELS;i++)
        assert(b->cathode[i]==((expected&(1u<<i))==0));
}
static void trace(const bench *b, const char *event, uint8_t expected) {
    expect_mask(b,expected);
    printf("%llu,%s,%u,%u,%u\n",(unsigned long long)b->now,event,
           (unsigned)expected,(unsigned)b->master,b->feeds);
}
static void grant(sweac_controller *c, bench *b, unsigned seq,
                  uint16_t lease_ms, uint8_t mask, bool heartbeat) {
    sweac_grant g={.seq=seq,.lease_ms=lease_ms,.requested_mask=mask};
    if (heartbeat) assert(sweac_controller_heartbeat(c,true,true));
    assert(sweac_controller_local_request(c,mask)); /* MCU-local fixture. */
    sweac_grant_mac(c->key,&g,c->policy.boot_nonce,g.mac);
    assert(sweac_controller_grant(c,&g));
    (void)b;
}
int main(void) {
    bench b=fresh();sweac_controller c;
    puts("time_ms,event,command_mask,master,watchdog_feeds");
    b.key_ok=false;
    assert(!sweac_controller_start(&c,platform(&b)));
    trace(&b,"unprovisioned_boot",0);
    b.key_ok=true;
    assert(sweac_controller_start(&c,platform(&b)));
    trace(&b,"safe_boot",0);
    b.now=1;grant(&c,&b,1,200,0x10,true); /* PC0 = Pump 3. */
    assert(sweac_controller_tick(&c));trace(&b,"pump3_authorized",0x10);
    b.now=2;b.health.sensors_fresh=false;
    assert(sweac_controller_tick(&c));trace(&b,"stale_sensor",0);
    b.now=3;b.health.sensors_fresh=true;
    assert(sweac_controller_tick(&c));trace(&b,"sensor_recovers_no_grant",0);
    b.now=4;grant(&c,&b,2,200,0x1f,true);
    assert(sweac_controller_tick(&c));trace(&b,"five_channels_authorized",0x1f);
    b.now=5;assert(sweac_controller_heartbeat(&c,true,false));
    trace(&b,"network_loss_immediate",0);
    b.now=6;grant(&c,&b,3,200,0x10,true);
    assert(sweac_controller_tick(&c));trace(&b,"pump3_reauthorized",0x10);
    b.now=7;b.health.supply_ok=false;
    assert(sweac_controller_tick(&c));trace(&b,"supply_fault",0);
    b.now=8;b.health.supply_ok=true;
    grant(&c,&b,4,200,0x1f,true);
    assert(sweac_controller_tick(&c));trace(&b,"supply_recovers_new_grant",0x1f);
    /* Service watchdog every 1 ms; refresh the GRANT at t=200, but NOT the
     * heartbeat: timeout at t=309 must revoke all five channels. */
    for (unsigned t=9;t<=309;t++) {
        b.now=t;
        if (t==200) grant(&c,&b,5,200,0x1f,false);
        assert(sweac_controller_tick(&c));
        expect_mask(&b,t<=308 ? 0x1f : 0);
    }
    trace(&b,"heartbeat_timeout",0);
    /* Separate reboot: a replay while energized must revoke master power. */
    b=fresh();assert(sweac_controller_start(&c,platform(&b)));
    b.now=1;grant(&c,&b,1,200,0x10,true);
    assert(sweac_controller_tick(&c));expect_mask(&b,0x10);
    sweac_grant replay={.seq=1,.lease_ms=200,.requested_mask=0x10};
    sweac_grant_mac(c.key,&replay,c.policy.boot_nonce,replay.mac);
    b.now=2;assert(!sweac_controller_grant(&c,&replay));
    trace(&b,"replayed_grant",0);
    b.now=3;assert(sweac_controller_tick(&c));trace(&b,"replay_stays_off",0);
    /* Scheduler stall is a latched fault and stops the watchdog feed. */
    b.now=15;assert(!sweac_controller_tick(&c));
    trace(&b,"scheduler_stall",0);
    assert(c.fault);
    /* A local operator disable must revoke all outputs even if a live grant
     * and the SBC heartbeat remain valid. Restoring enable cannot reuse it. */
    b=fresh();assert(sweac_controller_start(&c,platform(&b)));
    b.now=1;grant(&c,&b,1,200,0x1f,true);
    assert(sweac_controller_tick(&c));expect_mask(&b,0x1f);
    b.now=2;b.health.local_enable=false;
    assert(sweac_controller_tick(&c));trace(&b,"local_disable",0);
    b.now=3;b.health.local_enable=true;
    assert(sweac_controller_tick(&c));trace(&b,"local_enable_no_old_grant",0);
    /* A failed measurement callback is not a healthy sensor sample. */
    b=fresh();assert(sweac_controller_start(&c,platform(&b)));
    b.now=1;grant(&c,&b,1,200,0x10,true);
    assert(sweac_controller_tick(&c));expect_mask(&b,0x10);
    b.now=2;b.read_ok=false;
    assert(!sweac_controller_tick(&c));trace(&b,"sensor_read_failure",0);
    assert(c.fault);
    /* A bad permission must revoke an already energized channel. */
    b=fresh();assert(sweac_controller_start(&c,platform(&b)));
    b.now=1;grant(&c,&b,1,200,0x10,true);
    assert(sweac_controller_tick(&c));expect_mask(&b,0x10);
    sweac_grant forged={.seq=2,.lease_ms=200,.requested_mask=0x1f};
    b.now=2;assert(!sweac_controller_grant(&c,&forged));
    trace(&b,"bad_mac_rejected",0);
    /* Watchdog feed failure also latches the controller OFF. */
    b=fresh();assert(sweac_controller_start(&c,platform(&b)));
    b.now=1;grant(&c,&b,1,200,0x10,true);
    assert(sweac_controller_tick(&c));expect_mask(&b,0x10);
    b.now=2;b.watchdog_ok=false;
    assert(!sweac_controller_tick(&c));trace(&b,"watchdog_feed_failure",0);
    assert(c.fault);
    /* No GPIO write or external field-power action is modelled by the safety
     * trace: a stuck-high physical master gate requires a bench fault test. */
    fputs("PASS: simulated policy and GPIO behavior; hardware validation pending\n",stderr);
    return 0;
}
