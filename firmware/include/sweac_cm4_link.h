#ifndef SWEAC_CM4_LINK_H
#define SWEAC_CM4_LINK_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "sweac_aux_trigger.h"

/* Untrusted, RECEIVE-ONLY CM4 transport. No authenticated commands, output
 * setters, key exchange, grants, or hardware transmit API exist. Even valid frames are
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
#define SWEAC_CM4_ACQUISITION_PAYLOAD 34u
#define SWEAC_CM4_ACQUISITION_WIRE_BYTES (11u + SWEAC_CM4_ACQUISITION_PAYLOAD)

typedef struct {
    uint64_t acquisition_id, timestamp_ms; /* STM32 monotonic, not UTC */
    uint32_t raw, calibration_id;
    int32_t value_milli; /* in the documented sensor-specific unit */
    uint16_t flags;
    uint8_t sensor_id;
    bool valid;
} sweac_cm4_acquisition;

/* Build a v1 telemetry frame without touching UART or accepting commands.
 * Payload: 'A', schema 1, sensor ID, validity (0/1), flags LE16, acquisition
 * ID LE64, monotonic ms LE64, raw LE32, calibration ID LE32, milli-value
 * LE32 (two's complement; zero if invalid or no calibration ID). */
size_t sweac_cm4_encode_acquisition(uint8_t *wire, size_t capacity,
    uint32_t sequence, const sweac_cm4_acquisition *sample);

#define SWEAC_CM4_AUX_EVENT_PAYLOAD 21u
#define SWEAC_CM4_AUX_EVENT_WIRE_BYTES (11u + SWEAC_CM4_AUX_EVENT_PAYLOAD)

/* Telemetry payload 'E', schema 1, port, logical edge, destinations,
 * event ID LE64, and STM32 monotonic edge timestamp LE64. */
size_t sweac_cm4_encode_aux_event(uint8_t *wire, size_t capacity,
    uint32_t sequence, const sweac_aux_trigger_event *event);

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
