# Motherboard connector schedule — authoritative draft, NOT a field-wiring release

**Current audit supersedes the dated tables below for the reviewed connectors.** See the [v0.5 revision audit](motherboard-v05-review.md): J1–J6 are inactive GH6 ports, J14 is the independent level contact, J30 is servo output, J31 is servo supply input, J32 is spectral interrupt, J34 is PH6 service, and J35/J36 are the only two valve commands. The proposed J31/J32 servo numbering below is not implemented. Treat all placement and fabrication results below as historical, not release evidence.

**Authority and scope.** This is the draft **source-net/pinout** connector schedule, not an as-built cable plan. On the inspected PCB SHA-256 `424d01c075d0e9d9adc689259482f03216f4ae6ad92edeb0498c371dc417c2d4`, there are 339 footprints and 367 physical nets; the table has NOT been reverified in full against all footprints, and its older position entries are provisional. For any individual connector, re-inspect pad nets, footprint pose and mating geometry before relying on it. Section 2 records a superseded pre-sync board ONLY. Copper is incomplete; **this is not a released field-wiring map**.

**Status: engineering draft.** The latest `runPcbChecks` (2026-11-07 11:58 UTC, `.embedr/agent-artifacts/pcb-checks-90eba0a6-4e65-41f9-99d4-5643b6156e82.json`) has Zen ERC PASS, PCBWay DFM PASS, and KiCad DRC FAIL: 139 unconnected errors and 5 silkscreen warnings. An as-built render and placement inspection found J36's envelope crossing the right edge; visual review cannot establish enclosure fit. The user selected **J31 servo output/J32 servo supply** for the *next* revision. Those are NOT the present board refs (J30 output/J31 supply/J32 spectral INT). The reference swap is pending a source+PCB+silkscreen+BOM/pad-net reconciliation; never interpret the target as current wiring. **Do not wire, energize, fabricate, quote or order.**

**Reading the table.** `T2` = Phoenix Contact **1715721** MKDS 1,5/2-5,08 fixed horizontal two-pole screw terminal. `T3` = Phoenix Contact **1715734** MKDS 1,5/3-5,08 fixed horizontal three-pole. `S2`/`S3` = Phoenix **1711725** / **1711738** higher-current fixed terminals. `H2` = Amphenol ICC **10129378-902002BLF** 2.54 mm 1×2 header. `H6` = Amphenol ICC **10129378-906001BLF** 2.54 mm 1×6 header. Fixed screw terminals accept stripped wire or ferrules and have **no pluggable mating housing**; they are retained only where no qualified device mate exists. "OPEN" means no purchased mate may be specified yet.

Distinct returns are **not** interchangeable: logic `GND`, isolated `SSR_RETURN` and `RS485_ISOGND` are separate domains. A cable shield or connector shell is never automatically a signal return.

---

### Servo supply and output

J31 pin 1 takes externally regulated 4–12 V DC as a design range. J31 pin 2 is ground. Set the supply to the servo's rated voltage before connecting it. The eFuse switches the input voltage through to J30.

J30 uses Phoenix Contact MKDS 3/3-5.08 (1711738). Pin 1 is protected servo power, pin 2 is ground, and pin 3 is position PWM. For the AGFRC B53BHP V2, use 6 V as the initial setpoint within its 4.8–8.4 V rating. Reserve 12 V for an actuator rated for that supply and compatible with position PWM.

Bench qualification is pending for the full input range, servo inrush and peak current, PWM threshold, and output behavior with servo power disabled. The eFuse's nominal overvoltage threshold protects the upper end of the board's range. Correct supply selection is required for lower-voltage servos.

## 1. Authoritative source connector schedule

| Reference | Function | Board connector MPN | Mating connector / cable MPN | Numbered pinout (source nets) | Voltage / current | Shield / ground | Location | Population option |
|---|---|---|---|---|---|---|---|---|
| J1 | Flow pulse input (provisional D2) | T3 | **OPEN** — no keyed mate; bare wire only | 1 AUX_D2_3V3; 2 AUX_D2_FIELD; 3 GND | 3.3 V logic only; sensor supply, pulse rate, pull-up and fault behaviour **OPEN** | Logic GND; no shield terminal | PCB (46, 40.5) | Fitted prototype, not released |
| J2 | Leak sensor (D3) | T3 | **OPEN** | 1 AUX_D3_3V3; 2 AUX_D3_FIELD; 3 GND | 3.3 V only; no cable-break detection | Logic GND | PCB (46, 60) | Fitted prototype |
| J3 | Digital AUX D4 | T3 | **OPEN** | 1 AUX_D4_3V3; 2 AUX_D4_FIELD; 3 GND | 3.3 V only — never 5/12/24 V | Logic GND | PCB (46, 80.5) | Spare |
| J4 | Digital AUX D5 | T3 | **OPEN** | 1 AUX_D5_3V3; 2 AUX_D5_FIELD; 3 GND | 3.3 V only | Logic GND | PCB (46, 99) — left (verified pad 1) | Spare |
| J5 | Digital AUX D6 | T3 | **OPEN** | 1 AUX_D6_3V3; 2 AUX_D6_FIELD; 3 GND | 3.3 V only | Logic GND | PCB (46, 116.5) — left (placement inspection) | Spare |
| J6 | Digital AUX D7 | T3 | **OPEN** | 1 AUX_D7_3V3; 2 AUX_D7_FIELD; 3 GND | 3.3 V only | Logic GND | PCB (46, 134) — left (verified pad 1) | Spare |
| J7 | CAN 120 Ω termination link | H2 | 2.54 mm shunt, MPN **OPEN** | 1 CAN_H; 2 CAN_TERM_LINK → 120 Ω → CAN_L | Passive | Logic domain | PCB (188.5, 157.5) | Optional termination |
| J8 | CAN bus | T3 | **OPEN** — keyed field mate not selected | 1 CAN_H; 2 CAN_L; 3 GND | TCAN332 3.3 V transceiver; bus potential and rating **OPEN** | Logic GND; shield not terminated | PCB (168, 159.5) | Optional bus population |
| J9 | Ethernet RJ45 MagJack | TRJG0926HENL | Standard 8P8C plug; exact cable/shield assembly **OPEN** | 1/2 TRD0±; 3/6 TRD1±; 4/5 CT; 7/8 TRD2±; 9/10 TRD3±; 11–14 NC; 15–18 LED refs; 19/20 GND; shield pads per drawing | CM4 gigabit differential; chassis scheme **OPEN** | Shield per manufacturer drawing, **not** tied to logic GND | PCB (224, 158) — locked; 0.29 mm margin, mechanical fit unqualified | Required; 0.29 mm courtyard margin and missing 3D model — **not fit-qualified** |
| J10 | Socketed wireless CM4 | 2 × Hirose DF40C-100DS-0.4V(51), drawn as one 200-pad composite | Raspberry Pi **CM4102016** module | Pins 1–200 per CM4 drawing; 77/79/81/83/85/87 V5; CSI/Ethernet/UART and 1.8/3.3 V domains per schematic | 5 V CM4; peak input and antenna clearance **OPEN** | — | PCB (119, 96.5) | Required |
| J11 | CSI0 22-way FPC | Hirose FH12-22S-0.5SH(55) | Exact 0.5 mm FPC + camera **OPEN**; thickness and contact side unproved | 1/4/7/10/13/16/19 GND; 2/3 D0±; 5/6 D1±; 8/9 CLK±; 11/12/14/15 NC; 17 CAM_ENABLE; 18 CAM_TRIGGER; 20/21 SCL/SDA; 22 CAM_V3V3_PROTECTED | 3.3 V protected camera supply; current/impedance **OPEN** | GND on 1/4/7/10/13/16/19 | PCB (84, 28.5) | Required |
| J12 | **12 V nominal main logic input** | T2 | **OPEN** — keyed, locking power mate not selected | 1 VIN_RAW (+); 2 GND (−) | 12 V nominal; 3 A very-fast fuse (2.25 A at 75% derating) and SMBJ18A clamp (Vr 18 V, Vc 29.2 V) requalified in source 2026-11-06; site range and measured peak/inrush **OPEN** | Logic GND | PCB (58, 149.5) | Required; silkscreen now `12V LOGIC IN` |
| J13 | Four-source emitter bank | Molex **43045-0800** (2×04, 3.00 mm, right-angle) | Molex **43025-0800** housing + 8 × **43030-0001** crimp contacts | 1 LED_1_SET; 2 LED_2_SET; 3 LED_3_SET; 4 LED_4_SET; 5–8 GND | Four TPS92612-Q1 stages, ≈20 mA each nominal; Vf, 5 V headroom and thermal **OPEN** | Returns on **logic GND**, not isolated | PCB (249.5, 143) — optical connector; mating clearance unqualified | Required, placed; unrouted |
| J14 | Level contact | T3 | **OPEN** | 1 LEVEL_CONTACT_3V3; 2 LEVEL_CONTACT_FIELD; 3 GND | Limited 3.3 V NC dry-contact draft; open reads LOW; short across contact undetected | Logic GND | PCB (158, 26.5) | Required |
| J15 | **MCU flashing/debug port** (Arm Cortex Debug 10-pin SWD) | Samtec **FTSH-105-01-L-DV-K** (2×5, 1.27 mm, SMT, keyed); local footprint from Samtec FTSH-DV footprint Rev H | Samtec **FFSD-05-D-06.00-01-N** keyed ribbon (stock unverified) → ST-LINK V3 ARM10 / J-Link 9-pin Cortex-M / CMSIS-DAP | 1 VTref = V3V3 (sense); 2 SWDIO (PA13); 3 GND; 4 SWCLK (PA14); 5 GND; 6 SWO NC; 7 key NC; 8 NC; 9 GND; 10 nRESET (NRST) | 3.3 V reference; probe must not power the board | GND | PCB (130, 110), beside U36; keyed cable fit open | Service, fitted |
| J16 | Raw photodiode 1 | T2 **unqualified for low leakage** | **OPEN** — shielded low-leakage detector assembly | 1 OPT_PD_1_SUM; 2 GND | High-impedance OPA320 TIA; bias, cable capacitance and leakage **OPEN** | GND is **not** a qualified guard or shield | PCB (46, 105) | Required |
| J17 | Photodiode 1 gain link | H2 | 2.54 mm shunt **OPEN** | 1 OPT_PD_1_OUT; 2 OPT_PD_1_GAIN_LINK | Internal 3.3 V TIA loop | — | PCB (98, 147) | Service |
| J18 | Raw photodiode 2 | T2 **unqualified** | **OPEN** | 1 OPT_PD_2_SUM; 2 GND | As J16 | As J16 | PCB (46, 121) | Required |
| J19 | Photodiode 2 gain link | H2 | Shunt **OPEN** | 1 OPT_PD_2_OUT; 2 OPT_PD_2_GAIN_LINK | Internal | — | PCB (99, 138.5) | Service |
| J20 | Raw photodiode 3 | T2 **unqualified** | **OPEN** | 1 OPT_PD_3_SUM; 2 GND | As J16 | As J16 | PCB (120, 159.5) | Required |
| J21 | Photodiode 3 gain link | H2 | Shunt **OPEN** | 1 OPT_PD_3_OUT; 2 OPT_PD_3_GAIN_LINK | Internal | — | PCB (130, 147) | Service |
| J22 | Raw photodiode 4 | T2 **unqualified** | **OPEN** | 1 OPT_PD_4_SUM; 2 GND | As J16 | As J16 | PCB (144, 159.5) | Required |
| J23 | Photodiode 4 gain link | H2 | Shunt **OPEN** | 1 OPT_PD_4_OUT; 2 OPT_PD_4_GAIN_LINK | Internal | — | PCB (129, 138.5) | Service |
| J24 | Pump 1 SSR command | T3 | **OPEN** — external SSR input cable | 1 PUMP_1_AUX_12V_LIMITED (always on); 2 SSR_CH_1_OUT_POS (switched); 3 SSR_RETURN | Isolated 12 V through 680 Ω; external SSR input contract **OPEN** | `SSR_RETURN` isolated — **never** logic GND | PCB (166.5, 26) | Required; **not motor phases** |
| J25 | Pump 2 SSR command | T3 | **OPEN** | 1 PUMP_2_AUX_12V_LIMITED; 2 SSR_CH_2_OUT_POS; 3 SSR_RETURN | As J24 | As J24 | PCB (204, 26.5) | Required |
| J26 | Pump 3 SSR command | T3 | **OPEN** | 1 PUMP_3_AUX_12V_LIMITED; 2 SSR_CH_5_OUT_POS; 3 SSR_RETURN | As J24 | As J24 | PCB (225, 26.5) | Required |
| J27 | Isolated RS-485 | T3 | **OPEN** — twisted pair, shield and field-powered probe interface | 1 RS485_A; 2 RS485_B; 3 RS485_ISOGND | ADM2587E bus; **no probe supply** on this connector | `RS485_ISOGND` isolated; no direct tie to logic GND | PCB (72, 159.5), left-bottom (placement inspection) | Optional bus population |
| J28 | RS-485 120 Ω termination link | H2 | Shunt **OPEN** | 1 RS485_A; 2 RS485_TERM_LINK → 120 Ω → B | Passive, isolated domain | Isolated | PCB (234, 140.5) | Optional termination |
| J29 | Fluid RTD, two-wire prototype | T2 | **Prototype candidate only:** Evosensors P2A-NPT4-250-PK-4-PFXX-12-STWL, Class A Pt1000 with 1 ft bare two-wire leads; **10 bar rating and installed harness unverified** | 1 RTD_HI; 2 GND | AD7124-8 readout; installed-lead calibration, wet-probe protection and pressure qualification **OPEN**; see `docs/water-rtd-acquisition.md` | Logic GND | PCB (194, 159.5), verified pads | Required; silkscreen now `RTD TEMP`; do not wet-connect |
| J30 | Optical-trigger positioning servo output (assumed role) | S3 | **OPEN** — actuator and cable not selected | 1 SERVO_PROTECTED_12V; 2 GND; 3 SERVO_PWM_FIELD | Externally selected 4–12 V design range through TPS25947; peak current, PWM compatibility and eFuse coordination **OPEN** | Logic GND | PCB (130, 159.5), verified pads. **Conflicts with top-level J31-output/J32-supply reference; hold wiring.** | Required by user; assume one positioning servo, not a motor/valve power driver; qualify before purchase |
| J31 | Servo supply input | S2 | **OPEN** — keyed adjustable-voltage supply mate | 1 SERVO_INPUT_12V; 2 GND | Independent regulated 4–12 V DC design range | Logic GND | PCB (116, 159.5), verified pads; **conflicts with top-level J31-output/J32-supply reference; hold wiring** | Required; silkscreen `SERVO IN 4-12V` |
| J32 | Spectral interrupt — **present ref, reserved for future servo supply** | T2 | **OPEN** | 1 SPEC_INT_FIELD; 2 GND | 3.3 V logic | Logic GND | PCB (150, 159.5), verified anchor; **do not apply future servo-supply numbering to this pad** | Conditional on selected module |
| J33 | Spectral I²C | JST **BM04B-SRSS-TB(LF)(SN)** | SH04 housing/contacts **OPEN**; **not** a verified Qwiic/STEMMA QT cable | 1 GND; 2 SPEC_V3V3; 3 SPEC_SDA; 4 SPEC_SCL | Protected 3.3 V; 1.0 mm top entry | GND | PCB (203, 40) | Conditional |
| J34 | **STM32 service/programming, not a valve** | JST B6B-PH-K-S(LF)(SN), six-pin PH **2.0 mm through-hole** | PHR-6 housing and SPH-002T-P0.5S contacts; externally powered 3.3 V adapter only | 1 GND; 2 SERVICE_ID (strap to 1 on service adapter); 3 SERVICE_TX; 4 SERVICE_RX; 5 SERVICE_BOOT; 6 SERVICE_RESET_OD | UART/BOOT/NRST via TMUX1574; adapter must not drive unpowered board | Logic GND | PCB candidate pad 1 (59, 26); physically different family from J1–J6 GH6; latch/enclosure fit **OPEN** | User approved incompatible connector; unqualified electrical service path remains INHIBITED |
| J35 | Valve 1 SSR command | T2 | **OPEN** — external SSR input cable | 1 SSR_CH_3_OUT_POS; 2 SSR_RETURN | Isolated 12 V switched through 680 Ω; load supply external | `SSR_RETURN` isolated | PCB (249, 79.5) | Required |
| J36 | Valve 2 SSR command | T2 | **OPEN** | 1 SSR_CH_4_OUT_POS; 2 SSR_RETURN | As J35 | As J35 | PCB (249, 94.5) | Required |
| J37 | **Raw pH combination electrode** | Amphenol RF **031-5431-1010** isolated-shell BNC right-angle PCB jack | BNC plug on the electrode cable; **electrode MPN OPEN** | 1 SIG = PH_GLASS (glass/measuring half-cell); 2 SHIELD = PH_REF (reference half-cell) | LMP91200 AFE at 3.3 V; electrode is a ±415 mV, 10 MΩ–1 GΩ source; bias current ±125 fA max at 25 °C | Shell is the **reference electrode**, driven at VREF/2 = 1.65 V. **NOT** logic GND, **NOT** chassis | PCB anchor **(246, 142.27), −90°**, on right; rendered envelope extends to x = 279.9 mm beyond x = 259 mm board edge; panel/strain fit **NOT qualified** | Required, placed; unrouted; electrode/pressure unqualified |

---

## 2. Historical physical-board appendix — superseded, do not wire

The table below records the PRE-SYNC board only, **not the current PCB**. Its old references must never be used for field wiring. The current board reference/pad-net assignments agree with section 1, but its copper is stale.

| Physical ref | Function | Board MPN | Physical-board pads |
|---|---|---|---|
| J13 / J14 | LED1 / LED2 (two channels only) | T2 each | 1 LED_n_SET; 2 GND |
| J15 | Level contact | T3 | 1 LEVEL_CONTACT_3V3; 2 LEVEL_CONTACT_FIELD; 3 GND |
| J16 | STM32 SWD | H6 | 1 GND; 2 V3V3; 3 SWDIO; 4 SWCLK; 5 NRST; 6 GND |
| J17/J19/J21/J23 | Photodiode 1–4 | T2 each | 1 OPT_PD_n_SUM; 2 GND |
| J18/J20/J22/J24 | Photodiode gain links | H2 each | 1 OUT; 2 GAIN_LINK |
| J25/J26/J27 | Pump 1–3 SSR commands | T3 each | 1 limited aux 12 V; 2 switched command; 3 SSR_RETURN |
| J28 / J29 | RS-485 / termination | T3 / H2 | 1 A; 2 B; 3 ISOGND / 1 A; 2 TERM_LINK |
| J30 | RTD two-wire | T2 | 1 RTD_HI; 2 GND |
| J31 / J32 | Servo output / servo supply input | S3 / S2 | 1 protected 12 V; 2 GND; 3 PWM / 1 servo 12 V in; 2 GND |
| J33 / J34 | Spectral INT / I²C | T2 / JST BM04B | 1 INT; 2 GND / 1 GND; 2 3.3 V; 3 SDA; 4 SCL |
| J35 / J36 | Valve 1 / 2 SSR commands | T2 each | 1 switched command; 2 SSR_RETURN |

**Source-to-physical migration:** emitter J13 (8-way) replaces physical J13/J14; source J14→physical J15; J15→J16; J16/J18/J20/J22→J17/J19/J21/J23; J24/J25/J26→J25/J26/J27; J27→J28; J28→J29; J29→J30; J30/J31→J31/J32; J32/J33→J33/J34; J34/J35→J35/J36. Source **J36 (pH BNC) has no physical counterpart**. `pcb/system-bom.json` uses **source** references only.

---

## 3. Before → after connector accounting

- **Before this request (historical pre-sync physical board):** 36 J references — **25 fixed screw-terminal blocks with 63 wire positions**, 7 internal/service pin-header references (J7, J16, J18, J20, J22, J24, J29), and 4 other references (J9 Ethernet, J10 CM4 composite, J11 camera, J34 spectral). The CM4 composite footprint represents **two** purchased Hirose sockets, not one part.
- **Current electrical source and synchronized PCB:** 36 J references — **23 fixed screw blocks** (12 three-pole, 9 two-pole, 2 servo) with **59 wire positions**, 7 service/header references (6 × H2, 1 × H6), and 6 other references (RJ45 MagJack, CM4 composite, CSI FPC, eight-contact emitter header, spectral JST, pH BNC). Screw-block wire positions fall from 63 to 59. This is **not** the requested connector consolidation end state.
- **Consolidations actually implemented in source and synchronized PCB:** the two independent two-pole LED screw blocks are replaced by one keyed eight-contact Molex 43045-0800 header carrying four independently driven emitters plus four shared-ground contacts, and two TPS92612-Q1/INA180 stages are added to reach four channels. Net effect: −2 screw blocks, −4 wire positions, +1 keyed header, +4 emitter channels. A dedicated isolated-shell BNC (J36) and LMP91200 pH front end are added. These circuits are not routed or qualified.
- **Consolidations NOT implemented:** grouping the four digital AUX channels into a keyed left-edge bank; industrial CAN/RS-485 bus banks with proper returns and shield; a sealed bulkhead assembly for pH/EC/RTD and the four low-leakage detector inputs. These remain candidates only. No cable or purchase MPN is assigned without exact mating proof.
- **Historical claims `34 J / 22 screw / 53 positions` and `220 × 140 mm` are false** for both the current board and the current source. Do not quote an intended lower number as implemented.

---

## 4. Device-selection gates before any mating schedule can be released

- **pH electrode.** The **circuit is implemented in source and placed, but unrouted**: isolated-shell BNC J36 → LMP91200MTX/NOPB unity-gain buffer with driven guard → 1 kΩ/100 nF differential filter → AD7124 AIN6/AIN7, with 10 µF/1 µF/100 nF at VDD. The shell carries the **reference electrode** at VREF/2 and must never be tied to logic GND or a metal panel by analogy with an RF coax connector. Still **OPEN**: no BNC-terminated combination electrode found so far documents the **10 bar gauge** system envelope (the best candidate documents 6 bar); the selected electrode MPN; shell-to-body insulation resistance (neither Amphenol drawing publishes it); cable capacitance; wet-side ESD/overvoltage protection; and driven-guard design across the four-layer stackup. A pressure-reduced sample loop would be a different, unqualified mechanical design.
- **Conductivity cell.** JUMO 202931 (four-electrode, three-wire Pt1000) has a documented 8-pole A-coded M12 mapping — pins 1/2/5 temperature, 3/7 inner electrodes, 4/6 outer electrodes, 8 unused — but publishes only **6 bar at 80 °C**, so it does not demonstrate the 10 bar envelope. JUMO 202930 is a higher-pressure research candidate whose order code, pressure at 40 °C and pinout are unverified. No onboard AC excitation/readout exists; source J29 is a two-wire RTD prototype and cannot accept this cell.
- **Turbidity.** The TriOS TTurb factory cable ends in a **male** eight-pin M12 plug, face-view map: 1 RS-485 A, 2 RS-485 B, 3–6 Ethernet, 7 supply/serial ground, 8 12–24 VDC. The required mate is therefore a **female** eight-pin socket with the same 1–8 numbering. **Coding (A or X) and the exact mating part number are unverified**, and the board provides no protected powered probe connection. No generic eight-pin M12 mate is approved.
- **Pressure / differential pressure.** Digital RS-485 candidates exist (BD\|SENSORS DCT 531 / DPT 100; KELLER 23SX / PD-33X) but no complete order code, mating cable or field supply is selected. The obsolete 4–20 mA receivers were removed and must not be reintroduced without a receiver.
- **Flow, level, leak, servo, spectral module.** No qualified device and mate. Servo is user-required but its mechanism, model, stall current and PWM timing are undefined.

---

## 5. Acceptance and remaining tests

Silkscreen corrections applied on board revision `811203325f6a…c78`: `24V DC IN` → `12V LOGIC IN` at (60, 156.5), `RTD TEMP` → `SERVO 12V IN` at (75, 156.5), `SPEC INT` → `RTD TEMP` at (90.5, 156.5). Follow-up on revision `bd5e1f3c…eab1` (2026-11-06): the label row above the bottom connectors was shifted by one position, so physical J33 (spectral interrupt, x = 105) was marked `PD1`. Fixed: `SPEC INT` at (105, 151.4), `PD3` at (120, 151.4) over physical J21, `PD4` at (144, 151.4) over physical J23; the stray duplicate `PD3` text at (135.5, 156.5) was deleted. Labels now sit above the connector bodies, and KiCad reports no new silkscreen finding on the edited text. PD1/PD2 (physical J17/J19, left edge) still need labels after board sync.

Silkscreen audit on board revision `8bdc7b4a…1ad1a` (2026-11-06, candidate `58f5c027…`; backup `pcb/layout/.embedr-board/backups/58f5c027-269d-4303-911d-2d23a9a753f2`). Labels were checked against the pad nets of the adjacent physical connector:

| Physical ref | Pad nets | Old silkscreen | New silkscreen |
|---|---|---|---|
| J17 (46, 105) | OPT_PD_1_SUM / GND | `AUX D5` | `PD1` (53.5, 103.5) |
| J19 (46, 121) | OPT_PD_2_SUM / GND | `AUX D6` | `PD2` (53.5, 122.5) |
| — (no part at 46, 141.5) | — | `AUX D7` | deleted |
| J4 (249, 45) | AUX_D5_* | none | `AUX D5` (240.7, 40, 90°) |
| J5 (249, 65) | AUX_D6_* | none | `AUX D6` (240.7, 60, 90°) |
| J6 (249, 113.5) | AUX_D7_* | `LED1 100mA` | `AUX D7` (234, 110.6) |
| J31 (249, 135) | SERVO_PROTECTED_12V / SERVO_PWM_FIELD / GND | `LED2 100mA` | `SERVO OUT` (235, 125.6) |

These checks were confirmed correct and left unchanged: `VALVE1 SSR` beside J35 (SSR channel 3) and `VALVE2 SSR` beside J36 (SSR channel 4), per `main.zen` line 464 (channels 3/4 = valves); AUX D2–D4 on J1–J3. KiCad on the edited text: 0 findings. Warnings went from 279 to 274; errors stayed at 640 and unconnected items at 310. Still open: the LED field connectors J13 (249, 151) and J14 (54, 26.5) are deliberately left unlabeled because board sync replaces them with the 8-way Molex 43045-0800 optical-head connector. Label that connector, with pin 1, after sync. Labels show function only. The polarity, pin-1 and voltage markings the connector redesign requires are still to be done, after the post-sync placement reorganisation.


**Board synchronized to source (2026-11-06).** Checkpoint before sync: `pcb/layout/checkpoints/pre-source-sync-2026-11-06/` (board sha256 `91977b50…`). `layoutPcbProject` brought the board to 340 footprints, and the board reference designators now match the **source** references, so the physical-to-source migration table above is historical. For example, J16/J18 are now the PD1/PD2 terminals at (46, 105)/(46, 121); J17/J19 are the gain-link headers. The silkscreen labels are position-bound and still sit beside the correct physical connectors. Thirty-three new or re-created parts were placed by hand (backup `main.kicad_pcb.pre-placement-94a935a3…bak`):
- **pH:** J36 BNC at (47, 141, 90°) on the left edge. Body front face 0.05 mm inside the edge; the barrel intentionally passes through the enclosure wall as a rear-mount bulkhead. U38 LMP91200 at (60, 133); C91/C92/C93 decoupling; R131/R132/C90 filter at x 66 toward the AD7124 at (84, 117.5). It is placed beside the existing analogue cluster to keep the high-impedance electrode path short. This **does not yet follow** the requested "analogue on the right" reorganisation; that reorganisation is pending as a whole.
- **Optical head:** J13 Molex 43045-0800 at (249.5, 143, −90°) on the right edge, mating face 0.08 mm inside the edge. Pins 1–4 = LED_1..4_SET, 5–8 = GND.
- **Illumination stages 3/4:** U17/U18 (+ R49–R53, C44–C48) block at x 196–208, y 83–94; U19/U20 (+ R54–R58, C49–C53) block at x 212–224, y 83–94.

Dry-run courtyard check: 0 overlaps and no pad within 0.4 mm of the edge. The placement tool reported 0 envelope intersections. Old copper (3,791 tracks) is still stale, with 373 airwires; full reroute pending.


**12 V input protection requalified in source (2026-11-06); board synchronized, copper not rerouted.** The legacy SMBJ33A was replaced by a **Littelfuse SMBJ18A** (`pcb/main.zen`, `INPUT_TVS`): V_R 18 V, V_BR 20.0–22.1 V at 1 mA, V_C 29.2 V at I_PP 20.6 A (10/1000 µs), 600 W, DO-214AA. Rationale: the assumed 9–15 V operating window sits below the 18 V standoff so the clamp does not conduct in normal operation, while the 29.2 V worst-case clamp stays under the 36 V input limit of the NCM3S1212MC-R7 isolated SSR supply and well under the LM76005 60 V V_IN. The previous SMBJ33A never conducted on a 12 V rail and its 53.3 V clamp **exceeded the NCM3 36 V input limit**, so it protected nothing. The 3 A `0451003.MRL` fuse is retained: calculated input current is 1.66 A at 12 V nominal and 2.21 A at the assumed 9 V low line, against 2.25 A at 75 % continuous derating. The 9 V case has only ~2 % margin, so **do not raise the fuse to 4 A** until the provisional 6 W local load is measured and the input trace width is set. Input source tolerance, measured inrush/I²t coordination, and B560C-13-F dissipation (~1.0 W worst case) remain **OPEN**; the servo eFuse is still unqualified.

Before any fabrication or wiring: finish exact external-device selection and missing circuits, perform any necessary checkpointed source-to-board synchronization (the present J1–J36 refs/pad nets already match), complete placement and routing, then rerun ERC, DRC and PCBWay DFM with zero errors. Record for every purchased connector its manufacturer drawing, exact board MPN, cable housing/contacts, wire gauge, backshell or bulkhead and the tested numbered **mating-face** orientation. Verify footprint fit, enclosure insertion and cable bend clearance, and perform continuity, mis-mating, insulation-leakage, optical, EMI, CSI/Ethernet signal-integrity, isolated-power, actuator-off, overcurrent and thermal tests.
