/* Bare STM32G474RET6 bring-up image for the current, incomplete PCB.
 * Intentionally commissioning-inhibited: there is no provisioned key, sensor
 * AFE, authenticated MCU/CM4 link, or local-enable input on this revision.
 * Never replace these missing measurements with true in the field.
 */
#include "stm32g4xx_hal.h"
#include "sweac_controller.h"
#include "sweac_ssr_stm32g474_hal.h"

static IWDG_HandleTypeDef watchdog;
static RNG_HandleTypeDef rng;
static sweac_controller controller;
static uint64_t milliseconds;
static uint32_t previous_ms;

void SysTick_Handler(void) { HAL_IncTick(); }
/* HSI16 is the CPU clock; HSI48 supplies the hardware entropy peripheral.
 * No external crystal is present on the PCB. */
static bool start_hsi16(void) {
    RCC_OscInitTypeDef osc={0};
    RCC_ClkInitTypeDef clk={0};
    osc.OscillatorType=RCC_OSCILLATORTYPE_HSI|RCC_OSCILLATORTYPE_HSI48;
    osc.HSIState=RCC_HSI_ON;
    osc.HSI48State=RCC_HSI48_ON;
    osc.HSICalibrationValue=RCC_HSICALIBRATION_DEFAULT;
    osc.PLL.PLLState=RCC_PLL_OFF;
    if (HAL_RCC_OscConfig(&osc)!=HAL_OK) return false;
    clk.ClockType=RCC_CLOCKTYPE_SYSCLK|RCC_CLOCKTYPE_HCLK|
                  RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
    clk.SYSCLKSource=RCC_SYSCLKSOURCE_HSI;
    clk.AHBCLKDivider=RCC_SYSCLK_DIV1;
    clk.APB1CLKDivider=RCC_HCLK_DIV1;
    clk.APB2CLKDivider=RCC_HCLK_DIV1;
    return HAL_RCC_ClockConfig(&clk,FLASH_LATENCY_0)==HAL_OK;
}
/* Called from only one thread; never block >10 ms in the callbacks. HAL's
 * 32-bit 1-ms counter is extended to 64 bits, so normal 49-day rollover is
 * not mistaken for clock reversal. Tick interrupts must stay enabled. */
static uint64_t now_ms(void *unused) {
    (void)unused;
    uint32_t next=HAL_GetTick();
    milliseconds+=(uint32_t)(next-previous_ms);
    previous_ms=next;
    return milliseconds;
}
static bool sample(void *unused,sweac_interlocks *out) {
    (void)unused;
    /* PC5 receives an Ioff-buffered CM4 RUN_PG, which only confirms the
     * module's power/reset state, not that Linux/network is responding. */
    bool cm4_power_good=HAL_GPIO_ReadPin(GPIOC,GPIO_PIN_5)==GPIO_PIN_SET;
    *out=(sweac_interlocks){0};
    out->supply_ok=cm4_power_good;
    return true; /* All unimplemented interlocks remain FALSE. */
}
void HAL_RNG_MspInit(RNG_HandleTypeDef *handle) {
    if (handle->Instance==RNG) __HAL_RCC_RNG_CLK_ENABLE();
}
static bool start_rng(void) {
    RCC_PeriphCLKInitTypeDef clk={0};
    clk.PeriphClockSelection=RCC_PERIPHCLK_RNG;
    clk.RngClockSelection=RCC_RNGCLKSOURCE_HSI48;
    if (HAL_RCCEx_PeriphCLKConfig(&clk)!=HAL_OK) return false;
    rng.Instance=RNG;
    return HAL_RNG_Init(&rng)==HAL_OK;
}
static bool hardware_nonce(void *unused,uint8_t out[16]) {
    (void)unused;
    uint32_t previous=0,aggregate=0;
    for (unsigned i=0;i<4;i++) {
        uint32_t word=0;
        if (HAL_RNG_GenerateRandomNumber(&rng,&word)!=HAL_OK ||
            (i && word==previous)) {
            for (unsigned j=0;j<16;j++)out[j]=0;
            return false;
        }
        previous=word;
        aggregate|=word;
        for (unsigned j=0;j<4;j++)out[4*i+j]=(uint8_t)(word>>(j*8));
    }
    /* This is a minimal failure/repetition check, not a commissioned entropy
     * certification. Keep actuation disabled until key storage is provided. */
    return aggregate!=0;
}
static bool unavailable_key(void *unused,uint8_t out[32]) {
    (void)unused;(void)out;
    /* Never ship a compiled-in shared key; secure provisioning pending. */
    return false;
}
static bool kick(void *unused) {
    (void)unused;
    return HAL_IWDG_Refresh(&watchdog)==HAL_OK;
}
int main(void) {
    HAL_Init();
    /* Configure PA8 low / PC6..PC9 high BEFORE any potentially failing setup. */
    sweac_ssr_gpio safe=sweac_ssr_stm32g474_hal_gpio();
    if (!safe.configure_safe(0)) for (;;) { }
    if (!start_hsi16()) for (;;) { }
    if (!start_rng()) for (;;) { }
    __HAL_RCC_GPIOC_CLK_ENABLE();
    GPIO_InitTypeDef input={0};
    input.Pin=GPIO_PIN_5;
    input.Mode=GPIO_MODE_INPUT;
    input.Pull=GPIO_NOPULL; /* 100k external pulldown. */
    HAL_GPIO_Init(GPIOC,&input);
    /* 32kHz nominal LSI, /256, reload 125: ~1 s nominal. LSI tolerance
     * and power-off response must be measured, not assumed. Option-byte BOR
     * level must be provisioned with the SWD commissioning procedure. */
    watchdog.Instance=IWDG;
    watchdog.Init.Prescaler=IWDG_PRESCALER_256;
    watchdog.Init.Reload=125u;
    watchdog.Init.Window=IWDG_WINDOW_DISABLE;
    if (HAL_IWDG_Init(&watchdog)!=HAL_OK) for (;;) { }
    sweac_platform hw={0};
    hw.monotonic_ms=now_ms;
    hw.read_interlocks=sample;
    hw.entropy_nonce=hardware_nonce;
    hw.load_key=unavailable_key;
    hw.feed_watchdog=kick;
    hw.gpio=safe;
    /* This revision always fails commissioning. Hardware watchdog resets
     * continuously; all outputs remain biased OFF between resets. */
    if (!sweac_controller_start(&controller,hw)) for (;;) { }
    for (;;) {
        uint64_t t=now_ms(0);
        if (t-controller.last_tick_ms>=1u && !sweac_controller_tick(&controller))
            for (;;) { } /* Stop feeding watchdog and reset safely. */
    }
}
