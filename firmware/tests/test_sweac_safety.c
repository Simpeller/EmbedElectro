#include "sweac_safety.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static const uint8_t key[32]={0x0b,0x0b,0x0b,0x0b,0x0b,0x0b,0x0b,0x0b,
  0x0b,0x0b,0x0b,0x0b,0x0b,0x0b,0x0b,0x0b,0x0b,0x0b,0x0b,0x0b,0x0b,0x0b,
  0x0b,0x0b,0x0b,0x0b,0x0b,0x0b,0x0b,0x0b,0x0b,0x0b};
static const uint8_t boot_nonce[16]={1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16};
static sweac_interlocks healthy(void) {
    sweac_interlocks i={true,true,true,true,true,true,true};return i;
}
int main(void) {
    sweac_state s; sweac_init(&s,boot_nonce);sweac_interlocks i=healthy();
    assert(sweac_step(&s,&i,0)==0);
    /* Python hashlib HMAC cross-check is also exercised by software/tests/test_edge.py. */
    sweac_heartbeat(&s,100,true,true);
    sweac_grant g={.seq=1,.lease_ms=250,.requested_mask=5};
    sweac_grant_mac(key,&g,boot_nonce,g.mac);
    assert(!sweac_authorize(&s,&g,key,101)); /* No local demand at boot. */
    sweac_local_request(&s,5);
    assert(sweac_authorize(&s,&g,key,101));
    assert(sweac_step(&s,&i,102)==5);
    assert(!sweac_authorize(&s,&g,key,102)); /* replay */
    g.seq++;g.mac[0]^=1;
    assert(!sweac_authorize(&s,&g,key,103)); /* tamper */
    assert(sweac_step(&s,&i,351)==0); /* finite lease, fresh heartbeat irrelevant */
    sweac_heartbeat(&s,400,true,true);
    g.seq++;g.lease_ms=501;sweac_grant_mac(key,&g,boot_nonce,g.mac);
    assert(!sweac_authorize(&s,&g,key,400)); /* cap lifetime */
    g.lease_ms=250;sweac_grant_mac(key,&g,boot_nonce,g.mac);
    assert(sweac_authorize(&s,&g,key,401));
    i.levels_safe=false;assert(sweac_step(&s,&i,402)==0);
    i=healthy();assert(sweac_step(&s,&i,403)==0); /* fault latched until new grant */
    g.seq++;sweac_grant_mac(key,&g,boot_nonce,g.mac);
    assert(sweac_authorize(&s,&g,key,405));assert(sweac_step(&s,&i,406)==5);
    sweac_heartbeat(&s,407,true,false); /* network drops */
    assert(sweac_step(&s,&i,408)==0);
    sweac_heartbeat(&s,410,true,true);
    g.seq++;sweac_grant_mac(key,&g,boot_nonce,g.mac);
    assert(sweac_authorize(&s,&g,key,411));
    i.sbc_ok=false;assert(sweac_step(&s,&i,412)==0);
    i=healthy();g.seq++;sweac_grant_mac(key,&g,boot_nonce,g.mac);
    assert(sweac_authorize(&s,&g,key,413));
    i.sensors_fresh=false;assert(sweac_step(&s,&i,414)==0);
    i=healthy();g.seq++;sweac_grant_mac(key,&g,boot_nonce,g.mac);
    assert(sweac_authorize(&s,&g,key,415));
    assert(sweac_step(&s,&i,711)==0); /* heartbeat timeout, prior grant revoked */
    sweac_heartbeat(&s,720,true,true);
    g.seq++;sweac_grant_mac(key,&g,boot_nonce,g.mac);
    assert(sweac_authorize(&s,&g,key,721));
    i.supply_ok=false;assert(sweac_step(&s,&i,722)==0);
    i=healthy();g.seq++;sweac_grant_mac(key,&g,boot_nonce,g.mac);
    assert(sweac_authorize(&s,&g,key,723));
    i.authorizer_ok=false;assert(sweac_step(&s,&i,724)==0);
    i=healthy();g.seq++;sweac_grant_mac(key,&g,boot_nonce,g.mac);
    assert(sweac_authorize(&s,&g,key,725));
    i.local_enable=false;assert(sweac_step(&s,&i,726)==0);
    /* zero length and all bits fail, no stale permission retained */
    sweac_heartbeat(&s,800,true,true);
    g.seq++;g.lease_ms=0;sweac_grant_mac(key,&g,boot_nonce,g.mac);
    assert(!sweac_authorize(&s,&g,key,800));
    g.lease_ms=200;g.requested_mask=0x20;sweac_grant_mac(key,&g,boot_nonce,g.mac);
    assert(!sweac_authorize(&s,&g,key,800));
    /* A reboot with a fresh entropy-backed challenge invalidates any
       previously captured MAC even when sequence counters restart. */
    const uint8_t next_boot[16]={9,8,7,6,5,4,3,2,1,16,15,14,13,12,11,10};
    sweac_init(&s,next_boot);sweac_heartbeat(&s,900,true,true);
    sweac_local_request(&s,1);
    g.seq=1;g.lease_ms=200;g.requested_mask=1;
    sweac_grant_mac(key,&g,boot_nonce,g.mac);
    assert(!sweac_authorize(&s,&g,key,900));
    sweac_grant_mac(key,&g,next_boot,g.mac);
    assert(sweac_authorize(&s,&g,key,901));
    i=healthy();assert(sweac_step(&s,&i,902)==1);
    sweac_local_request(&s,0);
    assert(sweac_step(&s,&i,903)==0);
    sweac_local_request(&s,1);
    assert(sweac_step(&s,&i,904)==0); /* Re-entry requires a NEW grant. */
    g.seq=2;g.requested_mask=2;
    sweac_grant_mac(key,&g,next_boot,g.mac);
    assert(!sweac_authorize(&s,&g,key,905)); /* Wrong phase mask. */
    sweac_local_request(&s,0xff);
    assert(s.local_request_mask==0); /* Invalid bits fail OFF. */
    sweac_init(&s,NULL);sweac_heartbeat(&s,950,true,true);
    assert(!sweac_authorize(&s,&g,key,951));
    /* First 32 bytes of RFC4231 test key, test cross-language RFC message. */
    uint8_t mac[32];sweac_hmac_sha256(key,(const uint8_t *)"Hi There",8,mac);
    const uint8_t expected[32]={0x19,0x8a,0x60,0x7e,0xb4,0x4b,0xfb,0xc6,
      0x99,0x03,0xa0,0xf1,0xcf,0x2b,0xbd,0xc5,0xba,0x0a,0xa3,0xf3,
      0xd9,0xae,0x3c,0x1c,0x7a,0x3b,0x16,0x96,0xa0,0xb6,0x8c,0xf7};
    assert(memcmp(mac,expected,32)==0);
    puts("safety state machine and HMAC tests passed");
    return 0;
}
