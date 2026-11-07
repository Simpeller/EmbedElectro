#ifdef SWEAC_STM32G474_HAL
#include "sweac_cm4_stm32g474_hal.h"
#include "stm32g4xx_hal.h"
/* Direct register initialization avoids owning HAL_UART_MspInit, which the
 * independent optional USART3 Modbus receiver already implements. 8N1 RX,
 * no DMA/interrupt and no TX: neither PA9 nor USART1 TDR is ever driven. */
bool sweac_cm4_stm32g474_start(void) {
    __HAL_RCC_GPIOA_CLK_ENABLE();
    GPIO_InitTypeDef pins={0};
    pins.Pin=GPIO_PIN_9;
    pins.Mode=GPIO_MODE_ANALOG;
    pins.Pull=GPIO_NOPULL;
    HAL_GPIO_Init(GPIOA,&pins);
    pins.Pin=GPIO_PIN_10;
    pins.Mode=GPIO_MODE_AF_PP;
    pins.Pull=GPIO_NOPULL;
    pins.Speed=GPIO_SPEED_FREQ_LOW;
    pins.Alternate=GPIO_AF7_USART1;
    HAL_GPIO_Init(GPIOA,&pins);
    __HAL_RCC_USART1_CLK_ENABLE();
    USART1->CR1=0u;
    USART1->CR2=0u;
    USART1->CR3=0u;
    uint32_t clock=HAL_RCC_GetPCLK2Freq();
    if (clock<115200u) return false;
    /* Oversampling 16: integer BRR is rounded to nearest at 16 MHz HSI. */
    USART1->BRR=(clock+57600u)/115200u;
    USART1->ICR=USART_ICR_PECF|USART_ICR_FECF|USART_ICR_NECF|USART_ICR_ORECF;
    USART1->CR1=USART_CR1_RE|USART_CR1_UE;
    return true;
}
static bool rx(void *unused,uint8_t *byte) {
    (void)unused;
    if (!(USART1->ISR&USART_ISR_RXNE_RXFNE)) return false;
    *byte=(uint8_t)USART1->RDR;
    return true;
}
static bool fault(void *unused) {
    (void)unused;
    const uint32_t errors=USART_ISR_PE|USART_ISR_FE|USART_ISR_NE|USART_ISR_ORE;
    uint32_t isr=USART1->ISR;
    if (!(isr&errors)) return false;
    USART1->ICR=USART_ICR_PECF|USART_ICR_FECF|USART_ICR_NECF|USART_ICR_ORECF;
    if (isr&USART_ISR_RXNE_RXFNE) (void)USART1->RDR;
    return true;
}
sweac_cm4_link_io sweac_cm4_stm32g474_rx_io(void) {
    sweac_cm4_link_io io={rx,fault,0};
    return io;
}
#endif
