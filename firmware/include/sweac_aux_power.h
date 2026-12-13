#ifndef SWEAC_AUX_POWER_H
#define SWEAC_AUX_POWER_H

#include "sweac_soft_i2c.h"

typedef enum {
    SWEAC_AUX_OFF, SWEAC_AUX_STARTUP, SWEAC_AUX_CLEAR_LATCH,
    SWEAC_AUX_CONFIGURE, SWEAC_AUX_READY, SWEAC_AUX_UPDATE, SWEAC_AUX_FAULT
} sweac_aux_power_phase;

typedef struct {
    sweac_soft_i2c *bus;
    void (*reset_asserted)(void *ctx, bool asserted);
    void *reset_ctx;
    sweac_aux_power_phase phase;
    uint32_t started_ms;
    uint8_t enabled_port, pending_port, write_mask;
    bool write_pending;
} sweac_aux_power;

/* Start with all ports off. Supply a reset callback that drives PF1 low
 * when asserted and a single-owner, initialized carrier I2C bus. */
void sweac_aux_power_start(sweac_aux_power *power, sweac_soft_i2c *bus,
                           void (*reset_asserted)(void *, bool), void *ctx,
                           uint32_t now_ms);
void sweac_aux_power_poll(sweac_aux_power *power, uint32_t now_us, uint32_t now_ms);
/* Assert expander reset and latch off until the next controller restart. */
void sweac_aux_power_inhibit(sweac_aux_power *power);
/* Explicit request only. Port 0 is all off; ports 2..6 are independent.
 * One port at a time until the aggregate carrier power budget is qualified. */
bool sweac_aux_power_request(sweac_aux_power *power, uint8_t port,
                             uint32_t now_ms);
#endif
