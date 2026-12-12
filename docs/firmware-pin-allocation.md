# STM32G474RET6 channel map and service ports — live source contract

The firmware mapping is `firmware/include/sweac_board_pins.h`. It copies the `SWC_MCU` block of `pcb/main.zen` and the connector references in `docs/connector-schedule.md` §1. Change all three together. Pin numbers below were checked against ST DS12288 Table 12 (LQFP64): PA13 = pin 49, PA14 = pin 50, PG10-NRST = pin 7, PB8-BOOT0 = pin 61. ST DS12288 Table 13 gives PB13 HRTIM1_CHC2 AF13 and PB14 HRTIM1_CHD1 AF13 (also TIM1 complementary AF6); the former split in the comments was only a timer-selection documentation conflict. ST Table 13 also proves **PB10 and PB11 have no I2C2 alternate function**: their already-routed-to-TMP102/EEPROM nets must use bounded GPIO open-drain software I2C, not the hardware I2C2 peripheral. Legacy `I2C2_SCL`/`I2C2_SDA` net names are retained to avoid invalidating existing copper. This is the electrical allocation only. The board copper is stale and unrouted, so nothing here is proven on hardware. Keep all SSR, servo and illumination outputs OFF and field wiring disconnected.

**Servo reference migration:** User selected J31 output/J32 supply for the next board revision, but this row and `sweac_board_pins.h` still describe the present J30 output/J31 supply. Present J32 is spectral INT, not 12 V. Keep the field wiring inhibited until source, board, labels, BOM and pad nets agree.

## Actuator channels (isolated 12 V SSR-command outputs)

Channel index = bit in the firmware `commanded_mask`/`approved_mask`. Opto cathode pin LOW = channel ON request, only while PA8 `SSR_MASTER_EN` is HIGH.

| Ch | Bit | MCU | Net | Connector / pins | Function |
|---|---|---|---|---|---|
| 0 | 0x01 | PC6 | SSR_CH_GPIO[0] | J24: 2 = cmd +, 3 = SSR_RETURN (1 = limited aux 12 V) | Pump 1 external SSR |
| 1 | 0x02 | PC7 | SSR_CH_GPIO[1] | J25: 2 / 3 (1 aux) | Pump 2 external SSR |
| 2 | 0x04 | PC8 | SSR_CH_GPIO[2] | J35: 1 = cmd +, 2 = SSR_RETURN | Valve 1 external SSR |
| 3 | 0x08 | PC9 | SSR_CH_GPIO[3] | J36: 1 / 2 | Valve 2 external SSR |
| 4 | 0x10 | PC0 | SSR_CH_GPIO[4] | J26: 2 / 3 (1 aux) | Pump 3 external SSR (PC10 is RS-485 TX) |
| — | — | PA8 | SSR_MASTER_EN | — | Master opto-LED rail, HIGH = permitted; preloaded LOW |

Pump mask = 0x13 (needs a flow pulse); valve mask = 0x0C.

## Other channels

| MCU pin | Assignment | Firmware status |
|---|---|---|
| PA7 / PB9 | LED1 / LED2 PWM (TIM3_CH2 / TIM4_CH4 AF2), J13 pins 1 / 2 | GPIO LOW; PB8 is dedicated BOOT0 with 100 k pulldown; ROM USART1 or J15 SWD recovery. |
| PB13 / PB14 | LED3 / LED4 PWM (HRTIM1_CHC2 / CHD1 AF13), J13 pins 3 / 4 | GPIO LOW until optical commissioning |
| PB0 | Dedicated low-current green MCU-alive indicator, 1 k series and 100 k reset pulldown | Independent heartbeat, not an SSR safety/permission signal. NOT an optical emitter. |
| PA4 | AUX1 provisional receiver output, J1 SIG currently isolated | Analog/Hi-Z, **no EXTI**; old D2 flow is unavailable, so pump flow interlock cannot pass. |
| PA5 | AUX2 provisional receiver output, J2 SIG currently isolated | Analog/Hi-Z; old D3 leak is unavailable and treated as unsafe. |
| PA6, PC2, PC3, PC4 | AUX3–AUX6 provisional receiver outputs, J3–J6 SIG currently isolated | Analog/Hi-Z; never sample or drive until six mode-safe analog/digital interfaces and pin budget are verified. |
| PC1 | Level contact, J14 | Sampled input |
| PA15 / PB12 / PF0 | Servo PWM (TIM2_CH1) / eFuse EN / eFuse FAULT_N, J30 (supply J31) | PWM and EN LOW; PF0 LOW = fault and revokes permission |
| PB3–PB6 | AD7124-8 on SPI1 (SCK, MISO/RDY, MOSI, CS); pH AIN6/AIN7 via LMP91200 (J37), Pt1000 RTD AIN9/AIN10 (J29) | Bounded RTD-only SPI/zero-calibration decoder and host tests implemented; default invalid without physical reference, installed lead and known-standard metrology provisioning. No live temperature claim, pH driver or wet-probe protection. See `docs/water-rtd-acquisition.md`. |
| PB10 / PB11 / PB7 | GPIO open-drain software I²C SCL / SDA (TMP102, EEPROM), TEMP_ALERT; legacy nets `I2C2_SCL`/`I2C2_SDA` | STM32 has no hardware I2C2 function on these pins. Nonblocking TIM5 GPIO bus and TMP102 read-only/EEPROM read-only access host-test and STM32 cross-build; electrical rise-time/bus recovery and actual readings remain untested. Not a water temperature sensor. |
| PA9 / PA10 | USART1 TX / RX ↔ CM4 GPIO15 / GPIO14 | Authenticated link not implemented |
| PC5 | CM4 RUN_PG (buffered) | Input; not a heartbeat |
| PA11 / PA12 | FDCAN1 RX / TX, J8 (J7 termination) | Not implemented |
| PC10 / PC11 / PD2 | USART3 TX / RX (AF7), PD2 **GPIO-controlled** DE (no USART3_DE AF), ADM2587E isolated RS-485, J27 (J28 termination) | Turbidity poller compiled out by default |
| PB2 / PB15 / PC12 | AD5941 `COND_RESET_N` / `COND_CS` / `COND_IRQ`, respectively (U36 pads 26 / 37 / 54) | Assigned in live Zen and board; **not** AUX or NC. Currently no AD5941 driver/readout; passive reset and CS pull-ups are in the schematic. The PCB now connects U36.37, R121.2 and U42.15; physical reset bias and MISO release are not yet verified. Do not reuse these pins. |
| PA13 / PA14 / NRST | SWD, J15 | Flashing / debug port (below) |
| PA0–PA3, PB1, PC13–PC15, PF1 | NotConnected | Analog mode, never driven or read. The former pump fault reads on PC13–PC15 were removed: those pins float on this board. |

## Service ports

### MCU flashing / debug: J15
- **Connector:** Samtec FTSH-105-01-L-DV-K, the keyed Arm Cortex Debug 10-pin header (1.27 mm, 2×5, SMT).
- **Footprint:** local, `pcb/vendor/Connector_Samtec.pretty/`, built from the Samtec FTSH-1XX-DV footprint drawing Rev H: pads 0.74 × 2.79 mm, row centres 4.07 mm.
- **As-built draft placement:** (130, 110) mm beside U36 (the previous (185.5, 110.5) mm description was stale).
- **Pinout:** 1 VTref = V3V3 (sense only), 2 SWDIO, 3/5/9 GND, 4 SWCLK, 6 SWO NC (PB3 is SPI1_SCK), 7 key, 8 NC, 10 nRESET.
- **Probes:** ST-LINK V3 with ARM10 adapter, J-Link with 9-pin Cortex-M adapter, or CMSIS-DAP, through a keyed Samtec FFSD-05-D ribbon.
- **Future commissioning procedure only, NOT authorized on the present draft:** after the PCB and power protection pass checks, a qualified technician powers J12 from a current-limited 12 V source and uses the external SWD probe (probe does not power the board). `pio run -e sweac_g474 -t upload` is a proposed command, not a performed flash or tested hardware procedure. Keep this board unpowered now.
- **Still to verify:**
  - the position of the -K key feature against the Samtec MKT drawing, Fig 2;
  - the FFSD cable stock.

### Trained-model upload: CM4 Ethernet, J9 RJ45
- **Transport:** SSH/SCP to the CM4. No extra connector is added; the user chose the SWD port only.
- **Installer:** `software/edge/sweac_edge.py install-model <model> <model.json>`. It checks the SHA-256 against the manifest, installs atomically into `$SWEAC_MODELS_DIR` (`current` / `previous` symlinks), and `rollback-model` restores the previous model.
- **Limits:** models are advisory only and never produce an SSR grant. CM4 eMMC flashing (nRPIBOOT/USB) is not implemented on this board revision.

## Build target
`platformio.ini` uses `platform = ststm32`, `board = sweac_stm32g474ret6` (`boards/`), `framework = stm32cube` and ST-LINK upload. The current environment cross-builds with `buildProject(environment="sweac_g474")`; compilation is not a hardware test. Legacy connector references elsewhere in this document (including earlier SSR rows) require re-audit against current physical ref/pad nets before use: J34 is now the **service** connector, not a valve connector.
