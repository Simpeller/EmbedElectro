#include "sweac_aux_cm4.h"
#include "sweac_safety.h"
#include <assert.h>
#include <string.h>

static unsigned requests, inhibits;
static uint8_t requested_port;

bool sweac_aux_power_request(sweac_aux_power *power,uint8_t port,uint32_t now_ms) {
    (void)power;
    (void)now_ms;
    ++requests;
    requested_port=port;
    return true;
}

void sweac_aux_power_inhibit(sweac_aux_power *power) {
    (void)power;
    ++inhibits;
}

static void sign(sweac_cm4_link *link,const uint8_t key[32],const uint8_t nonce[16],
                 uint8_t port,uint16_t lease,uint32_t seq,uint32_t ms) {
    uint8_t message[26]={'A','X',1u,port,(uint8_t)lease,(uint8_t)(lease>>8)};
    memcpy(message+6u,nonce,16u);
    for (unsigned i=0;i<4;i++) message[22u+i]=(uint8_t)(seq>>(8u*i));
    memcpy(link->telemetry,message,6u);
    sweac_hmac_sha256(key,message,sizeof(message),link->telemetry+6u);
    link->telemetry_length=38u;
    link->telemetry_valid=true;
    link->telemetry_sequence=seq;
    link->last_telemetry_ms=ms;
}

int main(void) {
    uint8_t key[32]={1u},nonce[16]={2u};
    sweac_aux_cm4 cmd;
    sweac_aux_power power={0};
    sweac_cm4_link link={0};
    sign(&link,key,nonce,4u,100u,1u,10u);
    assert(!sweac_aux_cm4_init(&cmd,0,nonce));
    sweac_aux_cm4_poll(&cmd,&power,&link,true,10u);
    assert(requests==0u);
    assert(sweac_aux_cm4_init(&cmd,key,nonce));
    link.telemetry[6]^=1u;
    sweac_aux_cm4_poll(&cmd,&power,&link,true,10u);
    assert(requests==0u);
    sign(&link,key,nonce,4u,100u,2u,11u);
    sweac_aux_cm4_poll(&cmd,&power,&link,true,11u);
    assert(requests==1u && requested_port==4u);
    sweac_aux_cm4_poll(&cmd,&power,&link,true,12u);
    assert(requests==1u);
    sweac_aux_cm4_poll(&cmd,&power,&link,true,111u);
    assert(inhibits==1u);
    sign(&link,key,nonce,6u,501u,3u,120u);
    sweac_aux_cm4_poll(&cmd,&power,&link,true,120u);
    assert(requests==1u);
    sign(&link,key,nonce,5u,100u,4u,121u);
    sweac_aux_cm4_poll(&cmd,&power,&link,true,121u);
    assert(requests==2u && requested_port==5u);
    sweac_aux_cm4_poll(&cmd,&power,&link,false,122u);
    assert(inhibits==2u);
}
