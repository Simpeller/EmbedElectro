#include <assert.h>
#include "sweac_servo_plan.h"

int main(void)
{
    const sweac_servo_limits synthetic = {20000, 1000, 2000};
    for (unsigned mask = 0; mask < 32; ++mask) {
        sweac_servo_plan p = sweac_servo_prepare(16000000, synthetic, 1500,
            mask&1, mask&2, mask&4, mask&8, mask&16);
        assert(p.enable_power == (mask==31) && p.enable_pwm == (mask==31));
        if (mask==31) assert(p.psc==15 && p.arr==19999 && p.ccr1==1500);
        else assert(p.ccr1==0);
    }
    assert(!sweac_servo_prepare(16000001, synthetic, 1500,1,1,1,1,1).enable_pwm);
    assert(!sweac_servo_prepare(16000000, synthetic, 2001,1,1,1,1,1).enable_power);
    assert(!sweac_servo_prepare(16000000, (sweac_servo_limits){0}, 0,1,1,1,1,1).enable_power);
}
