#include "sweac_aux_power.h"

#define OUTPUT_PORT_0 2u
#define CONFIG_PORT_0 6u
#define CONFIG_ENABLES_OUTPUT 0xe0u
#define WRITE_DEADLINE_MS 25u

void sweac_aux_power_inhibit(sweac_aux_power *p) {
    if (!p || !p->reset_asserted) return;
    p->reset_asserted(p->reset_ctx,true);
    p->enabled_port=0u;
    p->phase=SWEAC_AUX_FAULT;
}

void sweac_aux_power_start(sweac_aux_power *p,sweac_soft_i2c *bus,
                           void (*reset_asserted)(void *,bool),void *ctx,
                           uint32_t ms) {
    if (!p) return;
    *p=(sweac_aux_power){.bus=bus,.reset_asserted=reset_asserted,
                         .reset_ctx=ctx,.started_ms=ms};
    if (!reset_asserted) return;
    reset_asserted(ctx,true);
    if (bus && bus->initialized) p->phase=SWEAC_AUX_STARTUP;
}

bool sweac_aux_power_request(sweac_aux_power *p,uint8_t port,uint32_t ms) {
    if (!p || p->phase!=SWEAC_AUX_READY || (port && (port<2u || port>6u)))
        return false;
    if (port && !sweac_soft_i2c_temperature_fresh(p->bus,ms)) return false;
    if (p->enabled_port==port) return true;
    p->pending_port=port;
    p->write_mask=p->enabled_port || !port ? 0u : (uint8_t)(1u<<(port-2u));
    p->started_ms=ms;
    p->phase=SWEAC_AUX_UPDATE;
    return true;
}

void sweac_aux_power_poll(sweac_aux_power *p,uint32_t us,uint32_t ms) {
    if (!p || p->phase==SWEAC_AUX_OFF) return;
    if (p->phase==SWEAC_AUX_FAULT) {
        if (p->write_pending && p->bus->aux_write_done) {
            p->bus->aux_write_done=false;
            p->write_pending=false;
        }
        return;
    }
    if (p->phase==SWEAC_AUX_READY) {
        if (p->enabled_port && !sweac_soft_i2c_temperature_fresh(p->bus,ms))
            sweac_aux_power_inhibit(p);
        return;
    }
    if ((uint32_t)(ms-p->started_ms)>WRITE_DEADLINE_MS) {
        sweac_aux_power_inhibit(p);
        return;
    }
    if (p->phase==SWEAC_AUX_STARTUP) {
        if ((uint32_t)(ms-p->started_ms)<1u) return;
        p->reset_asserted(p->reset_ctx,false);
        p->phase=SWEAC_AUX_CLEAR_LATCH;
        return;
    }
    if (!p->write_pending) {
        const bool configure=p->phase==SWEAC_AUX_CONFIGURE;
        p->write_pending=sweac_soft_i2c_aux_write(p->bus,
            configure ? CONFIG_PORT_0 : OUTPUT_PORT_0,
            configure ? CONFIG_ENABLES_OUTPUT : p->write_mask,us,ms);
        return;
    }
    if (!p->bus->aux_write_done) return;
    p->bus->aux_write_done=false;
    p->write_pending=false;
    if (p->bus->last_error!=SWEAC_I2C_OK) {sweac_aux_power_inhibit(p); return;}
    if (p->phase==SWEAC_AUX_CLEAR_LATCH) {
        p->phase=SWEAC_AUX_CONFIGURE;
    } else if (p->phase==SWEAC_AUX_UPDATE) {
        if (!p->write_mask && p->pending_port) {
            p->enabled_port=0u;
            p->write_mask=(uint8_t)(1u<<(p->pending_port-2u));
            return;
        }
        p->enabled_port=p->pending_port;
        p->phase=SWEAC_AUX_READY;
    } else {
        p->phase=SWEAC_AUX_READY;
    }
}
