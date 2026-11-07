#ifndef SWEAC_PROCESS_H
#define SWEAC_PROCESS_H
#include <stdbool.h>
#include <stdint.h>

/* Host-testable candidate process schedule derived from UNO Q's 60/60/180-s
 * motor phases, NOT a released hydraulic programme or a peripheral driver.
 * No GPIO/servo or CM4 callback exists here. Only the MCU-owned controller
 * may translate a verified phase's mask to sweac_controller_local_request(). */
typedef enum {
    SWEAC_PROCESS_IDLE=0, SWEAC_PROCESS_PUMP1, SWEAC_PROCESS_PUMP2,
    SWEAC_PROCESS_PUMP3, SWEAC_PROCESS_FAULT
} sweac_process_phase;
typedef enum {
    SWEAC_PROCESS_LOCAL=0, SWEAC_PROCESS_SENSOR_EVENT,
    SWEAC_PROCESS_CM4_ADVICE, SWEAC_PROCESS_BOOT_PROOF
} sweac_process_origin;
typedef struct {
    bool samples_fresh, flow_present, leak_safe, level_safe;
    bool physical_enable, field_load_qualified, emergency_clear;
} sweac_process_inputs;
typedef struct {
    sweac_process_phase phase;
    uint64_t phase_started_ms, last_ms;
    bool visited;
} sweac_process;

void sweac_process_init(sweac_process *p);
/* Stop is universally allowed. Re-entry needs new verified readings, local
 * permission, and then a fresh exact-mask grant via sweac_controller. */
void sweac_process_stop(sweac_process *p);
bool sweac_process_start(sweac_process *p, sweac_process_origin origin,
                         const sweac_process_inputs *inputs, uint64_t now_ms);
void sweac_process_tick(sweac_process *p, const sweac_process_inputs *inputs,
                        uint64_t now_ms);
/* Never directly write a pin; returns one of {0,0x05,0x0a,0x10}. */
uint8_t sweac_process_demand(const sweac_process *p);
/* A fault requires an explicit physical/local reset with safe new evidence;
 * it must never clear on a sensor profile or CM4 request alone. */
bool sweac_process_local_reset(sweac_process *p,
                               const sweac_process_inputs *inputs,
                               uint64_t now_ms);
#endif
