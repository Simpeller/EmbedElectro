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
static void crc_byte(sweac_cm4_link *p,uint8_t b) {
    p->crc^=(uint16_t)b<<8;
    for (unsigned i=0;i<8u;i++)
        p->crc=(uint16_t)((p->crc&0x8000u)?(p->crc<<1)^0x1021u:p->crc<<1);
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
