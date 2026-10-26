#ifndef SWEAC_SSR_STM32G474_HAL_H
#define SWEAC_SSR_STM32G474_HAL_H
#include "sweac_ssr.h"
/* Compile firmware/src/sweac_ssr_stm32g474_hal.c with
 * SWEAC_STM32G474_HAL and the STM32G4 Cube HAL in the target environment.
 * Caller must bring up clock, BOR/watchdog, policy and the main loop. */
sweac_ssr_gpio sweac_ssr_stm32g474_hal_gpio(void);
#endif
