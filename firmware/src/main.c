/* Bare STM32G474RET6 bring-up image for the current, incomplete PCB.
 * Intentionally commissioning-inhibited: there is no provisioned key,
 * qualified sensor AFE, authenticated MCU/CM4 link, or local-enable input.
 * Never replace these missing measurements with true in the field.
 */
#include "stm32g4xx_hal.h"
#include <string.h>
#include "sweac_board_pins.h"
#include "sweac_controller.h"
#include "sweac_ssr_stm32g474_hal.h"
#include "sweac_inputs.h"
#include "sweac_soft_i2c_stm32g474_hal.h"
#include "sweac_turbidity_stm32g474_hal.h"
#include "sweac_cm4_stm32g474_hal.h"
#include "sweac_rtd_stm32g474_hal.h"
#ifdef SWEAC_AUX_POWER_CONTROL
#include "sweac_aux_power.h"
#include "sweac_aux_cm4.h"
#endif

static IWDG_HandleTypeDef watchdog;
static RNG_HandleTypeDef rng;
static sweac_controller controller;
static sweac_inputs inputs;
static sweac_soft_i2c board_i2c;
static sweac_turbidity_uart turbidity;
static sweac_cm4_link cm4_link;
static sweac_rtd water_rtd;
static uint64_t milliseconds;
static uint32_t previous_ms;

void SysTick_Handler(void) { HAL_IncTick(); }
/* AUX J1–J6 have no qualified field receiver. Do not install PA4 EXTI or
 * report pulses from stale connector copper. The dedicated PC1 level loop
 * remains separately sampled. Flow/leak safety stays faulted until an
 * actual qualified independent path and firmware contract are installed. */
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
    /* Pumps are external SSR-command channels: the board has no onboard
     * motor driver fault lines (PC13..PC15 are NotConnected in
     * pcb/main.zen and must never be read as health). The only onboard
     * actuator fault is the servo eFuse FLT on PF0 (pulled up; LOW=fault). */
    bool actuators_healthy=
        HAL_GPIO_ReadPin(GPIOF,SWEAC_GPIO_BIT(SWEAC_SERVO_FAULT_PF_PIN))==GPIO_PIN_SET;
    uint32_t t=HAL_GetTick();
    sweac_inputs_sample(&inputs,t,false,
        HAL_GPIO_ReadPin(GPIOC,SWEAC_GPIO_BIT(SWEAC_IN_LEVEL_PC_PIN))==GPIO_PIN_SET);
    /* Pumps = channels 0,1,4 (J24, J25, J26); valves 2,3 (J35, J36) alone
     * require no flow pulse. */
    sweac_input_status sensed=sweac_inputs_status(&inputs,t,
                                     (controller.ssr.commanded_mask&SWEAC_SSR_PUMP_MASK)!=0);
    *out=(sweac_interlocks){0};
    out->supply_ok=cm4_power_good && actuators_healthy;
    out->levels_safe=sensed.leak_safe && sensed.level_safe;
    /* TMP102 is ELECTRONICS temperature, not fluid RTD. Pt1000 data is not
     * valid until the board's measured reference, actual leads and known
     * standards are integrity-provisioned; none are present on this image. */
    out->sensors_fresh=sensed.samples_fresh && sensed.flow_present &&
        sweac_soft_i2c_temperature_fresh(&board_i2c,t) &&
        sweac_rtd_latest(&water_rtd,t).valid;
    /* Network, authorizer and local-enable remain FALSE: this build never
     * energizes an SSR even with closed contact loops and real flow pulses. */
    return true;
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
/* PA7 TIM3_CH2, PB9 TIM4_CH4 and PB13/PB14 HRTIM1_CHC2/CHD1
 * drive the four illumination stage PWM inputs (J13 LED1..LED4). No
 * LED-current/thermal/optical qualification exists: keep all four pins
 * LOW, never enable timer AF/PWM. PB8 is dedicated BOOT0: leave it as input
 * with the external pulldown. USART1 ROM bootloader or J15 SWD recover. */
static void configure_sources_off(void) {
    const uint32_t pins=SWEAC_LED_BITS|SWEAC_GPIO_BIT(SWEAC_MCU_ALIVE_PB_PIN);
    __HAL_RCC_GPIOB_CLK_ENABLE();
    HAL_GPIO_WritePin(GPIOB,pins,GPIO_PIN_RESET); /* preload before output mode */
    GPIO_InitTypeDef led={0};
    led.Pin=pins;
    led.Mode=GPIO_MODE_OUTPUT_PP;
    led.Pull=GPIO_PULLDOWN;
    led.Speed=GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(GPIOB,&led);
    __HAL_RCC_GPIOA_CLK_ENABLE();
    HAL_GPIO_WritePin(GPIOA,SWEAC_GPIO_BIT(SWEAC_LED1_PA_PIN),GPIO_PIN_RESET);
    led.Pin=SWEAC_GPIO_BIT(SWEAC_LED1_PA_PIN);
    HAL_GPIO_Init(GPIOA,&led);
}
/* Keep U42 in reset while U40 owns SPI1. PB15/COND_CS remains
 * deselected by its external pull-up. Do not drive an excitation waveform
 * until the EC calibration and sense paths have passed bring-up. */
static void hold_conductivity_in_reset(void) {
    const uint32_t reset_pin=SWEAC_GPIO_BIT(SWEAC_COND_RESET_N_PB_PIN);
    __HAL_RCC_GPIOB_CLK_ENABLE();
    HAL_GPIO_WritePin(GPIOB,reset_pin,GPIO_PIN_RESET);
    GPIO_InitTypeDef reset={0};
    reset.Pin=reset_pin;
    reset.Mode=GPIO_MODE_OUTPUT_OD;
    reset.Pull=GPIO_NOPULL;
    reset.Speed=GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(GPIOB,&reset);
}
/* Heartbeat shows only that this MCU loop is alive. It does NOT show field
 * wiring safety, permission, a running CM4 or a safe-to-power indication. */
static void pulse_mcu_alive(void) {
    HAL_GPIO_WritePin(GPIOB,SWEAC_GPIO_BIT(SWEAC_MCU_ALIVE_PB_PIN),
                      (HAL_GetTick()%500u)<50u ? GPIO_PIN_SET : GPIO_PIN_RESET);
}
/* Safe actuator pin configuration: servo PWM (PA15) LOW and its separate
 * eFuse EN (PB12) LOW; PF0 servo fault input. Pins that are NotConnected
 * in pcb/main.zen (PC13..PC15, PF1 and reserved PA0..PA3, PB1) are set
 * to analog mode: never driven and never read. PB15 COND_CS, PB2
 * COND_RESET_N and PC12 COND_IRQ are assigned to the AD5941, not AUX;
 * only the active-low reset is driven until EC bring-up.
 * A timed servo pulse generator must be
 * implemented and tested before commissioning. */
static void configure_actuators_off(void) {
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();
    __HAL_RCC_GPIOF_CLK_ENABLE();
    HAL_GPIO_WritePin(GPIOA,SWEAC_GPIO_BIT(SWEAC_SERVO_PWM_PA_PIN),GPIO_PIN_RESET);
    HAL_GPIO_WritePin(GPIOB,SWEAC_GPIO_BIT(SWEAC_SERVO_EN_PB_PIN),GPIO_PIN_RESET);
    GPIO_InitTypeDef io={0};
    io.Mode=GPIO_MODE_OUTPUT_PP;
    io.Pull=GPIO_PULLDOWN;
    io.Speed=GPIO_SPEED_FREQ_LOW;
    io.Pin=SWEAC_GPIO_BIT(SWEAC_SERVO_PWM_PA_PIN);
    HAL_GPIO_Init(GPIOA,&io);
    io.Pin=SWEAC_GPIO_BIT(SWEAC_SERVO_EN_PB_PIN);
    HAL_GPIO_Init(GPIOB,&io);
    io.Mode=GPIO_MODE_INPUT;
    io.Pull=GPIO_NOPULL;  /* physical fault pullup on PCB */
    io.Pin=SWEAC_GPIO_BIT(SWEAC_SERVO_FAULT_PF_PIN);
    HAL_GPIO_Init(GPIOF,&io);
    io.Mode=GPIO_MODE_ANALOG;
    io.Pin=SWEAC_NC_PA_BITS;
    HAL_GPIO_Init(GPIOA,&io);
    io.Pin=SWEAC_NC_PB_BITS;
    HAL_GPIO_Init(GPIOB,&io);
    io.Pin=SWEAC_NC_PC_BITS;
    HAL_GPIO_Init(GPIOC,&io);
    io.Pin=SWEAC_NC_PF_BITS;
    HAL_GPIO_Init(GPIOF,&io);
}
#ifdef SWEAC_AUX_POWER_CONTROL
static sweac_aux_power aux_power;
static sweac_aux_cm4 aux_cm4;
static void aux_cm4_start(void) {
    uint8_t key[32], nonce[16];
    /* AUX needs its own provisioned key and a way to export the boot nonce.
     * This carrier has neither. Keep CM4 power requests disabled. */
    if (unavailable_key(0,key) && hardware_nonce(0,nonce))
        (void)sweac_aux_cm4_init(&aux_cm4,key,nonce);
    memset(key,0,sizeof(key));
}
static void aux_reset_asserted(void *ctx,bool asserted) {
    (void)ctx;
    HAL_GPIO_WritePin(GPIOF,GPIO_PIN_1,asserted ? GPIO_PIN_RESET : GPIO_PIN_SET);
}
static void aux_power_start(void) {
    aux_reset_asserted(0,true);
    GPIO_InitTypeDef reset={.Pin=GPIO_PIN_1,.Mode=GPIO_MODE_OUTPUT_PP,
                           .Pull=GPIO_PULLDOWN,.Speed=GPIO_SPEED_FREQ_LOW};
    HAL_GPIO_Init(GPIOF,&reset);
    sweac_aux_power_start(&aux_power,&board_i2c,aux_reset_asserted,0,HAL_GetTick());
}
static void aux_power_poll(uint32_t ms) {
    if (board_i2c.initialized) sweac_aux_power_poll(&aux_power,TIM5->CNT,ms);
}
#endif
int main(void) {
    HAL_Init();
    sweac_inputs_init(&inputs);
    /* Preload source outputs OFF and PA8 low / PC6..PC9 and PC0 high
     * BEFORE any potentially failing clock or peripheral setup. */
    configure_sources_off();
    hold_conductivity_in_reset();
    configure_actuators_off();
    sweac_ssr_gpio safe=sweac_ssr_stm32g474_hal_gpio();
    if (!safe.configure_safe(0)) for (;;) { }
    if (!start_hsi16()) for (;;) { }
    /* PA10 receives bounded advisory frames from CM4; normal firmware
     * leaves PA9 analog. Bench-only TX emits explicitly invalid samples.
     * Parsing does not feed a permission, interlock, field load or watchdog. */
    sweac_cm4_link_init(&cm4_link);
    bool cm4_rx_ready=sweac_cm4_stm32g474_start();
    sweac_cm4_link_io cm4_rx=sweac_cm4_stm32g474_rx_io();
    /* PB10/PB11 lack I2C2 AF on this G474. A failed GPIO/TIM5 setup leaves
     * temperature permanently invalid and all control outputs inhibited. */
    (void)sweac_soft_i2c_stm32g474_start(&board_i2c,HAL_GetTick());
#ifdef SWEAC_AUX_POWER_CONTROL
    aux_power_start();
#endif
    /* ADC SPI1 configures and reads U40; its unprovisioned RTD is diagnostic, never an
     * actuator permission. Any ID/SPI/config/cal failure stays invalid. */
    (void)sweac_rtd_stm32g474_start(&water_rtd,HAL_GetTick());
    if (!start_rng()) for (;;) { }
#ifdef SWEAC_AUX_POWER_CONTROL
    aux_cm4_start();
#endif
    /* Board source now supplies ADM2587EBRWZ VCC from V3V3 rather than V5
     * (ADI Rev H: VIH=0.7*VCC for DE/RE/TxD; 5V needed >=3.5V HIGH).
     * PCB synchronization alone is not interface qualification: verify
     * PC11 RxD voltage, rail budget, isolator power sequence, isolated
     * field wiring and probe supply before enabling this optional poller.
     * This define is deliberately absent from platformio.ini; no probe
     * receives 12..24V field power from this board or firmware. */
    bool turbidity_ready=false;
#ifdef SWEAC_TURBIDITY_ELECTRICAL_INTERFACE_VALIDATED
    turbidity_ready=sweac_turbidity_stm32g474_start(&turbidity,HAL_GetTick());
#endif
    __HAL_RCC_GPIOC_CLK_ENABLE();
    __HAL_RCC_GPIOA_CLK_ENABLE();
    GPIO_InitTypeDef input={0};
    /* PC1 is the separately wired level contact (J14); PC5 is CM4 RUN_PG.
     * AUX pins PC2/3/4 and PA4/5/6 are deliberately left analog/Hi-Z. */
    input.Pin=SWEAC_GPIO_BIT(SWEAC_IN_LEVEL_PC_PIN)|SWEAC_GPIO_BIT(SWEAC_CM4_PG_PC_PIN);
    input.Mode=GPIO_MODE_INPUT;
    input.Pull=GPIO_NOPULL; /* board has independent default-low bias */
    HAL_GPIO_Init(GPIOC,&input);
    input.Mode=GPIO_MODE_ANALOG;
    input.Pull=GPIO_NOPULL;
    input.Pin=SWEAC_GPIO_BIT(SWEAC_IN_D5_PC_PIN)|SWEAC_GPIO_BIT(SWEAC_IN_D6_PC_PIN)|
              SWEAC_GPIO_BIT(SWEAC_IN_D7_PC_PIN);
    HAL_GPIO_Init(GPIOC,&input);
    input.Pin=SWEAC_GPIO_BIT(SWEAC_IN_FLOW_PA_PIN)|SWEAC_GPIO_BIT(SWEAC_IN_LEAK_PA_PIN)|
              SWEAC_GPIO_BIT(SWEAC_IN_D4_PA_PIN);
    HAL_GPIO_Init(GPIOA,&input);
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
    /* This revision always fails commissioning: never feed the watchdog
     * here. Safe output latches stay OFF while the optional read-only probe
     * polls, until the watchdog resets the board. No probe measurement can
     * make sweac_controller_start succeed or grant actuator authority. */
    if (!sweac_controller_start(&controller,hw)) for (;;) {
        pulse_mcu_alive();
        sweac_soft_i2c_stm32g474_poll(&board_i2c,HAL_GetTick());
        sweac_rtd_poll(&water_rtd,HAL_GetTick());
        if (cm4_rx_ready) sweac_cm4_link_poll(&cm4_link,cm4_rx,HAL_GetTick());
#ifdef SWEAC_CM4_BENCH_TX_NO_SERVICE
        if (cm4_rx_ready) {
            uint64_t t=now_ms(0);
            sweac_cm4_stm32g474_bench_tx((uint32_t)t,t,&water_rtd);
        }
#endif
        if (turbidity_ready)
            sweac_turbidity_uart_poll(&turbidity,HAL_GetTick());
    }
    for (;;) {
        pulse_mcu_alive();
        uint64_t t=now_ms(0);
        /* Safety tick first; the software I2C poll never blocks or executes
         * within read_interlocks. No measurement grants CM4 authority. */
        if (t-controller.last_tick_ms>=1u && !sweac_controller_tick(&controller))
            for (;;) { } /* Stop feeding watchdog and reset safely. */
        sweac_soft_i2c_stm32g474_poll(&board_i2c,(uint32_t)t);
#ifdef SWEAC_AUX_POWER_CONTROL
        aux_power_poll((uint32_t)t);
#endif
        sweac_rtd_poll(&water_rtd,(uint32_t)t);
        if (cm4_rx_ready) sweac_cm4_link_poll(&cm4_link,cm4_rx,(uint32_t)t);
#ifdef SWEAC_AUX_POWER_CONTROL
        const bool cm4_power_good=cm4_rx_ready &&
            HAL_GPIO_ReadPin(GPIOC,SWEAC_GPIO_BIT(SWEAC_CM4_PG_PC_PIN))==GPIO_PIN_SET;
        sweac_aux_cm4_poll(&aux_cm4,&aux_power,&cm4_link,cm4_power_good,(uint32_t)t);
#endif
#ifdef SWEAC_CM4_BENCH_TX_NO_SERVICE
        if (cm4_rx_ready)
            sweac_cm4_stm32g474_bench_tx((uint32_t)t,t,&water_rtd);
#endif
        if (turbidity_ready)
            sweac_turbidity_uart_poll(&turbidity,(uint32_t)t);
        /* Never pass turbidity data to sweac_controller authorization. */
    }
}
