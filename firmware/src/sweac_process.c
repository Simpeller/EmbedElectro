#include "sweac_process.h"
#include "sweac_board_pins.h"
#include <stddef.h>
#include <string.h>

/* Assumed durations from the UNO Q reference: not hydraulic qualification.
 * Phase changes revoke the previous SSR grant in sweac_controller_local_request.
 * Pump/valve order must be reviewed against the real fluid paths. */
#define PUMP1_MS 60000u
#define PUMP2_MS 60000u
#define PUMP3_MS 180000u

static bool verified(const sweac_process_inputs *i) {
    return i && i->samples_fresh && i->flow_present && i->leak_safe &&
           i->level_safe && i->physical_enable && i->field_load_qualified &&
           i->emergency_clear;
}
void sweac_process_init(sweac_process *p) {
    if(p) memset(p,0,sizeof(*p));
}
void sweac_process_stop(sweac_process *p) {
    if(p && p->phase!=SWEAC_PROCESS_FAULT) p->phase=SWEAC_PROCESS_IDLE;
}
bool sweac_process_start(sweac_process *p,sweac_process_origin origin,
                         const sweac_process_inputs *i,uint64_t now_ms) {
    if(!p || p->phase!=SWEAC_PROCESS_IDLE ||
       (origin!=SWEAC_PROCESS_LOCAL && origin!=SWEAC_PROCESS_SENSOR_EVENT) ||
       !verified(i) || (p->visited && now_ms<p->last_ms)) return false;
    p->phase=SWEAC_PROCESS_PUMP1;
    p->phase_started_ms=now_ms;
    p->last_ms=now_ms;
    p->visited=true;
    return true;
}
void sweac_process_tick(sweac_process *p,const sweac_process_inputs *i,
                        uint64_t now_ms) {
    if(!p || p->phase==SWEAC_PROCESS_FAULT) return;
    if(p->visited && now_ms<p->last_ms) {p->phase=SWEAC_PROCESS_FAULT;return;}
    p->last_ms=now_ms;p->visited=true;
    if(p->phase==SWEAC_PROCESS_IDLE) return;
    if(!verified(i)) {p->phase=SWEAC_PROCESS_FAULT;return;}
    uint64_t elapsed=now_ms-p->phase_started_ms;
    switch(p->phase) {
    case SWEAC_PROCESS_PUMP1:
        if(elapsed>=PUMP1_MS) {
            p->phase=SWEAC_PROCESS_PUMP2;p->phase_started_ms=now_ms;
        }
        break;
    case SWEAC_PROCESS_PUMP2:
        if(elapsed>=PUMP2_MS) {
            p->phase=SWEAC_PROCESS_PUMP3;p->phase_started_ms=now_ms;
        }
        break;
    case SWEAC_PROCESS_PUMP3:
        if(elapsed>=PUMP3_MS) p->phase=SWEAC_PROCESS_IDLE;
        break;
    default: p->phase=SWEAC_PROCESS_FAULT;break;
    }
}
uint8_t sweac_process_demand(const sweac_process *p) {
    if(!p)return 0;
    switch(p->phase) {
    case SWEAC_PROCESS_PUMP1:
        return (uint8_t)((1u<<SWEAC_SSR_PUMP1)|(1u<<SWEAC_SSR_VALVE1));
    case SWEAC_PROCESS_PUMP2:
        return (uint8_t)((1u<<SWEAC_SSR_PUMP2)|(1u<<SWEAC_SSR_VALVE2));
    case SWEAC_PROCESS_PUMP3: return (uint8_t)(1u<<SWEAC_SSR_PUMP3);
    default:return 0;
    }
}
bool sweac_process_local_reset(sweac_process *p,const sweac_process_inputs *i,
                               uint64_t now_ms) {
    if(!p || p->phase!=SWEAC_PROCESS_FAULT || !verified(i) ||
       (p->visited && now_ms<p->last_ms))return false;
    p->phase=SWEAC_PROCESS_IDLE;p->last_ms=now_ms;
    return true; /* Never restarts outputs. */
}
