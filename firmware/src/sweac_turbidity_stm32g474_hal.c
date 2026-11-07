#ifdef SWEAC_STM32G474_HAL
#include "sweac_turbidity_stm32g474_hal.h"
#include "stm32g4xx_hal.h"

static UART_HandleTypeDef uart3;

/* ST DS12288 Rev 6, Tables 12/13: LQFP64 PC10 pin 52 / PC11 pin 53,
 * USART3_TX/RX AF7. PD2 is a GPIO, not the USART3 automatic DE output.
 * Board: ADM2587EBRWZ DE and /RE share PD2 with a 10k default-low bias. */
void HAL_UART_MspInit(UART_HandleTypeDef *h) {
    if (h->Instance!=USART3) return;
    __HAL_RCC_GPIOC_CLK_ENABLE();
    __HAL_RCC_GPIOD_CLK_ENABLE();
    HAL_GPIO_WritePin(GPIOD,GPIO_PIN_2,GPIO_PIN_RESET);
    GPIO_InitTypeDef pins={0};
    pins.Pin=GPIO_PIN_2;
    pins.Mode=GPIO_MODE_OUTPUT_PP;
    pins.Pull=GPIO_PULLDOWN;
    pins.Speed=GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(GPIOD,&pins);
    __HAL_RCC_USART3_CLK_ENABLE();
    pins.Pin=GPIO_PIN_10|GPIO_PIN_11;
    pins.Mode=GPIO_MODE_AF_PP;
    pins.Pull=GPIO_NOPULL;
    pins.Speed=GPIO_SPEED_FREQ_LOW;
    pins.Alternate=GPIO_AF7_USART3;
    HAL_GPIO_Init(GPIOC,&pins);
}
static void de(void *ctx, bool high) {
    (void)ctx;
    HAL_GPIO_WritePin(GPIOD,GPIO_PIN_2,high?GPIO_PIN_SET:GPIO_PIN_RESET);
}
static bool fault(void *ctx) {
    (void)ctx;
    uint32_t status=USART3->ISR;
    const uint32_t errors=USART_ISR_PE|USART_ISR_FE|USART_ISR_NE|USART_ISR_ORE;
    if (!(status&errors)) return false;
    USART3->ICR=USART_ICR_PECF|USART_ICR_FECF|USART_ICR_NECF|USART_ICR_ORECF;
    if (status&USART_ISR_RXNE_RXFNE) (void)USART3->RDR;
    return true;
}
static bool rx_byte(void *ctx,uint8_t *byte) {
    (void)ctx;
    if (!(USART3->ISR&USART_ISR_RXNE_RXFNE)) return false;
    *byte=(uint8_t)USART3->RDR;
    return true;
}
static bool tx_ready(void *ctx) {
    (void)ctx;
    return (USART3->ISR&USART_ISR_TXE_TXFNF)!=0u;
}
static bool tx_byte(void *ctx,uint8_t byte) {
    (void)ctx;
    if (!tx_ready(ctx)) return false;
    USART3->ICR=USART_ICR_TCCF; /* TC must describe the CURRENT request */
    USART3->TDR=byte;
    return true;
}
static bool tx_complete(void *ctx) {
    (void)ctx;
    return (USART3->ISR&USART_ISR_TC)!=0u;
}
bool sweac_turbidity_stm32g474_start(sweac_turbidity_uart *port,
                                      uint32_t now_ms) {
    __HAL_RCC_GPIOD_CLK_ENABLE();
    HAL_GPIO_WritePin(GPIOD,GPIO_PIN_2,GPIO_PIN_RESET);
    GPIO_InitTypeDef listen={0};
    listen.Pin=GPIO_PIN_2;
    listen.Mode=GPIO_MODE_OUTPUT_PP;
    listen.Pull=GPIO_PULLDOWN;
    listen.Speed=GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(GPIOD,&listen);
    uart3.Instance=USART3;
    uart3.Init.BaudRate=9600;
    uart3.Init.WordLength=UART_WORDLENGTH_8B;
    uart3.Init.StopBits=UART_STOPBITS_1;
    uart3.Init.Parity=UART_PARITY_NONE;
    uart3.Init.Mode=UART_MODE_TX_RX;
    uart3.Init.HwFlowCtl=UART_HWCONTROL_NONE;
    uart3.Init.OverSampling=UART_OVERSAMPLING_16;
    uart3.Init.OneBitSampling=UART_ONE_BIT_SAMPLE_DISABLE;
    uart3.AdvancedInit.AdvFeatureInit=UART_ADVFEATURE_NO_INIT;
    if (HAL_UART_Init(&uart3)!=HAL_OK ||
        HAL_UARTEx_DisableFifoMode(&uart3)!=HAL_OK) {
        de(0,false);
        return false;
    }
    sweac_turbidity_uart_io io={rx_byte,tx_ready,tx_byte,tx_complete,
                                 fault,de,0};
    return sweac_turbidity_uart_init(port,io,SWEAC_TURBIDITY_SLAVE_DEFAULT,
                                     now_ms);
}
#endif
