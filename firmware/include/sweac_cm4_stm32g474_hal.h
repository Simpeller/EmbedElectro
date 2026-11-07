#ifndef SWEAC_CM4_STM32G474_HAL_H
#define SWEAC_CM4_STM32G474_HAL_H
#include "sweac_cm4_link.h"
/* USART1 RX-only PA10 AF7; PA9 is explicitly analog and no TX API exists.
 * Call only after HAL clock configuration. Start failure leaves link unused. */
bool sweac_cm4_stm32g474_start(void);
sweac_cm4_link_io sweac_cm4_stm32g474_rx_io(void);
#endif
