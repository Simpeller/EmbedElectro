#ifdef SWEAC_STM32G474_HAL
#include "sweac_soft_i2c_stm32g474_hal.h"
#include "stm32g4xx_hal.h"

/* ST DS12288 Table 13 PB10/PB11: no I2C2 AF. GPIO output OD bit=1
 * electrically releases the pin; NEVER select alternate-function mode or
 * push-pull high. Board supplies separate 4.7k pullups to 3.3 V. */
static void scl(void *ctx,bool low) {
    (void)ctx;
    HAL_GPIO_WritePin(GPIOB,SWEAC_GPIO_BIT(SWEAC_SOFT_I2C_SCL_PB_PIN),
                      low?GPIO_PIN_RESET:GPIO_PIN_SET);
}
static void sda(void *ctx,bool low) {
    (void)ctx;
    HAL_GPIO_WritePin(GPIOB,SWEAC_GPIO_BIT(SWEAC_SOFT_I2C_SDA_PB_PIN),
                      low?GPIO_PIN_RESET:GPIO_PIN_SET);
}
static bool scl_high(void *ctx) {
    (void)ctx;
    return HAL_GPIO_ReadPin(GPIOB,SWEAC_GPIO_BIT(SWEAC_SOFT_I2C_SCL_PB_PIN))
           ==GPIO_PIN_SET;
}
static bool sda_high(void *ctx) {
    (void)ctx;
    return HAL_GPIO_ReadPin(GPIOB,SWEAC_GPIO_BIT(SWEAC_SOFT_I2C_SDA_PB_PIN))
           ==GPIO_PIN_SET;
}
bool sweac_soft_i2c_stm32g474_start(sweac_soft_i2c *b,uint32_t ms) {
    if (!b || HAL_RCC_GetPCLK1Freq()!=16000000u ||
        HAL_RCC_GetHCLKFreq()!=16000000u) return false;
    __HAL_RCC_GPIOB_CLK_ENABLE();
    const uint16_t mask=SWEAC_GPIO_BIT(SWEAC_SOFT_I2C_SCL_PB_PIN)|
                        SWEAC_GPIO_BIT(SWEAC_SOFT_I2C_SDA_PB_PIN);
    /* Release both latches BEFORE output-mode transition. No internal pulls:
     * if either external pullup is missing, readback must fail closed. */
    HAL_GPIO_WritePin(GPIOB,mask,GPIO_PIN_SET);
    GPIO_InitTypeDef pins={0};
    pins.Pin=mask;
    pins.Mode=GPIO_MODE_OUTPUT_OD;
    pins.Pull=GPIO_NOPULL;
    pins.Speed=GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(GPIOB,&pins);
    /* TIM5 is 32-bit, APB1=HSI16 with /1 prescaler. Only this driver owns
     * TIM5. 1us resolution, wraps after ~71 minutes; subtraction is safe
     * because every transaction has an 8ms deadline. Do not change the
     * clock tree or TIM5 from another driver while bus transactions run. */
    __HAL_RCC_TIM5_CLK_ENABLE();
    TIM5->CR1=0u;
    TIM5->PSC=15u;
    TIM5->ARR=UINT32_MAX;
    TIM5->EGR=TIM_EGR_UG;
    TIM5->CNT=0u;
    TIM5->CR1=TIM_CR1_CEN;
    sweac_soft_i2c_io io={0,scl,sda,scl_high,sda_high};
    return sweac_soft_i2c_init(b,io,ms);
}
void sweac_soft_i2c_stm32g474_poll(sweac_soft_i2c *b,uint32_t ms) {
    if (b && b->initialized) sweac_soft_i2c_poll(b,TIM5->CNT,ms);
}
#endif
