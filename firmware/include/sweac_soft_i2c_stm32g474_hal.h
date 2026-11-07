#ifndef SWEAC_SOFT_I2C_STM32G474_HAL_H
#define SWEAC_SOFT_I2C_STM32G474_HAL_H
#include "sweac_soft_i2c.h"
/* GPIOB PB10/PB11 open drain, no AF. Requires HSI16/APB1=16MHz and
 * reserves TIM5 for a free-running 32-bit 1MHz clock. HAL tick/interrupts
 * remain enabled; never call from ISR or within controller tick. */
bool sweac_soft_i2c_stm32g474_start(sweac_soft_i2c *bus, uint32_t now_ms);
void sweac_soft_i2c_stm32g474_poll(sweac_soft_i2c *bus, uint32_t now_ms);
#endif
