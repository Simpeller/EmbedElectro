#ifndef SWEAC_SSR_H
#define SWEAC_SSR_H
#include <stdbool.h>
#include <stdint.h>
#include "sweac_safety.h"

/* Board pcb/main.zen: PA8 = master permission (HIGH enables the opto LED rail);
 * PC6, PC7, PC8, PC9, PC0 = SSR1..5 opto cathodes (LOW requests ON).
 * SSR_RETURN is an isolated field return, NEVER an MCU GPIO/logic GND.
 * This is a hardware-adapter contract, not an alternate authorizer. */
typedef struct {
    /* Driver must set the output latch BEFORE enabling output mode: PA8=LOW,
     * PC6..PC9 and PC0=HIGH. Return false for failure; never perform a network call. */
    bool (*configure_safe)(void *context);
    bool (*write_pa8)(void *context, bool high);
    bool (*write_pc)(void *context, unsigned pin, bool high);
    void *context;
} sweac_ssr_gpio;

typedef struct {
    sweac_ssr_gpio gpio;
    bool initialized;
    uint8_t commanded_mask;
} sweac_ssr_driver;

/* Only after GPIO clocks are ready, before bringing up any other system.
 * Outputs remain OFF; init never enables the master. */
bool sweac_ssr_init(sweac_ssr_driver *driver, sweac_ssr_gpio gpio);
/* Called at least every 10 ms and on every received fault / link-loss event.
 * Revokes master FIRST on all faults. If a GPIO operation fails, attempts
 * emergency OFF and returns false; physical OFF cannot be certified if the
 * MCU is stuck, watchdog absent, or a pin/driver is damaged. */
bool sweac_ssr_update(sweac_ssr_driver *driver, sweac_state *policy,
                      const sweac_interlocks *interlocks, uint64_t now_ms);
bool sweac_ssr_emergency_off(sweac_ssr_driver *driver);
#endif
