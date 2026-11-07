#include "sweac_turbidity_uart.h"
#include <string.h>

/* 500 ms reporting cadence; 200 ms parser timeout plus 200 ms retry quiet.
 * Neither sample value nor freshness participates in the safety controller. */
#define QUERY_INTERVAL_MS 500u
#define MAX_SERVICE_GAP_MS 3u /* > RTU 3.5-character gap (~3.65 ms) */

static void abort_bus(sweac_turbidity_uart *p, uint32_t now_ms) {
    p->io.de(p->io.ctx,false);
    p->transmitting=false;
    p->tx_next=0u;
    sweac_turbidity_abort(&p->sensor,now_ms);
    p->next_request_ms=now_ms+QUERY_INTERVAL_MS;
}
bool sweac_turbidity_uart_init(sweac_turbidity_uart *p,
                               sweac_turbidity_uart_io io, uint8_t slave,
                               uint32_t now_ms) {
    if (!p || !io.rx_byte || !io.tx_ready || !io.tx_byte ||
        !io.tx_complete || !io.fault || !io.de) return false;
    memset(p,0,sizeof(*p));
    p->io=io;
    p->last_poll_ms=now_ms;
    p->next_request_ms=now_ms+QUERY_INTERVAL_MS;
    sweac_turbidity_init(&p->sensor,slave);
    p->io.de(p->io.ctx,false);
    p->started=true;
    return true;
}
void sweac_turbidity_uart_poll(sweac_turbidity_uart *p, uint32_t t) {
    if (!p || !p->started) return;
    if (p->io.fault(p->io.ctx) ||
        (uint32_t)(t-p->last_poll_ms)>MAX_SERVICE_GAP_MS) {
        abort_bus(p,t); /* includes idle noise and missed inter-byte timing */
        p->last_poll_ms=t;
        return;
    }
    p->last_poll_ms=t;
    sweac_turbidity_poll(&p->sensor,t);
    if (p->transmitting && p->sensor.phase!=SWEAC_TURBIDITY_TRANSMITTING) {
        abort_bus(p,t); /* TX timed out: release /RE+DE immediately */
        return;
    }
    /* Drain at most eight bytes; on an overfull FIFO, abort rather than
     * accepting a potentially truncated RTU frame on a later poll. */
    for (unsigned i=0;i<8u;i++) {
        uint8_t byte;
        if (!p->io.rx_byte(p->io.ctx,&byte)) break;
        sweac_turbidity_rx(&p->sensor,byte,t);
        if (i==7u) {
            abort_bus(p,t);
            return;
        }
    }
    if (p->transmitting) {
        if (p->tx_next<8u) {
            if (p->io.tx_ready(p->io.ctx)) {
                if (!p->io.tx_byte(p->io.ctx,p->request[p->tx_next])) {
                    abort_bus(p,t);
                    return;
                }
                ++p->tx_next;
            }
        } else if (p->io.tx_complete(p->io.ctx)) {
            p->io.de(p->io.ctx,false);
            p->transmitting=false;
            sweac_turbidity_tx_done(&p->sensor,t);
        }
        return;
    }
    if ((int32_t)(t-p->next_request_ms)>=0 &&
        sweac_turbidity_begin(&p->sensor,t,p->request)) {
        p->next_request_ms=t+QUERY_INTERVAL_MS;
        p->tx_next=0u;
        p->transmitting=true;
        p->io.de(p->io.ctx,true);
    }
}
