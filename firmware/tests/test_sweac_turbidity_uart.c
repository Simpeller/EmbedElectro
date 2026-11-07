#include "sweac_turbidity_uart.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
typedef struct {
    uint8_t sent[16], rx[16];
    unsigned sent_len, rx_len, rx_next;
    bool de, tx_ok, tc, error;
} mock;
static bool rx(void *ctx,uint8_t *b) {
    mock *m=ctx;
    if (m->rx_next>=m->rx_len) return false;
    *b=m->rx[m->rx_next++];
    return true;
}
static bool ready(void *ctx) {(void)ctx;return true;}
static bool put(void *ctx,uint8_t b) {
    mock *m=ctx;
    if (!m->tx_ok) return false;
    assert(m->sent_len<sizeof m->sent && m->de);
    m->sent[m->sent_len++]=b;
    return true;
}
static bool tc(void *ctx) {return ((mock *)ctx)->tc;}
static bool fault(void *ctx) {
    mock *m=ctx;
    bool e=m->error;
    m->error=false;
    return e;
}
static void de(void *ctx,bool on) {((mock *)ctx)->de=on;}
static sweac_turbidity_uart_io io(mock *m) {
    sweac_turbidity_uart_io v={rx,ready,put,tc,fault,de,m};
    return v;
}
static uint16_t crc(const uint8_t *p,unsigned n) {
    uint16_t c=0xffffu;
    for (unsigned i=0;i<n;i++) {
        c^=p[i];
        for (unsigned j=0;j<8;j++)c=(uint16_t)((c>>1)^((c&1u)?0xa001u:0u));
    }
    return c;
}
int main(void) {
    mock m={0};m.tx_ok=true;
    sweac_turbidity_uart p;
    assert(sweac_turbidity_uart_init(&p,io(&m),50,0) && !m.de);
    for (uint32_t t=0;t<500;t++)sweac_turbidity_uart_poll(&p,t);
    assert(m.sent_len==0 && !m.de);
    sweac_turbidity_uart_poll(&p,500);
    assert(m.de && p.transmitting && p.tx_next==0);
    for (uint32_t t=501;t<=508;t++) sweac_turbidity_uart_poll(&p,t);
    assert(m.sent_len==8 && m.sent[0]==50 && m.sent[1]==3 &&
           m.sent[2]==1 && m.sent[3]==1 && m.sent[4]==0 && m.sent[5]==1);
    assert(m.sent[6]==(uint8_t)crc(m.sent,6));
    assert(m.sent[7]==(uint8_t)(crc(m.sent,6)>>8));
    sweac_turbidity_uart_poll(&p,509);
    assert(m.de && p.transmitting); /* TXE without TC must not release DE */
    m.tc=true;
    sweac_turbidity_uart_poll(&p,510);
    assert(!m.de && !p.transmitting &&
           p.sensor.phase==SWEAC_TURBIDITY_RECEIVING);
    m.rx[0]=50;m.rx[1]=3;m.rx[2]=2;m.rx[3]=3;m.rx[4]=0xd9;
    uint16_t c=crc(m.rx,5);
    m.rx[5]=(uint8_t)c;m.rx[6]=(uint8_t)(c>>8);
    for (uint32_t t=511;t<=517;t++) {
        m.rx_len=(unsigned)(t-510);
        sweac_turbidity_uart_poll(&p,t);
    }
    uint16_t value=0;
    assert(sweac_turbidity_get(&p.sensor,517,&value) && value==985);
    for (uint32_t t=518;t<=521;t++)sweac_turbidity_uart_poll(&p,t);
    assert(sweac_turbidity_get(&p.sensor,521,&value));
    /* Any >3 ms scheduler stall revokes data, never touches actuator IO. */
    sweac_turbidity_uart_poll(&p,526);
    assert(!sweac_turbidity_get(&p.sensor,526,&value) && !m.de &&
           p.sensor.result==SWEAC_TURBIDITY_FRAMING);
    for (uint32_t t=527;t<=1026;t++)sweac_turbidity_uart_poll(&p,t);
    assert(m.de && p.transmitting); /* retry only after extended quiet */
    m.error=true;
    sweac_turbidity_uart_poll(&p,1027);
    assert(!m.de && !p.transmitting && !p.sensor.valid);
    for (uint32_t t=1028;t<=1527;t++)sweac_turbidity_uart_poll(&p,t);
    assert(m.de && p.transmitting);
    m.tx_ok=false;
    sweac_turbidity_uart_poll(&p,1528);
    assert(!m.de && !p.transmitting && !p.sensor.valid);
    /* Timeout even without TC must drop DE, not hang indefinitely. */
    m.tx_ok=true;
    for (uint32_t t=1529;t<=2028;t++)sweac_turbidity_uart_poll(&p,t);
    assert(m.de && p.transmitting);
    for (uint32_t t=2029;t<=2230;t++)sweac_turbidity_uart_poll(&p,t);
    assert(!m.de && !p.transmitting && !p.sensor.valid);
    puts("turbidity USART poll scheduling, TC/DE, stall/fault/timeout host tests passed");
    return 0;
}
