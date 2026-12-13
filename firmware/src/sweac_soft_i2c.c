#include "sweac_soft_i2c.h"
#include <string.h>

/* TI TMP102 SBOS397I: ADD0=GND => 0x48, pointer 0 = temperature;
 * 2 bytes MSB first, 12-bit two's complement in bits 15..4, EM=0.
 * Microchip AT24C256C DS20006042C: A0..A2=GND => 0x50; random read
 * uses TWO word-address bytes (high first), repeated START, then read.
 * Only the pointer/address bytes are written: NO configuration or EEPROM
 * programming. Chip select/CRC/record validity are NOT inferred from a
 * one-byte read. SCL/SDA have board-mounted 4.7k pullups to V3V3.
 */
#define HALF_CYCLE_US       5u
#define MAX_STRETCH_US    500u
#define MAX_OPERATION_US 8000u
#define TEMP_PERIOD_MS    250u
#define TEMP_FRESH_MS     500u

static bool due(uint32_t now, uint32_t deadline) {
    return (int32_t)(now-deadline)>=0;
}
static void release_bus(sweac_soft_i2c *b) {
    b->io.sda_low(b->io.ctx,false);
    b->io.scl_low(b->io.ctx,false);
}
/* Hard abort never waits for a broken or low SCL. GPIO latches are RELEASED
 * even if external wiring keeps the bus low; failed measurements invalidate
 * the sensor immediately. Retry only on the next sensor schedule. */
static void abort_bus(sweac_soft_i2c *b, sweac_i2c_error why,
                      uint32_t now_ms) {
    release_bus(b);
    b->last_error=why;
    b->phase=SWEAC_BUS_IDLE;
    if (b->operation==SWEAC_I2C_TEMP) {
        b->temperature_valid=false;
        b->next_temp_ms=now_ms+TEMP_PERIOD_MS;
    } else if (b->operation==SWEAC_I2C_EEPROM) b->eeprom_valid=false;
    else b->aux_write_done=true;
}
static void stop_begin(sweac_soft_i2c *b) {
    b->phase=SWEAC_BUS_STOP_PREP;
}
static void start_operation(sweac_soft_i2c *b,sweac_i2c_operation op,
                            uint16_t address,uint32_t now_us) {
    b->operation=op;
    b->reading=false;
    b->rx_index=b->tx_index=b->bit=b->byte=0;
    b->recovery_clocks=0;
    b->last_error=SWEAC_I2C_OK;
    b->started_us=now_us;
    b->stretch_us=now_us;
    b->deadline_us=now_us+HALF_CYCLE_US;
    b->phase=SWEAC_BUS_START_RELEASE;
    if (op==SWEAC_I2C_TEMP) {
        b->tx[0]=(uint8_t)(SWEAC_TMP102_ADDR_7BIT<<1);
        b->tx[1]=0u; /* TMP102 temperature pointer, not a config write */
        b->tx[2]=(uint8_t)((SWEAC_TMP102_ADDR_7BIT<<1)|1u);
        b->pre_read_count=2u;b->tx_count=3u;
    } else if (op==SWEAC_I2C_EEPROM) {
        b->eeprom_valid=false;
        b->eeprom_address=address;
        b->tx[0]=(uint8_t)(SWEAC_AT24C256_ADDR_7BIT<<1);
        b->tx[1]=(uint8_t)(address>>8);
        b->tx[2]=(uint8_t)address;
        b->tx[3]=(uint8_t)((SWEAC_AT24C256_ADDR_7BIT<<1)|1u);
        b->pre_read_count=3u;b->tx_count=4u;
    }
    b->byte=b->tx[0];
    release_bus(b);
}
bool sweac_soft_i2c_init(sweac_soft_i2c *b, sweac_soft_i2c_io io,
                         uint32_t now_ms) {
    if (!b || !io.scl_low || !io.sda_low || !io.scl_high || !io.sda_high)
        return false;
    memset(b,0,sizeof(*b));
    b->io=io;
    b->initialized=true;
    b->last_error=SWEAC_I2C_NOT_READY;
    b->next_temp_ms=now_ms+20u; /* first conversion max 15ms after power */
    release_bus(b);
    return true;
}
bool sweac_soft_i2c_temperature_fresh(const sweac_soft_i2c *b,
                                     uint32_t now_ms) {
    return b && b->initialized && b->temperature_valid &&
           (uint32_t)(now_ms-b->last_temp_ms)<=TEMP_FRESH_MS;
}
bool sweac_soft_i2c_eeprom_read(sweac_soft_i2c *b,uint16_t address,
                                uint32_t now_us,uint32_t now_ms) {
    if (!b || !b->initialized || b->phase!=SWEAC_BUS_IDLE ||
        b->aux_write_done || address>0x7fffu || due(now_ms,b->next_temp_ms)) return false;
    start_operation(b,SWEAC_I2C_EEPROM,address,now_us);
    return true;
}
bool sweac_soft_i2c_aux_write(sweac_soft_i2c *b,uint8_t reg,uint8_t value,
                              uint32_t now_us,uint32_t now_ms) {
    if (!b || !b->initialized || b->phase!=SWEAC_BUS_IDLE ||
        b->aux_write_done || due(now_ms,b->next_temp_ms) || (reg!=2u && reg!=6u)) return false;
    b->aux_write_done=false;
    b->tx[0]=0x74u<<1;
    b->tx[1]=reg;
    b->tx[2]=value;
    b->tx_count=3u;
    b->pre_read_count=0u;
    start_operation(b,SWEAC_I2C_AUX_WRITE,0u,now_us);
    return true;
}
static void finish(sweac_soft_i2c *b,uint32_t now_ms) {
    if (b->operation==SWEAC_I2C_TEMP) {
        /* TI: D0=EM, bits D3..D1 unused; this reader requires reset
         * default 12-bit mode and never silently interprets 13-bit data. */
        uint16_t raw=(uint16_t)((uint16_t)b->rx[0]<<8)|b->rx[1];
        int32_t counts=(int32_t)(raw>>4);
        if (counts&0x800) counts-=4096;
        int32_t milli_c=counts*625/10; /* 1 LSB = 0.0625 C */
        if (b->last_error==SWEAC_I2C_OK && !(raw&0x000fu) &&
            milli_c>=-40000 && milli_c<=125000) {
            b->temperature_milli_c=milli_c;
            b->last_temp_ms=now_ms;
            b->temperature_valid=true;
        } else {
            b->temperature_valid=false;
            if (b->last_error==SWEAC_I2C_OK)
                b->last_error=SWEAC_I2C_BAD_SAMPLE;
        }
        b->next_temp_ms=now_ms+TEMP_PERIOD_MS;
    } else if (b->operation==SWEAC_I2C_EEPROM) {
        b->eeprom_valid=b->last_error==SWEAC_I2C_OK;
        if (b->eeprom_valid) b->eeprom_byte=b->rx[0];
    } else b->aux_write_done=true;
    b->phase=SWEAC_BUS_IDLE;
}
void sweac_soft_i2c_poll(sweac_soft_i2c *b,uint32_t t,uint32_t ms) {
    if (!b || !b->initialized) return;
    if (b->phase==SWEAC_BUS_IDLE) {
        if (!b->aux_write_done && due(ms,b->next_temp_ms))
            start_operation(b,SWEAC_I2C_TEMP,0u,t);
        return;
    }
    if ((uint32_t)(t-b->started_us)>MAX_OPERATION_US) {
        abort_bus(b,SWEAC_I2C_DEADLINE,ms);
        return;
    }
    switch (b->phase) {
    case SWEAC_BUS_START_RELEASE:
        if (!b->io.scl_high(b->io.ctx)) {
            if ((uint32_t)(t-b->stretch_us)>MAX_STRETCH_US)
                abort_bus(b,SWEAC_I2C_STUCK_SCL,ms);
            return;
        }
        if (!due(t,b->deadline_us)) return;
        if (!b->io.sda_high(b->io.ctx)) {
            b->last_error=SWEAC_I2C_STUCK_SDA;
            b->phase=SWEAC_BUS_RECOVERY_LOW;
        } else b->phase=SWEAC_BUS_START_EDGE;
        return;
    case SWEAC_BUS_START_EDGE:
        if (!b->io.scl_high(b->io.ctx) || !b->io.sda_high(b->io.ctx)) {
            abort_bus(b,SWEAC_I2C_COLLISION,ms);return;
        }
        b->io.sda_low(b->io.ctx,true);
        b->deadline_us=t+HALF_CYCLE_US;
        b->phase=SWEAC_BUS_START_LOW;
        return;
    case SWEAC_BUS_START_LOW:
        if (!due(t,b->deadline_us)) return;
        b->io.scl_low(b->io.ctx,true);
        b->phase=SWEAC_BUS_BIT_SETUP;
        return;
    case SWEAC_BUS_BIT_SETUP:
        b->io.sda_low(b->io.ctx,b->reading ?
            (b->bit==8u && b->rx_index+1u<
             (b->operation==SWEAC_I2C_TEMP ? 2u : 1u)) :
            (b->bit!=8u && ((b->byte>>(7u-b->bit))&1u)==0u));
        b->deadline_us=t+HALF_CYCLE_US;
        b->stretch_us=b->deadline_us;
        b->phase=SWEAC_BUS_BIT_RAISE;
        return;
    case SWEAC_BUS_BIT_RAISE:
        if (!due(t,b->deadline_us)) return;
        b->io.scl_low(b->io.ctx,false);
        if (!b->io.scl_high(b->io.ctx)) {
            if ((uint32_t)(t-b->stretch_us)>MAX_STRETCH_US)
                abort_bus(b,SWEAC_I2C_STUCK_SCL,ms);
            return;
        }
        b->deadline_us=t+HALF_CYCLE_US;
        b->phase=SWEAC_BUS_BIT_SAMPLE;
        return;
    case SWEAC_BUS_BIT_SAMPLE:
        if (!due(t,b->deadline_us)) return;
        if (!b->io.scl_high(b->io.ctx)) {
            abort_bus(b,SWEAC_I2C_STUCK_SCL,ms);return;
        }
        if (b->reading) {
            if (b->bit<8u)
                b->byte=(uint8_t)((b->byte<<1)|b->io.sda_high(b->io.ctx));
        } else if (b->bit==8u) {
            b->ack=!b->io.sda_high(b->io.ctx);
        } else if ((b->byte>>(7u-b->bit))&1u) {
            /* A released '1' read LOW is a wired-AND collision/short.
             * Do not keep clocking the bus as if the byte were accepted. */
            if (!b->io.sda_high(b->io.ctx)) {
                abort_bus(b,SWEAC_I2C_COLLISION,ms);return;
            }
        }
        b->phase=SWEAC_BUS_BIT_LOWER;
        return;
    case SWEAC_BUS_BIT_LOWER:
        b->io.scl_low(b->io.ctx,true);
        if (b->bit++<8u) {b->phase=SWEAC_BUS_BIT_SETUP;return;}
        b->bit=0u;
        if (!b->reading) {
            if (!b->ack) {b->last_error=SWEAC_I2C_NACK;stop_begin(b);return;}
            ++b->tx_index;
            if (b->tx_index==b->pre_read_count) {
                b->phase=SWEAC_BUS_RESTART_RELEASE;return;
            }
            if (b->tx_index==b->tx_count) {
                if (b->operation==SWEAC_I2C_AUX_WRITE) {stop_begin(b);return;}
                b->reading=true;b->rx_index=0u;b->byte=0u;
            } else b->byte=b->tx[b->tx_index];
        } else {
            b->rx[b->rx_index++]=b->byte;
            if (b->rx_index==(b->operation==SWEAC_I2C_TEMP ? 2u : 1u)) {
                stop_begin(b);return;
            }
            b->byte=0u;
        }
        b->phase=SWEAC_BUS_BIT_SETUP;
        return;
    case SWEAC_BUS_RESTART_RELEASE:
        b->io.sda_low(b->io.ctx,false);
        b->deadline_us=t+HALF_CYCLE_US;
        b->stretch_us=b->deadline_us;
        b->phase=SWEAC_BUS_RESTART_RAISE;
        return;
    case SWEAC_BUS_RESTART_RAISE:
        if (!due(t,b->deadline_us)) return;
        b->io.scl_low(b->io.ctx,false);
        if (!b->io.scl_high(b->io.ctx)) {
            if ((uint32_t)(t-b->stretch_us)>MAX_STRETCH_US)
                abort_bus(b,SWEAC_I2C_STUCK_SCL,ms);
            return;
        }
        b->deadline_us=t+HALF_CYCLE_US;
        b->phase=SWEAC_BUS_RESTART_EDGE;
        return;
    case SWEAC_BUS_RESTART_EDGE:
        if (!due(t,b->deadline_us)) return;
        if (!b->io.scl_high(b->io.ctx) || !b->io.sda_high(b->io.ctx)) {
            abort_bus(b,SWEAC_I2C_COLLISION,ms);return;
        }
        b->io.sda_low(b->io.ctx,true);
        b->byte=b->tx[b->tx_index];
        b->deadline_us=t+HALF_CYCLE_US;
        b->phase=SWEAC_BUS_START_LOW;
        return;
    case SWEAC_BUS_STOP_PREP:
        b->io.sda_low(b->io.ctx,true);
        b->deadline_us=t+HALF_CYCLE_US;
        b->stretch_us=b->deadline_us;
        b->phase=SWEAC_BUS_STOP_RAISE;
        return;
    case SWEAC_BUS_STOP_RAISE:
        if (!due(t,b->deadline_us)) return;
        b->io.scl_low(b->io.ctx,false);
        if (!b->io.scl_high(b->io.ctx)) {
            if ((uint32_t)(t-b->stretch_us)>MAX_STRETCH_US)
                abort_bus(b,SWEAC_I2C_STUCK_SCL,ms);
            return;
        }
        b->deadline_us=t+HALF_CYCLE_US;
        b->phase=SWEAC_BUS_STOP_EDGE;
        return;
    case SWEAC_BUS_STOP_EDGE:
        if (!due(t,b->deadline_us)) return;
        b->io.sda_low(b->io.ctx,false);
        b->deadline_us=t+HALF_CYCLE_US;
        b->phase=SWEAC_BUS_STOP_VERIFY;
        return;
    case SWEAC_BUS_STOP_VERIFY:
        if (!due(t,b->deadline_us)) return;
        if (!b->io.scl_high(b->io.ctx)) {
            abort_bus(b,SWEAC_I2C_STUCK_SCL,ms);return;
        }
        if (!b->io.sda_high(b->io.ctx)) {
            abort_bus(b,SWEAC_I2C_STUCK_SDA,ms);return;
        }
        finish(b,ms);
        return;
    case SWEAC_BUS_RECOVERY_LOW:
        /* Max NINE SCL pulses before STOP; an unresolved SDA short fails
         * this operation (never treats a recovered bus as a real sample). */
        b->io.scl_low(b->io.ctx,true);
        b->io.sda_low(b->io.ctx,false);
        b->deadline_us=t+HALF_CYCLE_US;
        b->stretch_us=b->deadline_us;
        b->phase=SWEAC_BUS_RECOVERY_RAISE;
        return;
    case SWEAC_BUS_RECOVERY_RAISE:
        if (!due(t,b->deadline_us)) return;
        b->io.scl_low(b->io.ctx,false);
        if (!b->io.scl_high(b->io.ctx)) {
            if ((uint32_t)(t-b->stretch_us)>MAX_STRETCH_US)
                abort_bus(b,SWEAC_I2C_STUCK_SCL,ms);
            return;
        }
        b->deadline_us=t+HALF_CYCLE_US;
        b->phase=SWEAC_BUS_RECOVERY_HIGH;
        return;
    case SWEAC_BUS_RECOVERY_HIGH:
        if (!due(t,b->deadline_us)) return;
        b->io.scl_low(b->io.ctx,true);
        ++b->recovery_clocks;
        if (b->io.sda_high(b->io.ctx) || b->recovery_clocks>=9u)
            stop_begin(b);
        else b->phase=SWEAC_BUS_RECOVERY_LOW;
        return;
    default:
        abort_bus(b,SWEAC_I2C_DEADLINE,ms);
        return;
    }
}
