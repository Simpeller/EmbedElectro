#include "sweac_controller.h"
#include <string.h>

static bool stop(sweac_controller *c) {
    if (!c) return false;
    c->fault=true;
    c->policy.had_grant=false;
    c->policy.approved_mask=0;
    /* If GPIO access fails, do not feed watchdog. External passive biases and
       hardware watchdog/BOR are necessary for a real stuck-pin fault. */
    (void)sweac_ssr_emergency_off(&c->ssr);
    return false;
}
bool sweac_controller_start(sweac_controller *c, sweac_platform hw) {
    if (!c) return false;
    memset(c,0,sizeof(*c));
    c->hw=hw;
    if (!sweac_ssr_init(&c->ssr,hw.gpio)) return stop(c);
    if (!hw.monotonic_ms || !hw.read_interlocks || !hw.entropy_nonce ||
        !hw.load_key || !hw.feed_watchdog) return stop(c);
    uint8_t nonce[16]={0};
    if (!hw.entropy_nonce(hw.context,nonce) || !hw.load_key(hw.context,c->key))
        return stop(c);
    sweac_init(&c->policy,nonce);
    memset(nonce,0,sizeof(nonce));
    if (!c->policy.rng_ready) return stop(c);
    c->last_tick_ms=hw.monotonic_ms(hw.context);
    c->started=true;
    return true;
}
bool sweac_controller_tick(sweac_controller *c) {
    if (!c || !c->started || c->fault) return stop(c);
    uint64_t now=c->hw.monotonic_ms(c->hw.context);
    if (now<c->last_tick_ms || now-c->last_tick_ms>10u) return stop(c);
    sweac_interlocks health={0};
    if (!c->hw.read_interlocks(c->hw.context,&health)) return stop(c);
    /* Sample again: an unexpectedly blocking driver must never let a stale
       health reading activate an output or keep a watchdog satisfied. */
    now=c->hw.monotonic_ms(c->hw.context);
    if (now<c->last_tick_ms || now-c->last_tick_ms>10u) return stop(c);
    c->last_tick_ms=now;
    if (!sweac_ssr_update(&c->ssr,&c->policy,&health,now)) return stop(c);
    /* Feed on serviced safe-state iterations, including network-loss OFF. */
    if (!c->hw.feed_watchdog(c->hw.context)) return stop(c);
    return true;
}
bool sweac_controller_local_request(sweac_controller *c,uint8_t mask) {
    if (!c || !c->started || c->fault) return false;
    uint64_t now=c->hw.monotonic_ms(c->hw.context);
    if (now<c->last_tick_ms || now-c->last_tick_ms>10u) return stop(c);
    if (mask&(uint8_t)~SWEAC_OUTPUT_MASK) {
        sweac_local_request(&c->policy,0);
        if (!sweac_ssr_emergency_off(&c->ssr)) return stop(c);
        return false;
    }
    bool changed=mask!=c->policy.local_request_mask;
    sweac_local_request(&c->policy,mask);
    if ((changed || !mask) && !sweac_ssr_emergency_off(&c->ssr))
        return stop(c);
    return true;
}
bool sweac_controller_heartbeat(sweac_controller *c, bool sbc, bool network) {
    if (!c || !c->started || c->fault) return false;
    uint64_t now=c->hw.monotonic_ms(c->hw.context);
    if (now<c->last_tick_ms || now-c->last_tick_ms>10u) return stop(c);
    sweac_heartbeat(&c->policy,now,sbc,network);
    if (!sbc || !network) return sweac_ssr_emergency_off(&c->ssr) ? true : stop(c);
    return true;
}
bool sweac_controller_grant(sweac_controller *c,const sweac_grant *g) {
    if (!c || !c->started || c->fault) return false;
    uint64_t now=c->hw.monotonic_ms(c->hw.context);
    if (now<c->last_tick_ms || now-c->last_tick_ms>10u) return stop(c);
    if (sweac_authorize(&c->policy,g,c->key,now)) return true;
    /* A failed or replayed permission is not allowed to leave a previous
     * grant energizing outputs. Fresh authentication is required to restart;
     * a failed GPIO write escalates to the latched watchdog fault. */
    c->policy.had_grant=false;
    c->policy.approved_mask=0;
    if (!sweac_ssr_emergency_off(&c->ssr)) return stop(c);
    return false;
}
