#include "sweac_safety.h"
#include <string.h>

typedef struct { uint32_t h[8]; uint8_t buf[64]; uint64_t count; } sha_ctx;
static const uint32_t k[64] = {
  0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
  0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
  0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
  0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
  0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
  0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
  0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
  0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2
};
static uint32_t rr(uint32_t x, unsigned n) { return (x>>n)|(x<<(32-n)); }
static void sha_block(sha_ctx *c, const uint8_t *p) {
    uint32_t w[64];
    for (unsigned t=0;t<16;t++) w[t]=((uint32_t)p[4*t]<<24)|((uint32_t)p[4*t+1]<<16)|((uint32_t)p[4*t+2]<<8)|p[4*t+3];
    for (unsigned t=16;t<64;t++) w[t]=w[t-16]+(rr(w[t-15],7)^rr(w[t-15],18)^(w[t-15]>>3))
                                +w[t-7]+(rr(w[t-2],17)^rr(w[t-2],19)^(w[t-2]>>10));
    uint32_t a=c->h[0],b=c->h[1],d=c->h[3],e=c->h[4],f=c->h[5],g=c->h[6],h=c->h[7],cc=c->h[2];
    for (unsigned t=0;t<64;t++) {
        uint32_t x=h+(rr(e,6)^rr(e,11)^rr(e,25))+((e&f)^(~e&g))+k[t]+w[t];
        uint32_t y=(rr(a,2)^rr(a,13)^rr(a,22))+((a&b)^(a&cc)^(b&cc));
        h=g;g=f;f=e;e=d+x;d=cc;cc=b;b=a;a=x+y;
    }
    c->h[0]+=a;c->h[1]+=b;c->h[2]+=cc;c->h[3]+=d;c->h[4]+=e;c->h[5]+=f;c->h[6]+=g;c->h[7]+=h;
}
static void sha_init(sha_ctx *c) {
    static const uint32_t iv[8]={0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
    memcpy(c->h,iv,sizeof(iv)); c->count=0; memset(c->buf,0,sizeof(c->buf));
}
static void sha_update(sha_ctx *c,const uint8_t *p,size_t n) {
    while (n) {
        size_t used=(size_t)(c->count&63u), take=64-used;
        if (take>n) take=n;
        memcpy(c->buf+used,p,take);c->count+=take;p+=take;n-=take;
        if ((c->count&63u)==0) sha_block(c,c->buf);
    }
}
static void sha_final(sha_ctx *c,uint8_t out[32]) {
    uint64_t bits=c->count*8;
    uint8_t pad[72]={0x80}; size_t extra=(size_t)(c->count&63u);
    sha_update(c,pad,extra<56?56-extra:120-extra);
    uint8_t length[8];for (unsigned t=0;t<8;t++) length[7-t]=(uint8_t)(bits>>(8*t));
    sha_update(c,length,8);
    for (unsigned t=0;t<8;t++)for(unsigned j=0;j<4;j++)out[4*t+j]=(uint8_t)(c->h[t]>>(24-8*j));
    memset(c,0,sizeof(*c));
}
void sweac_hmac_sha256(const uint8_t key[32],const uint8_t *msg,size_t len,uint8_t out[32]) {
    uint8_t pad[64],inner[32];sha_ctx c;
    for (unsigned j=0;j<64;j++) pad[j]=(j<32?key[j]:0)^0x36;
    sha_init(&c);sha_update(&c,pad,64);sha_update(&c,msg,len);sha_final(&c,inner);
    for (unsigned j=0;j<64;j++) pad[j]=(j<32?key[j]:0)^0x5c;
    sha_init(&c);sha_update(&c,pad,64);sha_update(&c,inner,32);sha_final(&c,out);
    memset(inner,0,sizeof(inner));memset(pad,0,sizeof(pad));
}
void sweac_grant_mac(const uint8_t key[32],const sweac_grant *g,
                     const uint8_t boot_nonce[16],uint8_t out[32]) {
    uint8_t message[24]={1};
    memcpy(message+1,boot_nonce,16);
    message[17]=(uint8_t)(g->seq>>24);message[18]=(uint8_t)(g->seq>>16);
    message[19]=(uint8_t)(g->seq>>8);message[20]=(uint8_t)g->seq;
    message[21]=(uint8_t)(g->lease_ms>>8);message[22]=(uint8_t)g->lease_ms;
    message[23]=g->requested_mask;
    sweac_hmac_sha256(key,message,sizeof(message),out);
}
void sweac_init(sweac_state *s,const uint8_t boot_nonce[16]) {
    memset(s,0,sizeof(*s));
    if(!boot_nonce)return;
    uint8_t aggregate=0;
    for(unsigned n=0;n<16;n++)aggregate|=boot_nonce[n];
    if(aggregate) {memcpy(s->boot_nonce,boot_nonce,16);s->rng_ready=true;}
}
void sweac_heartbeat(sweac_state *s,uint64_t now_ms,bool sbc_ok,bool network_ok) {
    if(!s)return;
    if (sbc_ok && network_ok) {s->last_heartbeat_ms=now_ms;s->had_heartbeat=true;}
    else {s->had_heartbeat=false;s->had_grant=false;s->approved_mask=0;}
}
void sweac_local_request(sweac_state *s,uint8_t mask) {
    if(!s)return;
    /* Invalid output bits are a fault, never silently truncated to 0x1f. */
    if(mask&(uint8_t)~SWEAC_OUTPUT_MASK)mask=0;
    if(mask!=s->local_request_mask) {
        s->had_grant=false;s->approved_mask=0;
    }
    s->local_request_mask=mask;
}
bool sweac_authorize(sweac_state *s,const sweac_grant *g,const uint8_t key[32],uint64_t now_ms) {
    if(!s||!g||!key||!s->rng_ready||!s->had_heartbeat||g->seq<=s->last_seq||
       !g->lease_ms||g->lease_ms>SWEAC_LEASE_MAX_MS||
       !s->local_request_mask||g->requested_mask!=s->local_request_mask||
       (g->requested_mask&(uint8_t)~SWEAC_OUTPUT_MASK)||now_ms<s->last_heartbeat_ms||
       now_ms-s->last_heartbeat_ms>SWEAC_HEARTBEAT_MAX_MS) return false;
    uint8_t calculated[32];sweac_grant_mac(key,g,s->boot_nonce,calculated);
    unsigned difference=0;for(unsigned j=0;j<32;j++)difference|=calculated[j]^g->mac[j];
    memset(calculated,0,sizeof(calculated));if(difference) return false;
    if(now_ms>UINT64_MAX-g->lease_ms)return false;
    s->last_seq=g->seq;s->lease_deadline_ms=now_ms+g->lease_ms;
    s->approved_mask=g->requested_mask;s->had_grant=true;return true;
}
uint8_t sweac_step(sweac_state *s,const sweac_interlocks *i,uint64_t now_ms) {
    if(!s||!i)return 0;
    if(!i->supply_ok||!i->sbc_ok||!i->network_ok||!i->authorizer_ok||
       !i->sensors_fresh||!i->levels_safe||!i->local_enable||
       !s->had_heartbeat||!s->had_grant||now_ms<s->last_heartbeat_ms||
       now_ms-s->last_heartbeat_ms>SWEAC_HEARTBEAT_MAX_MS||
       now_ms>=s->lease_deadline_ms) {
        s->had_grant=false;s->approved_mask=0;return 0;
    }
    return s->approved_mask&s->local_request_mask&SWEAC_OUTPUT_MASK;
}
