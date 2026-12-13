#include "sweac_aux_cm4.h"
#include "sweac_safety.h"
#include <string.h>

#define AUX_COMMAND_BYTES 38u
#define AUX_MAX_LEASE_MS 500u

static bool has_nonzero(const uint8_t *bytes,size_t size) {
    uint8_t bits=0u;
    for (size_t i=0;i<size;i++) bits|=bytes[i];
    return bits!=0u;
}

bool sweac_aux_cm4_init(sweac_aux_cm4 *cmd,const uint8_t key[32],
                       const uint8_t nonce[16]) {
    if (!cmd) return false;
    memset(cmd,0,sizeof(*cmd));
    if (!key || !nonce || !has_nonzero(key,32u) || !has_nonzero(nonce,16u))
        return false;
    memcpy(cmd->key,key,sizeof(cmd->key));
    memcpy(cmd->nonce,nonce,sizeof(cmd->nonce));
    cmd->provisioned=true;
    return true;
}

void sweac_aux_cm4_poll(sweac_aux_cm4 *cmd,sweac_aux_power *power,
                       const sweac_cm4_link *link,bool cm4_power_good,
                       uint32_t ms) {
    if (!cmd || !cmd->provisioned || !power) return;
    if (cmd->leased && (!cm4_power_good || (int32_t)(ms-cmd->expires_ms)>=0)) {
        sweac_aux_power_inhibit(power);
        cmd->leased=false;
        return;
    }
    if (!cm4_power_good || !link || !link->telemetry_valid ||
        link->telemetry_length!=AUX_COMMAND_BYTES) return;
    const uint32_t seq=link->telemetry_sequence;
    const uint32_t advance=seq-cmd->last_sequence;
    if (cmd->seen_sequence && (!advance || advance>=UINT32_C(0x80000000))) return;
    cmd->seen_sequence=true;
    cmd->last_sequence=seq;
    const uint8_t *bytes=link->telemetry;
    const uint8_t port=bytes[3];
    const uint16_t lease=(uint16_t)bytes[4]|((uint16_t)bytes[5]<<8);
    const uint32_t age=ms-link->last_telemetry_ms;
    if (bytes[0]!='A' || bytes[1]!='X' || bytes[2]!=1u ||
        (port && (port<2u || port>6u || lease>AUX_MAX_LEASE_MS || age>=lease)) ||
        (!port && (lease || age>AUX_MAX_LEASE_MS))) return;
    uint8_t payload[26], tag[32], difference=0u;
    memcpy(payload,bytes,6u);
    memcpy(payload+6u,cmd->nonce,16u);
    for (unsigned i=0;i<4;i++) payload[22u+i]=(uint8_t)(seq>>(8u*i));
    sweac_hmac_sha256(cmd->key,payload,sizeof(payload),tag);
    for (unsigned i=0;i<sizeof(tag);i++) difference|=tag[i]^bytes[6u+i];
    if (difference) return;
    if (!port) {
        if (!sweac_aux_power_request(power,0u,ms)) sweac_aux_power_inhibit(power);
        cmd->leased=false;
    } else if (sweac_aux_power_request(power,port,ms)) {
        cmd->expires_ms=link->last_telemetry_ms+lease;
        cmd->leased=true;
    }
}
