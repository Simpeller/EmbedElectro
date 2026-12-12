#ifdef SWEAC_STM32G474_HAL
#include "sweac_rtd_stm32g474_hal.h"
#include "stm32g4xx_hal.h"
static SPI_HandleTypeDef adc_spi;
static bool spi_transfer(void *ctx,const uint8_t *tx,uint8_t *rx,size_t n) {
    (void)ctx;
    if (!tx || !rx || n<1u || n>9u || adc_spi.Instance!=SPI1) return false;
    HAL_GPIO_WritePin(GPIOB,SWEAC_GPIO_BIT(SWEAC_RTD_SPI_CS_PB_PIN),GPIO_PIN_RESET);
    /* HAL timeout bounds each <=9-byte transaction (1 MHz clock) to
     * 2 HAL ticks plus tick granularity. Always release CS on failure. */
    HAL_StatusTypeDef result=HAL_SPI_TransmitReceive(&adc_spi,
            (uint8_t *)tx,rx,(uint16_t)n,2u);
    HAL_GPIO_WritePin(GPIOB,SWEAC_GPIO_BIT(SWEAC_RTD_SPI_CS_PB_PIN),GPIO_PIN_SET);
    return result==HAL_OK;
}
bool sweac_rtd_stm32g474_start(sweac_rtd *d,uint32_t ms) {
    if (!d) return false;
    if (HAL_RCC_GetPCLK2Freq()!=16000000u)
        return sweac_rtd_start(d,(sweac_rtd_spi){0},ms);
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_SPI1_CLK_ENABLE();
    /* PB6 external 10k pull-up and preloaded-high output isolate the ADC
     * throughout GPIO AF switching and SPI reset. STM32G474 DS12288 AF5. */
    HAL_GPIO_WritePin(GPIOB,SWEAC_GPIO_BIT(SWEAC_RTD_SPI_CS_PB_PIN),GPIO_PIN_SET);
    GPIO_InitTypeDef pins={0};
    pins.Pin=SWEAC_GPIO_BIT(SWEAC_RTD_SPI_CS_PB_PIN);
    pins.Mode=GPIO_MODE_OUTPUT_PP;
    pins.Pull=GPIO_NOPULL;
    pins.Speed=GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(GPIOB,&pins);
    pins.Pin=SWEAC_GPIO_BIT(SWEAC_RTD_SPI_SCK_PB_PIN)|
             SWEAC_GPIO_BIT(SWEAC_RTD_SPI_MISO_PB_PIN)|
             SWEAC_GPIO_BIT(SWEAC_RTD_SPI_MOSI_PB_PIN);
    pins.Mode=GPIO_MODE_AF_PP;
    pins.Pull=GPIO_NOPULL;
    pins.Speed=GPIO_SPEED_FREQ_LOW;
    pins.Alternate=GPIO_AF5_SPI1;
    HAL_GPIO_Init(GPIOB,&pins);
    adc_spi.Instance=SPI1;
    adc_spi.Init.Mode=SPI_MODE_MASTER;
    adc_spi.Init.Direction=SPI_DIRECTION_2LINES;
    adc_spi.Init.DataSize=SPI_DATASIZE_8BIT;
    /* AD7124 Rev F serial timing: DIN sampled SCLK rising, DOUT changes
     * on falling. Idle-high CPOL=1, second-edge sample rising (SPI mode 3). */
    adc_spi.Init.CLKPolarity=SPI_POLARITY_HIGH;
    adc_spi.Init.CLKPhase=SPI_PHASE_2EDGE;
    adc_spi.Init.NSS=SPI_NSS_SOFT;
    adc_spi.Init.BaudRatePrescaler=SPI_BAUDRATEPRESCALER_16;
    adc_spi.Init.FirstBit=SPI_FIRSTBIT_MSB;
    adc_spi.Init.TIMode=SPI_TIMODE_DISABLE;
    adc_spi.Init.CRCCalculation=SPI_CRCCALCULATION_DISABLE;
    adc_spi.Init.CRCPolynomial=7;
    adc_spi.Init.NSSPMode=SPI_NSS_PULSE_DISABLE;
    if (HAL_SPI_Init(&adc_spi)!=HAL_OK)
        return sweac_rtd_start(d,(sweac_rtd_spi){0},ms);
    return sweac_rtd_start(d,(sweac_rtd_spi){NULL,spi_transfer},ms);
}
#endif
