/* HOST-ONLY bounded process/controller integration: no real sensor, permission
 * issuer, field load or GPIO. Test keys and fake fresh readings NEVER ship in
 * the STM32 image. The deployed main.c remains commissioning-inhibited. */
#include "sweac_process.h"
#include "sweac_controller.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    uint64_t now, sample_at;
    bool sample_valid, physical_enable, key_available;
    bool master, cathode[SWEAC_CHANNELS];
    unsigned watchdog_feeds;
} rig;
typedef struct {
    rig io;
    sweac_controller controller;
    sweac_process process;
    uint32_t seq;
} simulation;
static uint64_t clock_ms(void *ctx) { return ((rig *)ctx)->now; }
static bool fresh(const rig *r) {
    return r->sample_valid && r->now >= r->sample_at &&
           r->now - r->sample_at <= 50u; /* test-only measurement expiry */
}
static sweac_process_inputs process_inputs(const rig *r) {
    /* These booleans stand for independently validated field evidence in a
     * fixture ONLY; there are no such qualified STM32 drivers yet. */
    sweac_process_inputs i={0};
    i.samples_fresh=fresh(r);
    i.flow_present=i.leak_safe=i.level_safe=fresh(r);
    i.physical_enable=r->physical_enable;
    i.field_load_qualified=i.emergency_clear=true;
    return i;
}
static bool interlocks(void *ctx, sweac_interlocks *out) {
    rig *r=ctx;
    *out=(sweac_interlocks){true,true,true,true,fresh(r),fresh(r),
                            r->physical_enable};
    return true;
}
static bool entropy(void *ctx,uint8_t out[16]) {
    (void)ctx;
    for (unsigned i=0;i<16;i++)out[i]=(uint8_t)(i+1u);
    return true;
}
static bool fixture_key(void *ctx,uint8_t out[32]) {
    if (!((rig *)ctx)->key_available)return false;
    memset(out,0x53,32);
    return true;
}
static bool watchdog(void *ctx) { ((rig *)ctx)->watchdog_feeds++;return true; }
static bool configure(void *ctx) {
    rig *r=ctx;r->master=false;
    for (unsigned n=0;n<SWEAC_CHANNELS;n++)r->cathode[n]=true;
    return true;
}
static bool set_master(void *ctx,bool on) {((rig *)ctx)->master=on;return true;}
static bool set_channel(void *ctx,unsigned pin,bool high) {
    rig *r=ctx;
    assert(pin==0 || (pin>=6 && pin<=9));
    r->cathode[pin==0?4:pin-6]=high;
    return true;
}
static sweac_platform platform(rig *r) {
    sweac_platform h={r,clock_ms,interlocks,entropy,fixture_key,watchdog,
                     {configure,set_master,set_channel,r}};
    return h;
}
static void init(simulation *s,uint64_t now,bool key_available) {
    memset(s,0,sizeof(*s));
    s->io.now=s->io.sample_at=now;
    s->io.sample_valid=s->io.physical_enable=true;
    s->io.key_available=key_available;
    sweac_process_init(&s->process);
    assert(sweac_controller_start(&s->controller,platform(&s->io))==key_available);
    assert(!s->io.master && sweac_process_demand(&s->process)==0);
}
/* Every scheduler step first propagates any revoked demand through the
 * controller's OFF-first GPIO path, and then runs the safety tick. No phase
 * transition itself carries a permission grant. */
static void step(simulation *s) {
    sweac_process_inputs p=process_inputs(&s->io);
    sweac_process_tick(&s->process,&p,s->io.now);
    assert(s->io.now>=s->controller.last_tick_ms &&
           s->io.now-s->controller.last_tick_ms<=10u);
    assert(sweac_controller_local_request(&s->controller,
                                           sweac_process_demand(&s->process)));
    assert(sweac_controller_tick(&s->controller));
}
static void authorize(simulation *s,uint8_t mask) {
    sweac_grant g={.seq=++s->seq,.lease_ms=100,.requested_mask=mask};
    sweac_grant_mac(s->controller.key,&g,s->controller.policy.boot_nonce,g.mac);
    assert(sweac_controller_heartbeat(&s->controller,true,true));
    assert(sweac_controller_grant(&s->controller,&g));
}
static void off(const simulation *s) {
    assert(!s->io.master);
    for (unsigned n=0;n<SWEAC_CHANNELS;n++)assert(s->io.cathode[n]);
}
static void on(const simulation *s,uint8_t mask) {
    assert(s->io.master);
    for (unsigned n=0;n<SWEAC_CHANNELS;n++)
        assert(s->io.cathode[n]==((mask&(1u<<n))==0));
}
static void renew_measurement(simulation *s) {s->io.sample_at=s->io.now;}
static void run_phase(simulation *s,uint32_t duration,uint8_t mask) {
    assert(sweac_process_demand(&s->process)==mask);
    uint64_t began=s->io.now;
    for (uint32_t elapsed=10;elapsed<=duration;elapsed+=10) {
        s->io.now=began+elapsed; /* no 32-bit truncation at HAL tick wrap */
        renew_measurement(s);
        step(s);
        if (elapsed==duration) {
            off(s); /* changed phase invalidates old signed grant immediately */
            break;
        }
        if (elapsed%50==0)authorize(s,mask);
        step(s);
        on(s,mask);
    }
}
int main(void) {
    simulation s;
    init(&s,0,false); /* actual main.c has no provisioned key */
    sweac_process_inputs i=process_inputs(&s.io);
    assert(!sweac_process_start(&s.process,SWEAC_PROCESS_BOOT_PROOF,&i,0));
    assert(!sweac_process_start(&s.process,SWEAC_PROCESS_CM4_ADVICE,&i,0));
    assert(!sweac_controller_local_request(&s.controller,0x05));
    off(&s);
    init(&s,0,true); /* fixture-only key and synthetic field proof */
    i=process_inputs(&s.io);
    assert(!sweac_process_start(&s.process,SWEAC_PROCESS_CM4_ADVICE,&i,0));
    step(&s);off(&s); /* safe boot even with simulated good inputs/key */
    assert(sweac_process_start(&s.process,SWEAC_PROCESS_LOCAL,&i,0));
    step(&s);off(&s); /* process demand alone is not authorization */
    authorize(&s,0x05);step(&s);on(&s,0x05);
    s.io.now=10;step(&s);on(&s,0x05);
    for (unsigned t=20;t<=50;t+=10) {s.io.now=t;step(&s);}
    s.io.now=60; /* bounded sample goes stale without a fresh measurement */
    step(&s);off(&s);
    assert(s.process.phase==SWEAC_PROCESS_FAULT);
    renew_measurement(&s);
    i=process_inputs(&s.io);
    assert(!sweac_process_start(&s.process,SWEAC_PROCESS_CM4_ADVICE,&i,s.io.now));
    assert(sweac_process_local_reset(&s.process,&i,s.io.now));
    step(&s);off(&s); /* local reset is not an automatic restart */
    assert(sweac_process_start(&s.process,SWEAC_PROCESS_LOCAL,&i,s.io.now));
    step(&s);off(&s);
    authorize(&s,0x05);step(&s);on(&s,0x05);
    sweac_process_stop(&s.process); /* pause == fail-OFF, no retained progress */
    assert(sweac_controller_local_request(&s.controller,0));off(&s);
    s.io.now=70;renew_measurement(&s);i=process_inputs(&s.io);
    assert(!sweac_process_start(&s.process,SWEAC_PROCESS_CM4_ADVICE,&i,s.io.now));
    assert(sweac_process_start(&s.process,SWEAC_PROCESS_LOCAL,&i,s.io.now));
    step(&s);off(&s); /* cannot reuse pre-pause grant */
    authorize(&s,0x05);step(&s);on(&s,0x05);
    s.io.now=80;s.io.physical_enable=false;
    step(&s);off(&s);
    assert(s.process.phase==SWEAC_PROCESS_FAULT);
    s.io.physical_enable=true;renew_measurement(&s);
    i=process_inputs(&s.io);
    assert(!sweac_process_start(&s.process,SWEAC_PROCESS_LOCAL,
                                &i,s.io.now));
    /* A brownout/restart loses all process state and grants: no boot motion. */
    init(&s,80,true);step(&s);off(&s);
    /* Begin a fresh simulation near the 32-bit HAL millisecond rollover;
     * monotonic uint64_t must continue without resetting the phase. */
    init(&s,UINT32_MAX-99u,true);
    i=process_inputs(&s.io);
    assert(sweac_process_start(&s.process,SWEAC_PROCESS_LOCAL,&i,s.io.now));
    step(&s);off(&s);
    authorize(&s,0x05);step(&s);on(&s,0x05);
    run_phase(&s,60000u,0x05);
    assert(s.process.phase==SWEAC_PROCESS_PUMP2);
    assert(s.io.now>UINT32_MAX);
    /* Wrong phase permission must not authorize the next demand. */
    sweac_grant wrong={.seq=++s.seq,.lease_ms=100,.requested_mask=0x05};
    sweac_grant_mac(s.controller.key,&wrong,s.controller.policy.boot_nonce,wrong.mac);
    assert(!sweac_controller_grant(&s.controller,&wrong));off(&s);
    authorize(&s,0x0a);step(&s);on(&s,0x0a);
    run_phase(&s,60000u,0x0a);
    assert(s.process.phase==SWEAC_PROCESS_PUMP3);
    authorize(&s,0x10);step(&s);on(&s,0x10);
    run_phase(&s,180000u,0x10);
    assert(s.process.phase==SWEAC_PROCESS_IDLE);
    assert(s.io.watchdog_feeds>30000u);
    printf("PASS: inhibited boot, CM4 rejection, stale sample, physical disable/restart, local reset, pause/regrant, 60/60/180 s, 32-bit wrap; host GPIO only\n");
    return 0;
}
