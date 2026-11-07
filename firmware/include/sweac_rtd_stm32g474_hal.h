#ifndef SWEAC_RTD_STM32G474_HAL_H
#define SWEAC_RTD_STM32G474_HAL_H
#include "sweac_board_pins.h"
#include "sweac_rtd.h"
#ifdef SWEAC_STM32G474_HAL
/* Exclusive owner SPI1 PB3 SCK, PB4 DOUT/RDY, PB5 DIN; PB6 GPIO CS.
 * Configure after HSI16 (PCLK2=16MHz); CS released even on SPI timeout.
 * No physical validation until SPI/RTD bench bring-up. */
bool sweac_rtd_stm32g474_start(sweac_rtd *d,uint32_t ms);
#endif
#endif
