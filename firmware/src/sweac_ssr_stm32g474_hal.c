/* Exact U36/STM32G474RET6 mapping in pcb/main.zen. This translation unit is
 * intentionally disabled in portable host tests: it needs STM32G4 Cube HAL. */
#ifdef SWEAC_STM32G474_HAL
#include "sweac_ssr_stm32g474_hal.h"
#include "sweac_board_pins.h"

static bool configure_safe(void *unused) {
    (void)unused;
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();
    /* Set inactive output data latches while pins are still inputs; AFTER
     * that, enable output drivers. The PCB's external biases provide OFF
     * while the processor is resetting and pins are high impedance. */
    HAL_GPIO_WritePin(SWEAC_SSR_MASTER_PORT,SWEAC_GPIO_BIT(SWEAC_SSR_MASTER_PIN),GPIO_PIN_RESET);
    HAL_GPIO_WritePin(SWEAC_SSR_CHANNEL_PORT,SWEAC_SSR_CHANNEL_BITS,GPIO_PIN_SET);
    GPIO_InitTypeDef cfg={0};
    cfg.Mode=GPIO_MODE_OUTPUT_PP;
    cfg.Pull=GPIO_NOPULL;
    cfg.Speed=GPIO_SPEED_FREQ_LOW;
    cfg.Pin=SWEAC_GPIO_BIT(SWEAC_SSR_MASTER_PIN);
    HAL_GPIO_Init(SWEAC_SSR_MASTER_PORT,&cfg);
    cfg.Pin=SWEAC_SSR_CHANNEL_BITS;
    HAL_GPIO_Init(SWEAC_SSR_CHANNEL_PORT,&cfg);
    return true; /* HAL_GPIO_Init / WritePin are void; not a pin-health test. */
}
static bool write_pa8(void *unused,bool high) {
    (void)unused;
    HAL_GPIO_WritePin(SWEAC_SSR_MASTER_PORT,SWEAC_GPIO_BIT(SWEAC_SSR_MASTER_PIN),
                      high?GPIO_PIN_SET:GPIO_PIN_RESET);
    return true; /* Latch write success is not output-voltage feedback. */
}
static bool write_pc(void *unused,unsigned pin,bool high) {
    (void)unused;
    if(pin!=0u&&(pin<6u||pin>9u))return false;
    HAL_GPIO_WritePin(SWEAC_SSR_CHANNEL_PORT,SWEAC_GPIO_BIT(pin),high?GPIO_PIN_SET:GPIO_PIN_RESET);
    return true;
}
sweac_ssr_gpio sweac_ssr_stm32g474_hal_gpio(void) {
    sweac_ssr_gpio io={configure_safe,write_pa8,write_pc,0};
    return io;
}
#endif
