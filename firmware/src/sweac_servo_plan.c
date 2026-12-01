#include "sweac_servo_plan.h"

sweac_servo_plan sweac_servo_prepare(uint32_t hz, sweac_servo_limits l,
    uint32_t pulse, bool approved, bool armed, bool interlocks_fresh,
    bool link_fresh, bool fault_n)
{
    sweac_servo_plan p = {0};
    uint32_t divisor = hz / 1000000u;
    if (!approved || !armed || !interlocks_fresh || !link_fresh || !fault_n ||
        hz % 1000000u || !divisor || divisor > 65536u || !l.min_us ||
        l.max_us < l.min_us || l.frame_us <= l.max_us ||
        pulse < l.min_us || pulse > l.max_us) return p;
    p.psc = (uint16_t)(divisor - 1u);
    p.arr = l.frame_us - 1u;
    p.ccr1 = pulse;
    p.enable_power = p.enable_pwm = true;
    return p;
}
