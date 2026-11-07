#ifndef SWEAC_TRIOS_TTURB_H
#define SWEAC_TRIOS_TTURB_H
#include <stdbool.h>
#include <stdint.h>
/* Separate, read-only TriOS TTurb-1000 profile. Manual D01-070en202607,
 * indexed ds_93df5cba69ac8cec69f7, section 13.3 (firmware >=1.0.7):
 * factory 9600 8N1, slave 40, FC03, register 1000 FNU or 1004 NTU,
 * two registers, IEEE754 float32. The manual DOES NOT state word order.
 * No HAL, field USART, DE, power switch or actuator is configured here.
 * Caller owns a single-master half-duplex bus; calls tx_done only after UART
 * transmission complete and receiver enable; must feed EVERY received byte.
 * A late identical Modbus reply has no transaction ID: this interface cannot
 * guarantee freshness against such a reply and is NEVER an interlock. */
#define SWEAC_TRIOS_SLAVE_DEFAULT 40u
#define SWEAC_TRIOS_BAUD 9600u
#define SWEAC_TRIOS_GAP_MS 4u /* 3.5 x 10 bits / 9600 = 3.646 ms */
#define SWEAC_TRIOS_TIMEOUT_MS 300u /* chosen bounded local TX/response deadline */
#define SWEAC_TRIOS_RETRY_QUIET_MS 300u /* chosen late-response quarantine */
#define SWEAC_TRIOS_MIN_INTERVAL_MS 3000u /* manual measuring interval >=3 s */
#define SWEAC_TRIOS_MAX_INTERVAL_MS 86400000u /* register 101: 86400 s */
#define SWEAC_TRIOS_DIAGNOSTIC_INTERVAL_MS 3000u /* chosen standalone limit */
#define SWEAC_TRIOS_MAX_TURBIDITY 1000.0f /* TTurb-1000 nominal range */
typedef enum { SWEAC_TRIOS_ORDER_UNKNOWN=0, SWEAC_TRIOS_HIGH_WORD_FIRST,
               SWEAC_TRIOS_LOW_WORD_FIRST } sweac_trios_order;
typedef enum { SWEAC_TRIOS_FNU=0, SWEAC_TRIOS_NTU=1 } sweac_trios_unit;
typedef enum { SWEAC_TRIOS_IDLE=0, SWEAC_TRIOS_TX, SWEAC_TRIOS_RX } sweac_trios_phase;
typedef enum {
    SWEAC_TRIOS_UNPROVISIONED=0, SWEAC_TRIOS_CALIBRATION_MISSING,
    SWEAC_TRIOS_BUSY, SWEAC_TRIOS_STALE, SWEAC_TRIOS_OK,
    SWEAC_TRIOS_DISCONNECTED, SWEAC_TRIOS_CRC, SWEAC_TRIOS_EXCEPTION,
    SWEAC_TRIOS_INVALID_FLOAT, SWEAC_TRIOS_RANGE, SWEAC_TRIOS_ADDRESS,
    SWEAC_TRIOS_FUNCTION, SWEAC_TRIOS_LENGTH, SWEAC_TRIOS_FRAMING,
    SWEAC_TRIOS_DIAGNOSTIC_REQUIRED, SWEAC_TRIOS_SENSOR_FAULT
} sweac_trios_status;
/* Values in manual §13.3 chunk 0070 are described as numbers of errors and
 * warnings, yet chunk 0072 names error bits. Return uint16_t words RAW: do
 * not infer counts, bit fields, severity, or active calibration from them. */
typedef struct {
    uint16_t permanent_errors, temporary_errors;
    uint16_t permanent_warnings, temporary_warnings;
    uint32_t observed_ms;
} sweac_trios_diagnostics;
typedef enum { SWEAC_TRIOS_SENSOR_UNKNOWN=0, SWEAC_TRIOS_SENSOR_CLEAR,
               SWEAC_TRIOS_SENSOR_WARNING, SWEAC_TRIOS_SENSOR_ERROR } sweac_trios_sensor_state;
typedef enum { SWEAC_TRIOS_CAL_UNKNOWN=0 } sweac_trios_calibration_state;
typedef enum { SWEAC_TRIOS_READ_MEASUREMENT=0, SWEAC_TRIOS_READ_DIAGNOSTICS } sweac_trios_read_kind;
typedef struct {
    uint8_t slave; /* 1..247; factory 40 is not necessarily commissioned value */
    sweac_trios_unit unit;
    sweac_trios_order order;
    uint32_t measurement_interval_ms; /* verified self-trigger interval, not poll guess */
    bool firmware_1_0_7_or_newer_verified;
    bool word_order_verified; /* against version-matched manufacturer/example frames */
    bool interval_verified; /* actual running interval AND self-trigger confirmed */
    bool calibration_verified; /* installed sensor calibration/maintenance confirmed */
} sweac_trios_profile;
typedef struct {
    sweac_trios_profile profile;
    sweac_trios_phase phase;
    sweac_trios_read_kind read_kind;
    sweac_trios_status status;
    uint8_t rx[13], rx_len, exception_code, consecutive_timeouts;
    uint32_t started_ms, last_byte_ms, last_bus_ms, last_request_ms, sample_ms;
    uint32_t last_diagnostic_request_ms;
    float sample;
    sweac_trios_diagnostics diagnostics;
    bool bus_seen, requested, valid, quarantine, diagnostic_pending, diagnostic_valid;
    bool diagnostic_requested;
} sweac_trios_tturb;
/* Initialize CLOSED; only explicit provision with all verification flags and
 * qualified word order, interval and calibration allows any request. Calling
 * provision resets all in-flight state and discards old measurements. */
void sweac_trios_init(sweac_trios_tturb *s);
bool sweac_trios_provision(sweac_trios_tturb *s, const sweac_trios_profile *p);
/* Pure request generation permits OFFLINE protocol tests; does not send/probe.
 * Never emits FC06 or any write. Checks address/unit but not qualification. */
bool sweac_trios_build_read(uint8_t slave, sweac_trios_unit unit, uint8_t out[8]);
/* FC03 5003..5006, four read-only Uint16 words. No calibration readback:
 * 6001/6010 are RESERVED, coefficients/timestamps are 32-bit with undocumented
 * register word order; neither establishes calibration validity. */
bool sweac_trios_build_diagnostics(uint8_t slave, uint8_t out[8]);
/* Schedule after interval, timeout and quiet gap. begin returns false and
 * sets BUSY for an outstanding request or too-early call; no bytes emitted.
 * Once begun, caller must send exactly the 8 generated bytes or abort. */
bool sweac_trios_begin(sweac_trios_tturb *s, uint32_t now_ms, uint8_t out[8]);
/* Request diagnostics after measurement: numeric get remains unavailable until
 * a fresh matching diagnostic response reports BOTH error words zero. This
 * request is independent of the >=3s measurement scheduling interval. */
bool sweac_trios_begin_diagnostics(sweac_trios_tturb *s,uint32_t now_ms,uint8_t out[8]);
void sweac_trios_tx_done(sweac_trios_tturb *s, uint32_t now_ms);
void sweac_trios_rx_byte(sweac_trios_tturb *s, uint8_t byte, uint32_t now_ms);
void sweac_trios_abort(sweac_trios_tturb *s, uint32_t now_ms);
void sweac_trios_poll(sweac_trios_tturb *s, uint32_t now_ms);
/* Returns false for any fault; leaves *out untouched. Never decode without
 * an explicitly verified word-order profile, and never infer order by range. */
bool sweac_trios_get(sweac_trios_tturb *s, uint32_t now_ms, float *out);
/* Valid response only; warnings and error words are exposed even when numeric
 * get is blocked. Invalid/stale/failed diagnostics => SENSOR_UNKNOWN. */
bool sweac_trios_get_diagnostics(sweac_trios_tturb *s,uint32_t now_ms,
                                 sweac_trios_diagnostics *out);
sweac_trios_sensor_state sweac_trios_sensor_status(sweac_trios_tturb *s,uint32_t now_ms);
sweac_trios_calibration_state sweac_trios_calibration_status(const sweac_trios_tturb *s);
#endif
