#ifndef SWEAC_CM4_STM32G474_HAL_H
#define SWEAC_CM4_STM32G474_HAL_H
#include "sweac_cm4_link.h"
/* USART1 defaults RX-only PA10 AF7; PA9 is explicitly analog.
 * Call only after HAL clock configuration. Start failure leaves link unused. */
bool sweac_cm4_stm32g474_start(void);
sweac_cm4_link_io sweac_cm4_stm32g474_rx_io(void);
#ifdef SWEAC_CM4_BENCH_TX_NO_SERVICE
#include "sweac_rtd.h"
/* Bench only: physically disconnect J34 before using this image. RUN_PG
 * gates bytes, but it cannot prove that the service mux selected CM4. */
void sweac_cm4_stm32g474_bench_tx(uint32_t tick_ms, uint64_t monotonic_ms,
                                   const sweac_rtd *adc);
#endif
#endif
