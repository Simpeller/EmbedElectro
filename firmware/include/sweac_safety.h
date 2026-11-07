#ifndef SWEAC_SAFETY_H
#define SWEAC_SAFETY_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Portable policy engine only. The MCU HAL MUST default output enable OFF in
 * reset/brownout, provide monotonic milliseconds and call step at least each 10ms.
 * No cloud/network work is performed in this function. */
#define SWEAC_CHANNELS 5
#define SWEAC_OUTPUT_MASK ((uint8_t)((1u << SWEAC_CHANNELS) - 1u))
#define SWEAC_LEASE_MAX_MS 500u
#define SWEAC_HEARTBEAT_MAX_MS 300u

typedef struct {
    uint32_t seq;
    uint16_t lease_ms;
    uint8_t requested_mask;
    /* HMAC-SHA256(key, 24 bytes [version=1, boot_nonce[16], seq32be,
       lease16be, mask]). Grant is bound to this physical MCU boot.
       Prototype commissioning contract; keys may NOT be stored in source. */
    uint8_t mac[32];
} sweac_grant;

typedef struct {
    uint64_t last_heartbeat_ms, lease_deadline_ms;
    uint32_t last_seq;
    uint8_t approved_mask;
    /* MCU-local demand; defaults OFF. CM4 analytics must never set it. */
    uint8_t local_request_mask;
    uint8_t boot_nonce[16];
    bool rng_ready, had_heartbeat, had_grant;
} sweac_state;

typedef struct {
    bool supply_ok, sbc_ok, network_ok, authorizer_ok;
    bool sensors_fresh, levels_safe, local_enable;
} sweac_interlocks;

/* Caller MUST supply a newly generated unpredictable nonce from the MCU RNG
 * after its health checks on EVERY boot. NULL or all zero disables grants. */
void sweac_init(sweac_state *s, const uint8_t boot_nonce[16]);
/* Heartbeat only reports connectivity; cannot grant permission. Reject stale
 * or false health. The MCU must obtain these indicators over authenticated
 * channels in the final hardware integration. */
void sweac_heartbeat(sweac_state *s, uint64_t now_ms, bool sbc_ok,
                     bool network_ok);
/* Only trusted MCU-local process/physical-manual arbitration may change
 * demand. Any change revokes the old grant; zero requests safe OFF. */
void sweac_local_request(sweac_state *s, uint8_t mask);
/* Reject unknown key, invalid/replayed grant or lease > 500ms. */
bool sweac_authorize(sweac_state *s, const sweac_grant *g,
                     const uint8_t key[32], uint64_t now_ms);
/* Every failure turns off ALL outputs. Caller applies mask through a hardware
 * interlock gate, never merely through SBC GPIO or network software. */
uint8_t sweac_step(sweac_state *s, const sweac_interlocks *i, uint64_t now_ms);
void sweac_hmac_sha256(const uint8_t key[32], const uint8_t *msg, size_t len,
                       uint8_t out[32]);
void sweac_grant_mac(const uint8_t key[32], const sweac_grant *g,
                     const uint8_t boot_nonce[16],
                     uint8_t out[32]);
#endif
