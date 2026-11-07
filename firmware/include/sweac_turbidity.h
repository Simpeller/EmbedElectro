#ifndef SWEAC_TURBIDITY_H
#define SWEAC_TURBIDITY_H
#include <stdbool.h>
#include <stdint.h>
/* S-DTS210-01 User Manual V1.0, indexed ds_2c01be6d3c9cb2e33694,
 * sections 2, 5.1 and 5.3. 9600 baud, 8N1, slave 50 (0x32) at factory
 * default, function 03, holding register 0x0101, one unsigned word, NTU*10.
 * Read-only commissioning sensor, NEVER an authorization or interlock.
 * Caller must provide a monotonic ms clock and an isolated half-duplex port.
 * No UART/DE hardware is configured by this portable module. Modbus RTU has
 * NO transaction identifier: a valid late reply to an older identical query
 * cannot be distinguished from a new reply. Enforce single-master ownership,
 * idle quiet time and retries; do not use this channel for safety decisions. */
#define SWEAC_TURBIDITY_SLAVE_DEFAULT 50u
#define SWEAC_TURBIDITY_MAX_TENTHS_NTU 10000u /* manual: 0..1000.0 NTU */
#define SWEAC_TURBIDITY_REPLY_TIMEOUT_MS 200u /* engineering choice */
#define SWEAC_TURBIDITY_FRESH_MS 1000u /* engineering choice; independent from authorization */
#define SWEAC_TURBIDITY_GAP_MS 4u /* >=3.5 characters at 9600/8N1 */
#define SWEAC_TURBIDITY_RETRY_QUIET_MS 200u /* avoid late frames after timeout */
typedef enum {
    SWEAC_TURBIDITY_IDLE,
    SWEAC_TURBIDITY_TRANSMITTING,
    SWEAC_TURBIDITY_RECEIVING
} sweac_turbidity_phase;
typedef enum {
    SWEAC_TURBIDITY_NONE,
    SWEAC_TURBIDITY_OK,
    SWEAC_TURBIDITY_TIMEOUT,
    SWEAC_TURBIDITY_CRC,
    SWEAC_TURBIDITY_ADDRESS,
    SWEAC_TURBIDITY_FUNCTION,
    SWEAC_TURBIDITY_EXCEPTION,
    SWEAC_TURBIDITY_LENGTH,
    SWEAC_TURBIDITY_RANGE,
    SWEAC_TURBIDITY_FRAMING
} sweac_turbidity_result;
typedef struct {
    uint8_t slave;
    uint8_t rx[7];
    uint8_t rx_len;
    uint32_t started_ms, last_byte_ms, last_bus_ms, value_at_ms;
    uint16_t tenths_ntu;
    sweac_turbidity_phase phase;
    sweac_turbidity_result result;
    bool valid, bus_seen, quiet_after_error;
} sweac_turbidity;
/* Valid slave address 1..247; zero initializes to default 50. */
void sweac_turbidity_init(sweac_turbidity *s, uint8_t slave);
/* Call even while idle to record late bytes and prevent their reuse; any idle
 * traffic invalidates an old sample and postpones a subsequent request. */
void sweac_turbidity_rx(sweac_turbidity *s, uint8_t byte, uint32_t now_ms);
/* Begin only when idle and the RS485 bus has been quiet sufficiently long.
 * Returns an eight-byte request; caller asserts DE, transmits all 8 bytes,
 * waits for UART TC (not merely TXE), then deasserts DE and calls tx_done.
 * On TX error, call abort. Never mix another Modbus master on this bus. */
bool sweac_turbidity_begin(sweac_turbidity *s, uint32_t now_ms, uint8_t out[8]);
void sweac_turbidity_tx_done(sweac_turbidity *s, uint32_t now_ms);
void sweac_turbidity_abort(sweac_turbidity *s, uint32_t now_ms);
/* Poll at least once every 10ms and before consuming a measurement. */
void sweac_turbidity_poll(sweac_turbidity *s, uint32_t now_ms);
/* True only for a CRC-checked, in-range response to the current request,
 * younger than max age.  The API never gates pumps, SSR or UV. */
bool sweac_turbidity_get(sweac_turbidity *s, uint32_t now_ms,
                         uint16_t *tenths_ntu);
#endif
