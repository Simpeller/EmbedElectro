#include "sweac_soft_i2c.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    sweac_soft_i2c *bus;
    uint32_t us, scl_released_at;
    unsigned writes_this_poll, max_writes_this_poll;
    unsigned starts, stops, recovery_pulses, tx_count, ack_low, ack_high;
    uint8_t transmitted[4], incoming[2];
    bool master_scl_low, master_sda_low;
    bool disconnected_sda, stuck_scl, stuck_scl_after_start, stuck_sda,
         stuck_sda_after_start, nack;
    unsigned recover_at; /* release SDA after this many recovery pulses */
    uint32_t stretch_us;
    uint32_t time_origin_us, ms_origin;
} fake;
static void scl(void *context,bool low) {
    fake *f=context;
    ++f->writes_this_poll;
    if (f->master_scl_low && !low) {
        f->scl_released_at=f->us;
        if (f->bus->phase==SWEAC_BUS_RECOVERY_RAISE) ++f->recovery_pulses;
    }
    if (f->bus->phase==SWEAC_BUS_BIT_RAISE && !low &&
        !f->bus->reading && f->bus->bit<8u && !f->master_sda_low &&
        f->bus->tx_index<4u)
        f->transmitted[f->bus->tx_index] |= (uint8_t)(0x80u>>f->bus->bit);
    if (f->bus->phase==SWEAC_BUS_BIT_RAISE && !low && f->bus->reading &&
        f->bus->bit==8u) {
        if (f->master_sda_low) ++f->ack_low;
        else ++f->ack_high;
    }
    f->master_scl_low=low;
}
static void sda(void *context,bool low) {
    fake *f=context;
    ++f->writes_this_poll;
    if (low && !f->master_sda_low && !f->master_scl_low &&
        (f->bus->phase==SWEAC_BUS_START_EDGE ||
         f->bus->phase==SWEAC_BUS_RESTART_EDGE)) ++f->starts;
    if (!low && f->master_sda_low && !f->master_scl_low &&
        f->bus->phase==SWEAC_BUS_STOP_EDGE) ++f->stops;
    f->master_sda_low=low;
}
static bool scl_high(void *context) {
    fake *f=context;
    if (f->master_scl_low || f->stuck_scl ||
        (f->stuck_scl_after_start && f->starts)) return false;
    return (uint32_t)(f->us-f->scl_released_at)>=f->stretch_us;
}
static bool sda_high(void *context) {
    fake *f=context;
    sweac_soft_i2c *b=f->bus;
    if (f->stuck_sda || (f->stuck_sda_after_start && f->starts) ||
        (f->recover_at &&
        f->recovery_pulses<f->recover_at)) return false;
    if (f->disconnected_sda) return true;
    if (f->master_sda_low) return false;
    if (b->phase==SWEAC_BUS_BIT_SAMPLE) {
        if (b->reading && b->bit<8u)
            return ((f->incoming[b->rx_index]>>(7u-b->bit))&1u)!=0;
        if (!b->reading && b->bit==8u) {
            ++f->tx_count;
            return f->nack;
        }
    }
    return true;
}
static void setup(fake *f,sweac_soft_i2c *b,uint8_t hi,uint8_t lo) {
    memset(f,0,sizeof(*f));
    memset(b,0,sizeof(*b));
    f->bus=b;
    f->incoming[0]=hi;
    f->incoming[1]=lo;
    sweac_soft_i2c_io io={f,scl,sda,scl_high,sda_high};
    assert(sweac_soft_i2c_init(b,io,0));
    assert(!sweac_soft_i2c_temperature_fresh(b,0));
}
static uint32_t poll(fake *f,uint32_t t) {
    f->us=t;
    f->writes_this_poll=0;
    uint32_t ms=f->time_origin_us ?
        f->ms_origin+(uint32_t)(t-f->time_origin_us)/1000u : t/1000u;
    sweac_soft_i2c_poll(f->bus,t,ms);
    if (f->writes_this_poll>f->max_writes_this_poll)
        f->max_writes_this_poll=f->writes_this_poll;
    /* One step, no hidden loops, even during recovery/failure. */
    assert(f->writes_this_poll<=3u); /* 1 operation + 2 emergency releases */
    return t+1u;
}
static uint32_t until_idle(fake *f,uint32_t t,uint32_t max_us) {
    const uint32_t first=t;
    bool started=f->bus->phase!=SWEAC_BUS_IDLE;
    for (;(uint32_t)(t-first)<max_us;t=poll(f,t)) {
        if (f->bus->phase!=SWEAC_BUS_IDLE) started=true;
        if (started && f->bus->phase==SWEAC_BUS_IDLE) return t;
    }
    assert(!"bus never completed within bounded host time");
    return t;
}
static void valid_temperature(void) {
    fake f; sweac_soft_i2c b;setup(&f,&b,0x19u,0x10u);
    uint32_t t=until_idle(&f,20000u,8000u);
    assert(b.last_error==SWEAC_I2C_OK);
    assert(sweac_soft_i2c_temperature_fresh(&b,t/1000u));
    assert(b.temperature_milli_c==25062); /* 25.0625C rounded toward 0 */
    assert(f.starts==2u && f.stops==1u && f.tx_count==3u);
    assert(f.transmitted[0]==0x90u && f.transmitted[1]==0x00u &&
           f.transmitted[2]==0x91u);
    assert(f.ack_low==1u && f.ack_high==1u); /* ACK first, NACK final */
    assert(!f.master_scl_low && !f.master_sda_low &&
           f.max_writes_this_poll<=2u);
    assert(!sweac_soft_i2c_temperature_fresh(&b,b.last_temp_ms+501u));
    /* Existing good data is revoked on the next failed read, not retained
     * until the age threshold. */
    f.nack=true;
    t=until_idle(&f,b.next_temp_ms*1000u,8000u);
    assert(b.last_error==SWEAC_I2C_NACK &&
           !sweac_soft_i2c_temperature_fresh(&b,t/1000u));
}
static void valid_eeprom(void) {
    fake f; sweac_soft_i2c b;setup(&f,&b,0x19u,0x10u);
    uint32_t t=until_idle(&f,20000u,8000u);
    assert(!sweac_soft_i2c_eeprom_read(&b,0x8000u,t,t/1000u));
    f.incoming[0]=0x5au;
    memset(f.transmitted,0,sizeof(f.transmitted));
    f.tx_count=f.starts=f.stops=f.ack_low=f.ack_high=0u;
    assert(sweac_soft_i2c_eeprom_read(&b,0x1234u,t,t/1000u));
    assert(!sweac_soft_i2c_eeprom_read(&b,0,t,t/1000u));
    t=until_idle(&f,t,8000u);
    assert(b.eeprom_valid && b.eeprom_byte==0x5au &&
           b.eeprom_address==0x1234u);
    assert(f.starts==2u && f.stops==1u && f.tx_count==4u);
    assert(f.transmitted[0]==0xa0u && f.transmitted[1]==0x12u &&
           f.transmitted[2]==0x34u && f.transmitted[3]==0xa1u);
    assert(f.ack_low==0u && f.ack_high==1u);
    assert(sweac_soft_i2c_temperature_fresh(&b,t/1000u));
    f.nack=true;
    assert(sweac_soft_i2c_eeprom_read(&b,0x7fffu,t,t/1000u));
    assert(!b.eeprom_valid); /* no stale EEPROM result during a new read */
    t=until_idle(&f,t,8000u);
    assert(b.last_error==SWEAC_I2C_NACK && !b.eeprom_valid);
}
static void faults(void) {
    fake f;sweac_soft_i2c b;uint32_t t;
    setup(&f,&b,0x19u,0x10u);f.disconnected_sda=true;
    t=until_idle(&f,20000u,8000u);
    assert(b.last_error==SWEAC_I2C_NACK && !b.temperature_valid);
    assert(!sweac_soft_i2c_temperature_fresh(&b,t/1000u));
    assert(!f.master_scl_low && !f.master_sda_low && f.stops==1u);

    setup(&f,&b,0x19u,0x10u);f.stuck_scl=true;
    t=until_idle(&f,20000u,8000u);
    assert(b.last_error==SWEAC_I2C_STUCK_SCL && t-20000u<600u);
    assert(!b.temperature_valid && !f.master_sda_low && !f.master_scl_low);

    setup(&f,&b,0x19u,0x10u);f.stuck_sda_after_start=true;
    t=until_idle(&f,20000u,8000u);
    assert(b.last_error==SWEAC_I2C_COLLISION && t-20000u<1000u);
    assert(!f.master_scl_low && !f.master_sda_low && !b.temperature_valid);

    setup(&f,&b,0x19u,0x10u);f.stuck_scl_after_start=true;
    t=until_idle(&f,20000u,8000u);
    assert(b.last_error==SWEAC_I2C_STUCK_SCL && t-20000u<1000u);
    assert(f.starts==1u && !b.temperature_valid && !f.master_scl_low);

    setup(&f,&b,0x19u,0x10u);f.stuck_sda=true;
    t=until_idle(&f,20000u,8000u);
    assert(b.last_error==SWEAC_I2C_STUCK_SDA && f.recovery_pulses==9u);
    assert(t-20000u<8000u && !b.temperature_valid);
    assert(!f.master_scl_low && !f.master_sda_low);

    setup(&f,&b,0x19u,0x10u);f.recover_at=3u;
    t=until_idle(&f,20000u,8000u);
    assert(b.last_error==SWEAC_I2C_STUCK_SDA &&
           !sweac_soft_i2c_temperature_fresh(&b,t/1000u));
    assert(f.recovery_pulses==3u);
    /* Recovery did not manufacture a temperature. Fresh retry is required. */
    t=until_idle(&f,b.next_temp_ms*1000u,8000u);
    assert(b.last_error==SWEAC_I2C_OK && b.temperature_valid);

    setup(&f,&b,0x19u,0x10u);f.stretch_us=75u;
    t=until_idle(&f,20000u,8000u);
    assert(b.last_error==SWEAC_I2C_OK && b.temperature_valid);
    assert(t-20000u<8000u);

    setup(&f,&b,0x19u,0x10u);f.stretch_us=600u;
    t=until_idle(&f,20000u,8000u);
    assert(b.last_error==SWEAC_I2C_STUCK_SCL && t-20000u<700u);
    assert(!b.temperature_valid);

    setup(&f,&b,0x19u,0x10u);
    t=poll(&f,20000u); assert(b.phase!=SWEAC_BUS_IDLE);
    t=poll(&f,t+11000u);
    assert(b.last_error==SWEAC_I2C_DEADLINE &&
           !sweac_soft_i2c_temperature_fresh(&b,t/1000u));
}
static void invalid_or_negative(void) {
    fake f;sweac_soft_i2c b;
    setup(&f,&b,0xf5u,0xe0u); /* -10.125 C */
    uint32_t t=until_idle(&f,20000u,8000u);
    assert(b.temperature_valid && b.temperature_milli_c==-10125);
    f.incoming[0]=0x19u;f.incoming[1]=0x11u; /* unsupported EM=1 */
    t=until_idle(&f,b.next_temp_ms*1000u,8000u);
    assert(!b.temperature_valid && b.last_error==SWEAC_I2C_BAD_SAMPLE);
    assert(!sweac_soft_i2c_temperature_fresh(&b,t/1000u));
}
static void timer_rollover(void) {
    fake f;sweac_soft_i2c b;setup(&f,&b,0x19u,0x00u);
    f.time_origin_us=UINT32_MAX-10u;f.ms_origin=20u;
    (void)until_idle(&f,f.time_origin_us,8000u);
    assert(b.last_error==SWEAC_I2C_OK && b.temperature_valid);
    assert(b.temperature_milli_c==25000 && f.starts==2u);
}
static void aux_expander_write(void) {
    fake f; sweac_soft_i2c b; setup(&f,&b,0x19u,0x10u);
    assert(sweac_soft_i2c_aux_write(&b,2u,0u,0u,0u));
    uint32_t t=until_idle(&f,0u,8000u);
    assert(b.aux_write_done && b.last_error==SWEAC_I2C_OK);
    assert(f.starts==1u && f.stops==1u && f.tx_count==3u);
    assert(f.transmitted[0]==0xe8u && f.transmitted[1]==2u && f.transmitted[2]==0u);
    assert(!sweac_soft_i2c_aux_write(&b,6u,0xe0u,t,t/1000u));
    b.aux_write_done=false;
    f.nack=true;
    assert(sweac_soft_i2c_aux_write(&b,6u,0xe0u,t,t/1000u));
    (void)until_idle(&f,t,8000u);
    assert(b.aux_write_done && b.last_error==SWEAC_I2C_NACK);
}
int main(void) {
    aux_expander_write();
    valid_temperature();valid_eeprom();faults();invalid_or_negative();
    timer_rollover();
    puts("software I2C TMP102/AT24C256C bounded host tests passed");
    return 0;
}
