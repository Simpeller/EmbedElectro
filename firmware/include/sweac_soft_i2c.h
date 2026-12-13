#ifndef SWEAC_SOFT_I2C_H
#define SWEAC_SOFT_I2C_H
#include <stdbool.h>
#include <stdint.h>
#include "sweac_board_pins.h"

/* Single-owner GPIO two-wire bus, PB10=SCL/PB11=SDA. Callbacks drive LOW
 * (true) or RELEASE (false) and sample actual pin levels, never output HIGH.
 * External pullups are mandatory. All callbacks must be nonblocking and must
 * not reconfigure pins. poll() executes ONE state transition, no delay loops.
 * now_us is a free-running 1 MHz, uint32_t hardware timer; now_ms is the
 * controller's monotonic 32-bit millisecond tick. Call poll continuously
 * between controller ticks, NOT from an ISR or read_interlocks callback.
 * Nominal 5us setup/high/low, stretching <=500us per SCL rise, overall 8ms
 * transaction deadline; excessive scheduler stalls invalidate the reading.
 * No multisource arbitration or bus-power isolation: one MCU master only.
 */
typedef struct {
    void *ctx;
    void (*scl_low)(void *ctx, bool low);
    void (*sda_low)(void *ctx, bool low);
    bool (*scl_high)(void *ctx);
    bool (*sda_high)(void *ctx);
} sweac_soft_i2c_io;

typedef enum {
    SWEAC_I2C_OK, SWEAC_I2C_NOT_READY, SWEAC_I2C_NACK,
    SWEAC_I2C_STUCK_SCL, SWEAC_I2C_STUCK_SDA,
    SWEAC_I2C_COLLISION, SWEAC_I2C_DEADLINE, SWEAC_I2C_BAD_SAMPLE
} sweac_i2c_error;
typedef enum { SWEAC_I2C_TEMP, SWEAC_I2C_EEPROM, SWEAC_I2C_AUX_WRITE } sweac_i2c_operation;
typedef enum {
    SWEAC_BUS_IDLE, SWEAC_BUS_START_RELEASE, SWEAC_BUS_START_EDGE,
    SWEAC_BUS_START_LOW, SWEAC_BUS_BIT_SETUP, SWEAC_BUS_BIT_RAISE,
    SWEAC_BUS_BIT_SAMPLE, SWEAC_BUS_BIT_LOWER, SWEAC_BUS_RESTART_RELEASE,
    SWEAC_BUS_RESTART_RAISE, SWEAC_BUS_RESTART_EDGE,
    SWEAC_BUS_STOP_PREP, SWEAC_BUS_STOP_RAISE, SWEAC_BUS_STOP_EDGE,
    SWEAC_BUS_STOP_VERIFY, SWEAC_BUS_RECOVERY_LOW,
    SWEAC_BUS_RECOVERY_RAISE, SWEAC_BUS_RECOVERY_HIGH
} sweac_bus_phase;
typedef struct {
    sweac_soft_i2c_io io;
    sweac_bus_phase phase;
    sweac_i2c_operation operation;
    sweac_i2c_error last_error;
    uint8_t tx[4], rx[2];
    uint8_t tx_count, pre_read_count, tx_index, rx_index, bit, byte;
    uint8_t recovery_clocks;
    uint32_t started_us, deadline_us, stretch_us, last_temp_ms, next_temp_ms;
    uint16_t eeprom_address;
    int32_t temperature_milli_c; /* electronics PCB temperature, NOT water */
    uint8_t eeprom_byte;
    bool initialized, reading, ack, temperature_valid, eeprom_valid, aux_write_done;
} sweac_soft_i2c;

/* No measurement at startup. Begin TMP102 read after a 20ms power-on guard
 * (>15ms maximum first conversion in TI TMP102 datasheet section 5.5).
 * If bus is busy/faulty, no result is fabricated. No EEPROM writes exist.
 * EEPROM read starts only on explicit request, at most 1 byte, 0..0x7fff.
 */
bool sweac_soft_i2c_init(sweac_soft_i2c *bus, sweac_soft_i2c_io io,
                         uint32_t now_ms);
void sweac_soft_i2c_poll(sweac_soft_i2c *bus, uint32_t now_us,
                         uint32_t now_ms);
bool sweac_soft_i2c_eeprom_read(sweac_soft_i2c *bus, uint16_t address,
                                uint32_t now_us, uint32_t now_ms);
/* TCA9539 port-0 writes share the same nonblocking bus. Completion is
 * signaled even on failure; last_error is valid when aux_write_done is true. */
bool sweac_soft_i2c_aux_write(sweac_soft_i2c *bus, uint8_t reg, uint8_t value,
                              uint32_t now_us, uint32_t now_ms);
/* Both loss of recent communication and any failed sample fail closed. */
bool sweac_soft_i2c_temperature_fresh(const sweac_soft_i2c *bus,
                                     uint32_t now_ms);
#endif
