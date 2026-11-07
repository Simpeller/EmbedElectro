#include "sweac_trios_tturb.h"
#include <string.h>

typedef char trios_requires_binary32[(sizeof(float)==4) ? 1 : -1];
static uint16_t trios_crc(const uint8_t *bytes, unsigned n) {
    uint16_t crc=0xffffu;
    for (unsigned i=0;i<n;i++) {
        crc^=bytes[i];
        for (unsigned b=0;b<8;b++) crc=(uint16_t)((crc>>1)^((crc&1u)?0xa001u:0u));
    }
    return crc;
}
static bool protocol_qualified(const sweac_trios_profile *p) {
    return p && p->slave>=1u && p->slave<=247u &&
        (p->unit==SWEAC_TRIOS_FNU || p->unit==SWEAC_TRIOS_NTU) &&
        (p->order==SWEAC_TRIOS_HIGH_WORD_FIRST ||
         p->order==SWEAC_TRIOS_LOW_WORD_FIRST) &&
        p->firmware_1_0_7_or_newer_verified && p->word_order_verified &&
        p->interval_verified &&
        p->measurement_interval_ms>=SWEAC_TRIOS_MIN_INTERVAL_MS &&
        p->measurement_interval_ms<=SWEAC_TRIOS_MAX_INTERVAL_MS;
}
static bool qualified(const sweac_trios_profile *p) {
    return protocol_qualified(p) && p->calibration_verified;
}
void sweac_trios_init(sweac_trios_tturb *s) {
    if (!s) return;
    memset(s,0,sizeof(*s));
    s->profile.slave=SWEAC_TRIOS_SLAVE_DEFAULT;
    s->status=SWEAC_TRIOS_UNPROVISIONED;
}
bool sweac_trios_provision(sweac_trios_tturb *s, const sweac_trios_profile *p) {
    if (!s) return false;
    /* Permit explicit re-provision from a profile already owned by s. */
    sweac_trios_profile candidate;
    if (p) candidate=*p;
    sweac_trios_init(s);
    if (!p) return false;
    if (!protocol_qualified(&candidate)) return false;
    s->profile=candidate;
    if (!candidate.calibration_verified) {
        s->status=SWEAC_TRIOS_CALIBRATION_MISSING;
        return false;
    }
    s->status=SWEAC_TRIOS_STALE; /* no first reading yet */
    return true;
}
bool sweac_trios_build_read(uint8_t slave,sweac_trios_unit unit,uint8_t out[8]) {
    if (!out || slave<1u || slave>247u ||
        (unit!=SWEAC_TRIOS_FNU && unit!=SWEAC_TRIOS_NTU)) return false;
    unsigned addr=unit==SWEAC_TRIOS_FNU?1000u:1004u;
    out[0]=slave; out[1]=3u; out[2]=(uint8_t)(addr>>8);
    out[3]=(uint8_t)addr; out[4]=0u; out[5]=2u;
    uint16_t crc=trios_crc(out,6u);
    out[6]=(uint8_t)crc; out[7]=(uint8_t)(crc>>8);
    return true;
}
bool sweac_trios_build_diagnostics(uint8_t slave,uint8_t out[8]) {
    if (!out || slave<1u || slave>247u) return false;
    out[0]=slave;out[1]=3u;out[2]=0x13u;out[3]=0x8bu; /* 5003 */
    out[4]=0u;out[5]=4u; /* 5003, 5004, 5005, 5006 */
    uint16_t crc=trios_crc(out,6u);
    out[6]=(uint8_t)crc;out[7]=(uint8_t)(crc>>8);
    return true;
}
static void fail(sweac_trios_tturb *s,sweac_trios_status status,uint32_t now_ms) {
    s->phase=SWEAC_TRIOS_IDLE;
    s->rx_len=0;
    s->valid=false;
    s->diagnostic_pending=false;
    if (s->read_kind==SWEAC_TRIOS_READ_DIAGNOSTICS) s->diagnostic_valid=false;
    s->status=status;
    s->last_bus_ms=now_ms;
    s->bus_seen=true;
    s->quarantine=true;
}
void sweac_trios_poll(sweac_trios_tturb *s,uint32_t now_ms) {
    if (!s) return;
    /* Monotonic ms clock; caller polls at least every 10 ms, including wrap.
     * The 6 s allowance is chosen from the manual's 6 s T100 response;
     * stale is NOT proof of a new measurement from a self-triggering probe. */
    if (s->phase!=SWEAC_TRIOS_IDLE &&
        (uint32_t)(now_ms-s->started_ms)>SWEAC_TRIOS_TIMEOUT_MS) {
        if (s->consecutive_timeouts<2u) ++s->consecutive_timeouts;
        fail(s,s->consecutive_timeouts>=2u?SWEAC_TRIOS_DISCONNECTED:
                                           SWEAC_TRIOS_STALE,now_ms);
    }
    uint32_t fresh_ms=s->profile.measurement_interval_ms*2u+6000u;
    if (s->diagnostic_valid &&
        (uint32_t)(now_ms-s->diagnostics.observed_ms)>fresh_ms)
        s->diagnostic_valid=false;
    if ((s->valid || s->diagnostic_pending) &&
        (uint32_t)(now_ms-s->sample_ms)>fresh_ms) {
        s->valid=false;
        s->diagnostic_pending=false;
        s->status=SWEAC_TRIOS_STALE;
    }
}
bool sweac_trios_begin(sweac_trios_tturb *s,uint32_t now_ms,uint8_t out[8]) {
    if (!s || !out) return false;
    sweac_trios_poll(s,now_ms);
    if (!qualified(&s->profile)) {
        s->valid=false;
        s->status=protocol_qualified(&s->profile)?SWEAC_TRIOS_CALIBRATION_MISSING:
                                                  SWEAC_TRIOS_UNPROVISIONED;
        return false;
    }
    if (s->phase!=SWEAC_TRIOS_IDLE) {
        s->status=SWEAC_TRIOS_BUSY;
        return false;
    }
    if (s->diagnostic_pending) {
        s->status=SWEAC_TRIOS_DIAGNOSTIC_REQUIRED;
        return false;
    }
    if ((s->requested && (uint32_t)(now_ms-s->last_request_ms)<
                          s->profile.measurement_interval_ms) ||
        (s->bus_seen && (uint32_t)(now_ms-s->last_bus_ms)<
          (s->quarantine?SWEAC_TRIOS_RETRY_QUIET_MS:SWEAC_TRIOS_GAP_MS))) {
        return false;
    }
    if (!sweac_trios_build_read(s->profile.slave,s->profile.unit,out)) return false;
    s->phase=SWEAC_TRIOS_TX;
    s->read_kind=SWEAC_TRIOS_READ_MEASUREMENT;
    s->status=SWEAC_TRIOS_BUSY;
    s->started_ms=now_ms;
    s->last_request_ms=now_ms;
    s->requested=true;
    s->valid=false;
    s->diagnostic_valid=false;
    s->rx_len=0;
    s->exception_code=0;
    s->quarantine=false;
    return true;
}
bool sweac_trios_begin_diagnostics(sweac_trios_tturb *s,uint32_t now_ms,uint8_t out[8]) {
    if (!s || !out) return false;
    sweac_trios_poll(s,now_ms);
    if (!qualified(&s->profile)) {
        s->status=protocol_qualified(&s->profile)?SWEAC_TRIOS_CALIBRATION_MISSING:
                                                  SWEAC_TRIOS_UNPROVISIONED;
        return false;
    }
    if (s->phase!=SWEAC_TRIOS_IDLE ||
        (!s->diagnostic_pending && s->diagnostic_requested &&
         (uint32_t)(now_ms-s->last_diagnostic_request_ms)<
         SWEAC_TRIOS_DIAGNOSTIC_INTERVAL_MS) ||
        (s->bus_seen && (uint32_t)(now_ms-s->last_bus_ms)<
          (s->quarantine?SWEAC_TRIOS_RETRY_QUIET_MS:SWEAC_TRIOS_GAP_MS))) {
        if (s->phase!=SWEAC_TRIOS_IDLE) s->status=SWEAC_TRIOS_BUSY;
        return false;
    }
    if (!sweac_trios_build_diagnostics(s->profile.slave,out)) return false;
    s->phase=SWEAC_TRIOS_TX;
    s->last_diagnostic_request_ms=now_ms;
    s->diagnostic_requested=true;
    s->read_kind=SWEAC_TRIOS_READ_DIAGNOSTICS;
    s->status=SWEAC_TRIOS_BUSY;
    s->started_ms=now_ms;
    s->rx_len=0;
    s->exception_code=0;
    s->valid=false;
    s->diagnostic_valid=false;
    s->quarantine=false;
    return true;
}
void sweac_trios_tx_done(sweac_trios_tturb *s,uint32_t now_ms) {
    if (!s || s->phase!=SWEAC_TRIOS_TX) return;
    sweac_trios_poll(s,now_ms);
    if (s->phase==SWEAC_TRIOS_TX) {
        s->phase=SWEAC_TRIOS_RX;
        s->last_byte_ms=now_ms;
    }
}
void sweac_trios_abort(sweac_trios_tturb *s,uint32_t now_ms) {
    if (s && s->phase!=SWEAC_TRIOS_IDLE) fail(s,SWEAC_TRIOS_FRAMING,now_ms);
}
void sweac_trios_rx_byte(sweac_trios_tturb *s,uint8_t byte,uint32_t now_ms) {
    if (!s) return;
    sweac_trios_poll(s,now_ms);
    s->last_bus_ms=now_ms;
    s->bus_seen=true;
    if (s->phase==SWEAC_TRIOS_IDLE) {
        s->valid=false;
        s->diagnostic_pending=false;
        s->diagnostic_valid=false;
        s->quarantine=true;
        if (s->status==SWEAC_TRIOS_OK) s->status=SWEAC_TRIOS_STALE;
        return;
    }
    if (s->phase!=SWEAC_TRIOS_RX) {
        fail(s,SWEAC_TRIOS_FRAMING,now_ms);
        return;
    }
    if (s->rx_len && (uint32_t)(now_ms-s->last_byte_ms)>=SWEAC_TRIOS_GAP_MS) {
        fail(s,SWEAC_TRIOS_FRAMING,now_ms);
        return;
    }
    s->last_byte_ms=now_ms;
    if (s->rx_len>=sizeof(s->rx)) {
        fail(s,SWEAC_TRIOS_LENGTH,now_ms); return;
    }
    s->rx[s->rx_len++]=byte;
    if (s->rx_len==1u && byte!=s->profile.slave) {
        fail(s,SWEAC_TRIOS_ADDRESS,now_ms); return;
    }
    if (s->rx_len==2u && byte!=3u && byte!=0x83u) {
        fail(s,SWEAC_TRIOS_FUNCTION,now_ms); return;
    }
    unsigned nbytes=s->read_kind==SWEAC_TRIOS_READ_DIAGNOSTICS?8u:4u;
    if (s->rx_len==3u && s->rx[1]==3u && byte!=nbytes) {
        fail(s,SWEAC_TRIOS_LENGTH,now_ms); return;
    }
    unsigned expected=s->rx[1]==0x83u?5u:nbytes+5u;
    if (s->rx_len!=expected) return;
    uint16_t crc=trios_crc(s->rx,expected-2u);
    if (s->rx[expected-2u]!=(uint8_t)crc ||
        s->rx[expected-1u]!=(uint8_t)(crc>>8)) {
        fail(s,SWEAC_TRIOS_CRC,now_ms); return;
    }
    if (expected==5u) {
        s->exception_code=s->rx[2];
        fail(s,SWEAC_TRIOS_EXCEPTION,now_ms); return;
    }
    if (s->read_kind==SWEAC_TRIOS_READ_DIAGNOSTICS) {
        sweac_trios_diagnostics d;
        d.permanent_errors=((uint16_t)s->rx[3]<<8)|s->rx[4];
        d.temporary_errors=((uint16_t)s->rx[5]<<8)|s->rx[6];
        d.permanent_warnings=((uint16_t)s->rx[7]<<8)|s->rx[8];
        d.temporary_warnings=((uint16_t)s->rx[9]<<8)|s->rx[10];
        d.observed_ms=now_ms;
        s->diagnostics=d;
        s->diagnostic_valid=true;
        s->phase=SWEAC_TRIOS_IDLE;
        s->rx_len=0;
        s->consecutive_timeouts=0;
        bool pending=s->diagnostic_pending;
        s->diagnostic_pending=false;
        if (d.permanent_errors || d.temporary_errors) {
            s->valid=false;
            s->status=SWEAC_TRIOS_SENSOR_FAULT;
        } else if (pending && (uint32_t)(now_ms-s->sample_ms)<=
                              s->profile.measurement_interval_ms*2u+6000u) {
            s->valid=true;
            s->status=SWEAC_TRIOS_OK;
        } else {
            s->valid=false;
            s->status=SWEAC_TRIOS_STALE;
        }
        return;
    }
    /* Within each register Modbus uses big-endian bytes. Only the verified
     * two-register order chooses which word contains the binary32 sign/exponent.
     * Bit-pattern validation precedes memcpy; never use a plausible-range
     * heuristic to select the other word order. */
    uint32_t w0=((uint32_t)s->rx[3]<<8)|s->rx[4];
    uint32_t w1=((uint32_t)s->rx[5]<<8)|s->rx[6];
    uint32_t bits=s->profile.order==SWEAC_TRIOS_HIGH_WORD_FIRST?
                  (w0<<16)|w1:(w1<<16)|w0;
    if ((bits&0x7f800000u)==0x7f800000u) {
        fail(s,SWEAC_TRIOS_INVALID_FLOAT,now_ms); return;
    }
    float value;
    memcpy(&value,&bits,sizeof(value));
    if (value<0.0f || value>SWEAC_TRIOS_MAX_TURBIDITY) {
        fail(s,SWEAC_TRIOS_RANGE,now_ms); return;
    }
    s->sample=value;
    s->sample_ms=now_ms;
    s->valid=false;
    s->diagnostic_pending=true;
    s->consecutive_timeouts=0;
    s->phase=SWEAC_TRIOS_IDLE;
    s->rx_len=0;
    s->status=SWEAC_TRIOS_DIAGNOSTIC_REQUIRED;
}
bool sweac_trios_get(sweac_trios_tturb *s,uint32_t now_ms,float *out) {
    if (!s || !out) return false;
    sweac_trios_poll(s,now_ms);
    if (!s->valid || s->phase!=SWEAC_TRIOS_IDLE ||
        s->status!=SWEAC_TRIOS_OK || !qualified(&s->profile)) return false;
    *out=s->sample;
    return true;
}
bool sweac_trios_get_diagnostics(sweac_trios_tturb *s,uint32_t now_ms,
                                 sweac_trios_diagnostics *out) {
    if (!s || !out) return false;
    sweac_trios_poll(s,now_ms);
    if (!s->diagnostic_valid || s->phase!=SWEAC_TRIOS_IDLE ||
        !qualified(&s->profile)) return false;
    *out=s->diagnostics;
    return true;
}
sweac_trios_sensor_state sweac_trios_sensor_status(sweac_trios_tturb *s,uint32_t now_ms) {
    sweac_trios_diagnostics d;
    if (!sweac_trios_get_diagnostics(s,now_ms,&d)) return SWEAC_TRIOS_SENSOR_UNKNOWN;
    if (d.permanent_errors || d.temporary_errors) return SWEAC_TRIOS_SENSOR_ERROR;
    if (d.permanent_warnings || d.temporary_warnings) return SWEAC_TRIOS_SENSOR_WARNING;
    return SWEAC_TRIOS_SENSOR_CLEAR;
}
sweac_trios_calibration_state sweac_trios_calibration_status(const sweac_trios_tturb *s) {
    (void)s;
    /* No 6000/6001/6010 value proves active calibration validity. */
    return SWEAC_TRIOS_CAL_UNKNOWN;
}
