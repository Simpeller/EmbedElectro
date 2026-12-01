#ifndef SWEAC_SERVO_PLAN_H
#define SWEAC_SERVO_PLAN_H
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint32_t frame_us, min_us, max_us;
} sweac_servo_limits;

typedef struct {
    uint16_t psc;
    uint32_t arr, ccr1;
    bool enable_power, enable_pwm;
} sweac_servo_plan;

/* Pure TIM2 planning; no register or GPIO writes. Fault input is active low.
 * Both outputs stay OFF until independently approved, armed and healthy. */
sweac_servo_plan sweac_servo_prepare(uint32_t timer_hz, sweac_servo_limits limits,
    uint32_t pulse_us, bool approved, bool armed, bool interlocks_fresh,
    bool link_fresh, bool fault_n);
#endif
