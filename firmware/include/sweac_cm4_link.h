#ifndef SWEAC_CM4_LINK_H
#define SWEAC_CM4_LINK_H
#include <stdbool.h>
#include <stdint.h>

/* Untrusted, RECEIVE-ONLY CM4 transport. No authenticated commands, output
 * setters, key exchange, grants, or transmit API exist. Even valid frames are
 * advisory data and must never be passed to sweac_controller interlocks.
 * Wire (8N1, 115200): A5 5A | version=01 | kind | length | sequence LE32 |
 * payload[length] | CRC16 CCITT-FALSE LE16. CRC covers version through payload
 * (polynomial 1021, init FFFF, no reflection or final XOR). No escaping.
 * Kind 01: opaque telemetry, length 1..48; kind 02: read-only status request,
 * length 0 (counted only, no reply/side effect). All other kinds rejected.
 * Sequence numbers strictly advance modulo 2^32, with half-range ordering;
 * freshness expires after 1000 ms, but expiration does NOT reset replay state.
 * Restarting the MCU resets replay state: no trust or authorization derives
 * from the received sequence. CRC detects noise, NOT adversarial forgery.
 */
#define SWEAC_CM4_MAX_PAYLOAD 48u
#define SWEAC_CM4_MAX_RX_PER_POLL 32u
#define SWEAC_CM4_INTERBYTE_MS 50u
#define SWEAC_CM4_STALE_MS 1000u
#define SWEAC_CM4_TELEMETRY 1u
#define SWEAC_CM4_STATUS_REQUEST 2u

typedef struct {
    uint8_t state, kind, length, index;
    uint8_t payload[SWEAC_CM4_MAX_PAYLOAD];
    uint8_t seq_bytes[4];
    uint16_t crc, wire_crc;
    uint32_t last_byte_ms, last_accepted_ms, last_telemetry_ms, last_sequence;
    bool have_byte, have_sequence, telemetry_valid;
    uint8_t telemetry[SWEAC_CM4_MAX_PAYLOAD], telemetry_length;
    uint32_t telemetry_sequence;
    uint32_t accepted_telemetry, status_requests, rejected, timeouts, overruns;
} sweac_cm4_link;

typedef struct {
    bool (*rx_byte)(void *ctx, uint8_t *byte);
    bool (*fault)(void *ctx); /* acknowledge hardware error and discard byte */
    void *ctx;
} sweac_cm4_link_io;

void sweac_cm4_link_init(sweac_cm4_link *link);
/* Feed one byte with its timestamp (also used for host-only fuzz/tests). */
void sweac_cm4_link_rx(sweac_cm4_link *link, uint8_t byte, uint32_t now_ms);
/* Bounded polling: at most 32 bytes. A remaining ready byte indicates a
 * flood; drop that byte, reset partial frame, and return immediately. */
void sweac_cm4_link_poll(sweac_cm4_link *link, sweac_cm4_link_io io,
                         uint32_t now_ms);
bool sweac_cm4_link_telemetry_fresh(sweac_cm4_link *link, uint32_t now_ms);
#endif
