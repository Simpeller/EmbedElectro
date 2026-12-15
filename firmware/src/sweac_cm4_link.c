#include "sweac_cm4_link.h"
#include <string.h>

enum { MAGIC1, MAGIC2, VERSION, KIND, LENGTH, SEQUENCE, PAYLOAD,
       CRC_LOW, CRC_HIGH };
static void reset_partial(sweac_cm4_link *p) {
    p->state=MAGIC1;
    p->index=0;
    p->have_byte=false;
}
static void reject(sweac_cm4_link *p) {
    ++p->rejected;
    p->telemetry_valid=false;
    reset_partial(p);
}
static uint16_t crc_step(uint16_t crc,uint8_t b) {
    crc^=(uint16_t)b<<8;
    for (unsigned i=0;i<8u;i++)
        crc=(uint16_t)((crc&0x8000u)?(crc<<1)^0x1021u:crc<<1);
    return crc;
}
static void crc_byte(sweac_cm4_link *p,uint8_t b) {
    p->crc=crc_step(p->crc,b);
}
static void put_le(uint8_t *out, uint64_t n, unsigned size) {
    for (unsigned i=0;i<size;i++,n>>=8) out[i]=(uint8_t)n;
}
size_t sweac_cm4_encode_acquisition(uint8_t *wire, size_t cap,
    uint32_t seq, const sweac_cm4_acquisition *sample) {
    if (!wire || !sample || cap<SWEAC_CM4_ACQUISITION_WIRE_BYTES ||
        !sample->sensor_id || !sample->acquisition_id) return 0;
    uint8_t *p=wire+9;
    bool valid=sample->valid && sample->calibration_id!=0;
    wire[0]=0xa5u; wire[1]=0x5au; wire[2]=1u;
    wire[3]=SWEAC_CM4_TELEMETRY; wire[4]=SWEAC_CM4_ACQUISITION_PAYLOAD;
    put_le(wire+5,seq,4);
    p[0]='A'; p[1]=1u; p[2]=sample->sensor_id; p[3]=valid;
    put_le(p+4,sample->flags,2);
    put_le(p+6,sample->acquisition_id,8);
    put_le(p+14,sample->timestamp_ms,8);
    put_le(p+22,sample->raw,4);
    put_le(p+26,sample->calibration_id,4);
    put_le(p+30,valid?(uint32_t)sample->value_milli:0u,4);
    uint16_t crc=0xffffu;
    for (unsigned i=2;i<SWEAC_CM4_ACQUISITION_WIRE_BYTES-2u;i++)
        crc=crc_step(crc,wire[i]);
    put_le(p+SWEAC_CM4_ACQUISITION_PAYLOAD,crc,2);
    return SWEAC_CM4_ACQUISITION_WIRE_BYTES;
}
size_t sweac_cm4_encode_aux_event(uint8_t *wire, size_t cap,
    uint32_t seq, const sweac_aux_trigger_event *event) {
    if (!wire || !event || cap < SWEAC_CM4_AUX_EVENT_WIRE_BYTES ||
        !event->event_id || !event->port || event->port > SWEAC_AUX_INPUT_COUNT ||
        (event->edge != SWEAC_AUX_EDGE_RISING && event->edge != SWEAC_AUX_EDGE_FALLING) ||
        !(event->destinations & SWEAC_AUX_TO_CM4) ||
        (event->destinations & ~(SWEAC_AUX_TO_CAMERA | SWEAC_AUX_TO_OUTPUT | SWEAC_AUX_TO_CM4)))
        return 0;
    wire[0] = 0xa5u;
    wire[1] = 0x5au;
    wire[2] = 1u;
    wire[3] = SWEAC_CM4_TELEMETRY;
    wire[4] = SWEAC_CM4_AUX_EVENT_PAYLOAD;
    put_le(wire + 5, seq, 4);
    uint8_t *payload = wire + 9;
    payload[0] = 'E';
    payload[1] = 1u;
    payload[2] = event->port;
    payload[3] = event->edge;
    payload[4] = event->destinations;
    put_le(payload + 5, event->event_id, 8);
    put_le(payload + 13, event->timestamp_ms, 8);
    uint16_t crc = 0xffffu;
    for (size_t i = 2; i < SWEAC_CM4_AUX_EVENT_WIRE_BYTES - 2u; ++i)
        crc = crc_step(crc, wire[i]);
    put_le(payload + SWEAC_CM4_AUX_EVENT_PAYLOAD, crc, 2);
    return SWEAC_CM4_AUX_EVENT_WIRE_BYTES;
}

void sweac_cm4_link_init(sweac_cm4_link *p) {
    if (!p) return;
    memset(p,0,sizeof(*p));
}
void sweac_cm4_link_rx(sweac_cm4_link *p,uint8_t b,uint32_t t) {
    if (!p) return;
    if (p->have_byte && (uint32_t)(t-p->last_byte_ms)>SWEAC_CM4_INTERBYTE_MS) {
        ++p->timeouts;
        p->telemetry_valid=false;
        reset_partial(p);
    }
    p->last_byte_ms=t;
    switch (p->state) {
    case MAGIC1:
        if (b==0xa5u) {p->state=MAGIC2;p->have_byte=true;}
        break;
    case MAGIC2:
        if (b==0x5au) {p->state=VERSION;p->crc=0xffffu;}
        else if (b!=0xa5u) reject(p); /* repeated A5 may begin a frame */
        break;
    case VERSION:
        if (b!=1u) {reject(p);break;}
        crc_byte(p,b);p->state=KIND;break;
    case KIND:
        if (b!=SWEAC_CM4_TELEMETRY && b!=SWEAC_CM4_STATUS_REQUEST) {
            reject(p);break;
        }
        p->kind=b;crc_byte(p,b);p->state=LENGTH;break;
    case LENGTH:
        if ((p->kind==SWEAC_CM4_TELEMETRY && (b==0u || b>SWEAC_CM4_MAX_PAYLOAD)) ||
            (p->kind==SWEAC_CM4_STATUS_REQUEST && b!=0u)) {
            reject(p);break;
        }
        p->length=b;crc_byte(p,b);p->index=0;p->state=SEQUENCE;break;
    case SEQUENCE:
        p->seq_bytes[p->index++]=b;crc_byte(p,b);
        if (p->index==4u) {p->index=0;p->state=p->length?PAYLOAD:CRC_LOW;}
        break;
    case PAYLOAD:
        p->payload[p->index++]=b;crc_byte(p,b);
        if (p->index==p->length) p->state=CRC_LOW;
        break;
    case CRC_LOW:
        p->wire_crc=b;p->state=CRC_HIGH;break;
    case CRC_HIGH: {
        p->wire_crc|=(uint16_t)b<<8;
        uint32_t seq=(uint32_t)p->seq_bytes[0]|((uint32_t)p->seq_bytes[1]<<8)|
                     ((uint32_t)p->seq_bytes[2]<<16)|((uint32_t)p->seq_bytes[3]<<24);
        uint32_t advance=seq-p->last_sequence;
        if (p->wire_crc!=p->crc ||
            (p->have_sequence && (!advance || advance>=UINT32_C(0x80000000)))) {
            reject(p);break;
        }
        p->have_sequence=true;p->last_sequence=seq;p->last_accepted_ms=t;
        if (p->kind==SWEAC_CM4_TELEMETRY) {
            memcpy(p->telemetry,p->payload,p->length);
            p->telemetry_length=p->length;
            p->telemetry_sequence=seq;
            p->last_telemetry_ms=t;
            p->telemetry_valid=true;
            ++p->accepted_telemetry;
        } else ++p->status_requests; /* absolutely no action or reply */
        reset_partial(p);
        break;
    }
    default: reject(p);break;
    }
}
bool sweac_cm4_link_telemetry_fresh(sweac_cm4_link *p,uint32_t t) {
    if (!p || !p->telemetry_valid) return false;
    if ((uint32_t)(t-p->last_telemetry_ms)>SWEAC_CM4_STALE_MS) {
        p->telemetry_valid=false;
        return false;
    }
    return true;
}
void sweac_cm4_link_poll(sweac_cm4_link *p,sweac_cm4_link_io io,uint32_t t) {
    if (!p || !io.rx_byte || !io.fault) return;
    if (p->have_byte && (uint32_t)(t-p->last_byte_ms)>SWEAC_CM4_INTERBYTE_MS) {
        ++p->timeouts;p->telemetry_valid=false;reset_partial(p);
    }
    (void)sweac_cm4_link_telemetry_fresh(p,t);
    if (io.fault(io.ctx)) {
        ++p->overruns;p->telemetry_valid=false;reset_partial(p);
        return;
    }
    for (unsigned i=0;i<SWEAC_CM4_MAX_RX_PER_POLL;i++) {
        uint8_t byte;
        if (!io.rx_byte(io.ctx,&byte)) return;
        sweac_cm4_link_rx(p,byte,t);
    }
    /* Do not carry a partial frame across a continuously flooded poll; at
     * most one additional read. The UART HW can independently report ORE. */
    uint8_t discarded;
    if (io.rx_byte(io.ctx,&discarded)) {
        ++p->overruns;p->telemetry_valid=false;reset_partial(p);
    }
}
