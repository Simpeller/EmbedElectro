#include "sweac_turbidity.h"
#include <string.h>

/* Modbus RTU CRC16, reflected poly 0xA001, wire order low byte first. */
static uint16_t crc16(const uint8_t *p, unsigned count) {
    uint16_t crc=0xffffu;
    for (unsigned i=0;i<count;i++) {
        crc^=p[i];
        for (unsigned b=0;b<8;b++)
            crc=(uint16_t)((crc>>1)^((crc&1u)?0xa001u:0u));
    }
    return crc;
}
static void fail(sweac_turbidity *s, sweac_turbidity_result reason,
                 uint32_t now_ms) {
    s->phase=SWEAC_TURBIDITY_IDLE;
    s->result=reason;
    s->rx_len=0;
    s->valid=false;
    s->bus_seen=true;
    s->last_bus_ms=now_ms;
    s->quiet_after_error=true;
}
void sweac_turbidity_init(sweac_turbidity *s, uint8_t slave) {
    if (!s) return;
    memset(s,0,sizeof(*s));
    s->slave=(slave>=1u&&slave<=247u)?slave:SWEAC_TURBIDITY_SLAVE_DEFAULT;
}
void sweac_turbidity_poll(sweac_turbidity *s, uint32_t now_ms) {
    if (!s) return;
    /* All intervals are <2^31ms; caller must poll periodically across wrap. */
    if (s->phase!=SWEAC_TURBIDITY_IDLE &&
        (uint32_t)(now_ms-s->started_ms)>SWEAC_TURBIDITY_REPLY_TIMEOUT_MS)
        fail(s,SWEAC_TURBIDITY_TIMEOUT,now_ms);
    if (s->valid && (uint32_t)(now_ms-s->value_at_ms)>SWEAC_TURBIDITY_FRESH_MS)
        s->valid=false;
}
bool sweac_turbidity_begin(sweac_turbidity *s, uint32_t now_ms, uint8_t out[8]) {
    if (!s||!out) return false;
    sweac_turbidity_poll(s,now_ms);
    uint32_t quiet=s->quiet_after_error?SWEAC_TURBIDITY_RETRY_QUIET_MS:
                                          SWEAC_TURBIDITY_GAP_MS;
    if (s->phase!=SWEAC_TURBIDITY_IDLE ||
        (s->bus_seen && (uint32_t)(now_ms-s->last_bus_ms)<quiet)) return false;
    const uint8_t request[6]={s->slave,3u,1u,1u,0u,1u};
    memcpy(out,request,6);
    uint16_t crc=crc16(request,6);
    out[6]=(uint8_t)crc; out[7]=(uint8_t)(crc>>8);
    s->phase=SWEAC_TURBIDITY_TRANSMITTING;
    s->started_ms=now_ms;
    s->rx_len=0;
    s->valid=false;
    s->result=SWEAC_TURBIDITY_NONE;
    s->quiet_after_error=false;
    return true;
}
void sweac_turbidity_tx_done(sweac_turbidity *s, uint32_t now_ms) {
    if (!s || s->phase!=SWEAC_TURBIDITY_TRANSMITTING) return;
    sweac_turbidity_poll(s,now_ms);
    if (s->phase==SWEAC_TURBIDITY_TRANSMITTING) {
        s->phase=SWEAC_TURBIDITY_RECEIVING;
        s->last_byte_ms=now_ms;
    }
}
void sweac_turbidity_abort(sweac_turbidity *s, uint32_t now_ms) {
    if (s) fail(s,SWEAC_TURBIDITY_FRAMING,now_ms);
}
void sweac_turbidity_rx(sweac_turbidity *s, uint8_t byte, uint32_t now_ms) {
    if (!s) return;
    sweac_turbidity_poll(s,now_ms);
    /* Any observed byte, including a late/unsolicited frame, resets quiet. */
    s->last_bus_ms=now_ms;
    s->bus_seen=true;
    if (s->phase==SWEAC_TURBIDITY_IDLE) {
        s->valid=false;
        s->quiet_after_error=true;
        return;
    }
    if (s->phase!=SWEAC_TURBIDITY_RECEIVING) {
        fail(s,SWEAC_TURBIDITY_FRAMING,now_ms);
        return;
    }
    if (s->rx_len && (uint32_t)(now_ms-s->last_byte_ms)>=SWEAC_TURBIDITY_GAP_MS) {
        fail(s,SWEAC_TURBIDITY_FRAMING,now_ms);
        return;
    }
    s->last_byte_ms=now_ms;
    if (s->rx_len>=sizeof(s->rx)) {
        fail(s,SWEAC_TURBIDITY_LENGTH,now_ms);
        return;
    }
    s->rx[s->rx_len++]=byte;
    if (s->rx_len==1u && byte!=s->slave) {
        fail(s,SWEAC_TURBIDITY_ADDRESS,now_ms);
        return;
    }
    if (s->rx_len==2u && byte!=3u && byte!=0x83u) {
        fail(s,SWEAC_TURBIDITY_FUNCTION,now_ms);
        return;
    }
    if (s->rx_len==3u && s->rx[1]==3u && byte!=2u) {
        fail(s,SWEAC_TURBIDITY_LENGTH,now_ms);
        return;
    }
    unsigned expected=s->rx[1]==0x83u?5u:7u;
    if (s->rx_len!=expected) return;
    uint16_t crc=crc16(s->rx,expected-2u);
    if (s->rx[expected-2u]!=(uint8_t)crc ||
        s->rx[expected-1u]!=(uint8_t)(crc>>8)) {
        fail(s,SWEAC_TURBIDITY_CRC,now_ms);
        return;
    }
    if (expected==5u) {
        fail(s,SWEAC_TURBIDITY_EXCEPTION,now_ms);
        return;
    }
    uint16_t value=(uint16_t)(((uint16_t)s->rx[3]<<8)|s->rx[4]);
    if (value>SWEAC_TURBIDITY_MAX_TENTHS_NTU) {
        fail(s,SWEAC_TURBIDITY_RANGE,now_ms);
        return;
    }
    s->tenths_ntu=value;
    s->value_at_ms=now_ms;
    s->valid=true;
    s->result=SWEAC_TURBIDITY_OK;
    s->phase=SWEAC_TURBIDITY_IDLE;
    s->rx_len=0;
}
bool sweac_turbidity_get(sweac_turbidity *s, uint32_t now_ms,
                         uint16_t *tenths_ntu) {
    if (!s||!tenths_ntu) return false;
    sweac_turbidity_poll(s,now_ms);
    if (!s->valid || s->phase!=SWEAC_TURBIDITY_IDLE) return false;
    *tenths_ntu=s->tenths_ntu;
    return true;
}
