#include "sweac_ssr.h"
#include "sweac_board_pins.h"
#include <string.h>

static bool gpio_valid(const sweac_ssr_driver *d) {
    return d && d->gpio.write_pa8 && d->gpio.write_pc;
}
/* Channel map in sweac_board_pins.h: 0 Pump1 PC6/J24, 1 Pump2 PC7/J25,
 * 2 Valve1 PC8/J35, 3 Valve2 PC9/J36, 4 Pump3 PC0/J26 (PC10 is RS-485 TX).
 * J34 is the separate, currently unsafe-to-cross-plug service connector. */
static unsigned channel_pin(unsigned index) { return SWEAC_SSR_CHANNEL_PC_PIN(index); }
bool sweac_ssr_emergency_off(sweac_ssr_driver *d) {
    if (!gpio_valid(d)) return false;
    /* An OFF transition must remove master power before changing any channel.
     * Do not stop attempting to revoke the other channels after one failure. */
    bool ok=d->gpio.write_pa8(d->gpio.context, false);
    for (unsigned j=0;j<SWEAC_CHANNELS;j++)
        if (!d->gpio.write_pc(d->gpio.context, channel_pin(j), true)) ok=false;
    d->commanded_mask=0;
    return ok;
}
bool sweac_ssr_init(sweac_ssr_driver *d, sweac_ssr_gpio gpio) {
    if (!d) return false;
    memset(d,0,sizeof(*d));
    if (!gpio.configure_safe || !gpio.write_pa8 || !gpio.write_pc) return false;
    d->gpio=gpio;
    if (!gpio.configure_safe(gpio.context)) {
        sweac_ssr_emergency_off(d);
        return false;
    }
    if (!sweac_ssr_emergency_off(d)) return false;
    d->initialized=true;
    return true;
}
bool sweac_ssr_update(sweac_ssr_driver *d, sweac_state *policy,
                      const sweac_interlocks *interlocks, uint64_t now_ms) {
    if (!gpio_valid(d) || !d->initialized) return false;
    uint8_t next=sweac_step(policy,interlocks,now_ms);
    if (!next) {
        return sweac_ssr_emergency_off(d);
    }
    /* A still-valid lease for an unchanged mask needs no GPIO transition.
     * Reopening the master once per 1-ms controller tick would pulse the
     * external SSR inputs at 1 kHz. Every tick still re-evaluates interlocks
     * and expires the grant above; mask changes still use OFF-first ordering. */
    if (next==d->commanded_mask) return true;
    /* Atomic authorization is applied only after all cathodes are set.
     * Turn the master OFF even if the previous mask was already nonzero, so
     * switching channels cannot transiently energize an unapproved input. */
    if (!d->gpio.write_pa8(d->gpio.context,false)) goto fault;
    for (unsigned j=0;j<SWEAC_CHANNELS;j++)
        if (!d->gpio.write_pc(d->gpio.context,channel_pin(j),!(next&(1u<<j)))) goto fault;
    if (!d->gpio.write_pa8(d->gpio.context,true)) goto fault;
    d->commanded_mask=next;
    return true;
fault:
    /* Revoke the policy as well: a later successful GPIO write must require
     * a fresh authenticated grant, not replay the prior authorization. */
    if (policy) {policy->had_grant=false;policy->approved_mask=0;}
    sweac_ssr_emergency_off(d);
    return false;
}
