#ifndef SWEAC_TURBIDITY_STM32G474_HAL_H
#define SWEAC_TURBIDITY_STM32G474_HAL_H
#include "sweac_turbidity_uart.h"
/* Call after HAL_Init and clock setup; hardware remains in listen mode on
 * failure. Owns PC10/PC11 USART3 AF7 and PD2 (DE,/RE), no UART interrupts. */
bool sweac_turbidity_stm32g474_start(sweac_turbidity_uart *port,
                                      uint32_t now_ms);
#endif
