#ifndef SWEAC_BOARD_PINS_H
#define SWEAC_BOARD_PINS_H
/* SW-EAC controller: STM32G474RET6 (LQFP-64) channel map.
 *
 * SINGLE firmware source of the MCU<->board mapping. Every entry is copied
 * from the SWC_MCU pins={...} block of pcb/main.zen and the source connector
 * references in docs/connector-schedule.md section 1. If the schematic
 * changes, change this file and docs/firmware-pin-allocation.md together.
 *
 * Portable part (host tests): plain pin numbers / channel indices.
 * HAL part (SWEAC_STM32G474_HAL): GPIO port handles.
 */

/* ---- Actuator command channels: isolated 12 V SSR-command outputs -------
 * Channel index = bit in sweac_ssr commanded/approved masks.
 * Opto cathode pin LOW = channel ON request; PA8 master HIGH = opto LED rail.
 *   idx  MCU   net             connector  function
 *   0    PC6   SSR_CH_GPIO[0]  J24 pin 2  Pump 1 SSR input (+)   pin 3 SSR_RETURN
 *   1    PC7   SSR_CH_GPIO[1]  J25 pin 2  Pump 2 SSR input (+)   pin 3 SSR_RETURN
 *   2    PC8   SSR_CH_GPIO[2]  J35 pin 1  Valve 1 SSR input (+)  pin 2 SSR_RETURN
 *   3    PC9   SSR_CH_GPIO[3]  J36 pin 1  Valve 2 SSR input (+)  pin 2 SSR_RETURN
 *   4    PC0   SSR_CH_GPIO[4]  J26 pin 2  Pump 3 SSR input (+)   pin 3 SSR_RETURN
 * PC10 is the RS-485 TX pin, which is why channel 4 is on PC0. */
#define SWEAC_SSR_MASTER_PIN      8u   /* PA8  SSR_MASTER_EN, active HIGH */
#define SWEAC_SSR_PUMP1           0u
#define SWEAC_SSR_PUMP2           1u
#define SWEAC_SSR_VALVE1          2u
#define SWEAC_SSR_VALVE2          3u
#define SWEAC_SSR_PUMP3           4u
#define SWEAC_SSR_PUMP_MASK       ((1u<<SWEAC_SSR_PUMP1)|(1u<<SWEAC_SSR_PUMP2)|(1u<<SWEAC_SSR_PUMP3)) /* 0x13 */
#define SWEAC_SSR_VALVE_MASK      ((1u<<SWEAC_SSR_VALVE1)|(1u<<SWEAC_SSR_VALVE2))                     /* 0x0C */
/* GPIOC pin number for SSR channel idx 0..4 */
#define SWEAC_SSR_CHANNEL_PC_PIN(idx) ((idx)==4u ? 0u : 6u+(idx))

/* ---- Illumination (four TPS92612-Q1 stages, J13 Molex 43045-0800) -------
 *   LED1 PA7  TIM3_CH2 AF2   (PB8 is dedicated BOOT0: 100k pulldown)
 *   LED2 PB9  TIM4_CH4 AF2
 *   LED3 PB13 HRTIM1_CHC2 AF13
 *   LED4 PB14 HRTIM1_CHD1 AF13
 * Held GPIO LOW until optical commissioning. */
#define SWEAC_LED1_PA_PIN         7u
#define SWEAC_LED2_PB_PIN         9u
#define SWEAC_LED3_PB_PIN         13u
#define SWEAC_LED4_PB_PIN         14u

/* Independent GREEN MCU-alive indicator D? + 1k series, 100k pulldown.
 * PB0 HIGH lights it; default LOW. NOT a treatment/SSR permission lamp.
 * PB13/14 are optical emitters and must NEVER be used as status LEDs. */
#define SWEAC_MCU_ALIVE_PB_PIN    0u

/* ---- Inactive configurable AUX J1–J6 (GH6) ------------------------------
 * PA4/PA5/PA6/PC2/PC3/PC4 are RESERVED for protected AUX receiver outputs,
 * but J1–J6 field SIG and DATA have no qualified source circuit. Configure
 * every pin analog/Hi-Z, no EXTI, until all six modes have a physical AFE,
 * a resource allocation and board-level proof. No flow/leak grant via AUX.
 * PC1/J14 is the separate level contact; do not disable it. */
#define SWEAC_IN_FLOW_PA_PIN      4u
#define SWEAC_IN_LEAK_PA_PIN      5u
#define SWEAC_IN_D4_PA_PIN        6u
#define SWEAC_IN_D5_PC_PIN        2u
#define SWEAC_IN_D6_PC_PIN        3u
#define SWEAC_IN_D7_PC_PIN        4u
#define SWEAC_IN_LEVEL_PC_PIN     1u

/* ---- Servo (J30 output, J31 supply, TPS25947 eFuse) ---------------------
 *   PA15 SERVO_PWM (TIM2_CH1 AF1), PB12 SERVO_POWER_EN, PF0 SERVO_FAULT_N */
#define SWEAC_SERVO_PWM_PA_PIN    15u
#define SWEAC_SERVO_EN_PB_PIN     12u
#define SWEAC_SERVO_FAULT_PF_PIN  0u

/* ---- Buses ---------------------------------------------------------------
 *   AD7124-8 ADC   SPI1: PB3 SCK, PB4 MISO(DOUT/RDY), PB5 MOSI, PB6 CS
 *                   AIN6/AIN7 = pH (LMP91200 buffer, J37 BNC); RTD J29
 *   GPIO two-wire  PB10 SCL, PB11 SDA (TMP102, EEPROM); PB7 TEMP_ALERT
 *                  PB10/PB11 do NOT have an I2C2 alternate function on
 *                  STM32G474RET6 (ST DS12288 Table 13). Drive LOW or
 *                  RELEASE only; external 4.7k pullups on both lines.
 *   CM4 link       USART1 PA9 TX -> CM4 GPIO15 RX, PA10 RX <- CM4 GPIO14 TX
 *   CM4 power good PC5 (buffered RUN_PG; not a heartbeat)
 *   CAN            FDCAN1 PA11 RX, PA12 TX (J8; J7 termination)
 *   RS-485         USART3 PC10 TX, PC11 RX, PD2 DE (ADM2587E, J27; J28 term)
 *   SWD            PA13 SWDIO, PA14 SWCLK, NRST -> J15 Cortex 10-pin */
#define SWEAC_COND_RESET_N_PB_PIN  2u   /* U42 AD5941 reset, active LOW */
#define SWEAC_RTD_SPI_SCK_PB_PIN  3u
#define SWEAC_RTD_SPI_MISO_PB_PIN 4u
#define SWEAC_RTD_SPI_MOSI_PB_PIN 5u
#define SWEAC_RTD_SPI_CS_PB_PIN   6u
#define SWEAC_CM4_PG_PC_PIN       5u
#define SWEAC_SOFT_I2C_SCL_PB_PIN 10u
#define SWEAC_SOFT_I2C_SDA_PB_PIN 11u
#define SWEAC_TMP102_ADDR_7BIT   0x48u /* ADD0=GND */
#define SWEAC_AT24C256_ADDR_7BIT 0x50u /* A0=A1=A2=GND */

/* ---- Not connected on this revision (configure analog, never drive) -----
 *   PA0 PA1 PA2 PA3 PB1 PC13 PC14 PC15 PF1.
 * PB2=COND_RESET_N, PB15=COND_CS, PC12=COND_IRQ on the live Zen netlist;
 * PB2 holds the AD5941 in reset; PB15 and PC12 remain reserved for EC. */

#ifdef SWEAC_STM32G474_HAL
#include "stm32g4xx_hal.h"
#define SWEAC_GPIO_BIT(n)         ((uint16_t)(1u<<(n)))
#define SWEAC_SSR_MASTER_PORT     GPIOA
#define SWEAC_SSR_CHANNEL_PORT    GPIOC
#define SWEAC_SSR_CHANNEL_BITS    (GPIO_PIN_0|GPIO_PIN_6|GPIO_PIN_7|GPIO_PIN_8|GPIO_PIN_9)
#define SWEAC_LED_PORT            GPIOB
#define SWEAC_LED_BITS            (GPIO_PIN_9|GPIO_PIN_13|GPIO_PIN_14)
#define SWEAC_NC_PA_BITS          (GPIO_PIN_0|GPIO_PIN_1|GPIO_PIN_2|GPIO_PIN_3)
#define SWEAC_NC_PB_BITS          (GPIO_PIN_1)
#define SWEAC_NC_PC_BITS          (GPIO_PIN_13|GPIO_PIN_14|GPIO_PIN_15)
#define SWEAC_NC_PF_BITS          (GPIO_PIN_1)
#endif
#endif
