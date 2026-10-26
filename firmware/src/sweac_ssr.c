#include "sweac_ssr.h"
#include <string.h>

static bool gpio_valid(const sweac_ssr_driver *d) {
    return d && d->gpio.write_pa8 && d->gpio.write_pc;
}
bool sweac_ssr_emergency_off(sweac_ssr_driver *d) {
    if (!gpio_valid(d)) return false;
    /* An OFF transition must remove master power before changing any channel.
     * Do not stop attempting to revoke the other channels after one failure. */
    bool ok=d->gpio.write_pa8(d->gpio.context, false);
    for (unsigned j=0;j<SWEAC_CHANNELS;j++)
        if (!d->gpio.write_pc(d->gpio.context, 6u+j, true)) ok=false;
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
    /* Atomic authorization is applied only after all cathodes are set.
     * Turn the master OFF even if the previous mask was already nonzero, so
     * switching channels cannot transiently energize an unapproved input. */
    if (!d->gpio.write_pa8(d->gpio.context,false)) goto fault;
    for (unsigned j=0;j<SWEAC_CHANNELS;j++)
        if (!d->gpio.write_pc(d->gpio.context,6u+j,!(next&(1u<<j)))) goto fault;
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
