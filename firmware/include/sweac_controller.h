#ifndef SWEAC_CONTROLLER_H
#define SWEAC_CONTROLLER_H
#include "sweac_safety.h"
#include "sweac_ssr.h"

/* No fallback health values: platform must measure input rail, sensors and local
 * enable separately; a failed acquisition cannot accidentally mean healthy.
 * This is a prototype policy runner, not a commissioned sensor/permission driver. */
typedef struct {
    void *context;
    uint64_t (*monotonic_ms)(void *context);
    bool (*read_interlocks)(void *context, sweac_interlocks *out);
    bool (*entropy_nonce)(void *context, uint8_t out[16]);
    bool (*load_key)(void *context, uint8_t out[32]);
    bool (*feed_watchdog)(void *context);
    sweac_ssr_gpio gpio;
} sweac_platform;

typedef struct {
    sweac_platform hw;
    sweac_state policy;
    sweac_ssr_driver ssr;
    uint8_t key[32];
    uint64_t last_tick_ms;
    bool started;
    bool fault;
} sweac_controller;

/* Startup ALWAYS preloads all output latches OFF before accepting authorization.
 * On missing entropy/key/device measurement, startup fails and stays OFF. */
bool sweac_controller_start(sweac_controller *c, sweac_platform hw);
/* Call at intervals <=10ms; a missed deadline latches a fault until reboot.
 * Hardware watchdog must independently reset the MCU on a stalled call.
 * Return true only for a successfully serviced control iteration. */
bool sweac_controller_tick(sweac_controller *c);
/* MCU-local validated process demand, never an RPC/CM4 interface. Changing
 * phases or stopping revokes the signed grant and cuts PA8 immediately.
 * Caller must verify real measurements, physical enable and process limits. */
bool sweac_controller_local_request(sweac_controller *c, uint8_t mask);
/* Link events are not intrinsically authenticated. Production transport must
 * authenticate health and grants; invoke only after verifying the peer. */
bool sweac_controller_heartbeat(sweac_controller *c, bool sbc, bool network);
bool sweac_controller_grant(sweac_controller *c, const sweac_grant *grant);
#endif
