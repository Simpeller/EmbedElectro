# v0.5 routing disposition

Baseline: 29 native KiCad opens. Index below uses baseline order; KiCad may display a different item on the same island after a rerun. Net counts reconcile exactly to the final native report: 26 opens, 137 warnings, no new rule violations.

| # | Net | Baseline endpoints | Class | Disposition |
|---|---|---|---|---|
| 1 | `V5` | Pad 9  of U2 on F.Cu (105.138, 104.500) ↔ Track  on F.Cu, length 3.3560 mm (101.587, 108.080) | Power | Restore local V5 sense/bias connection while maintaining buck return and clearance; do not assume the distant V5 stub is the correct pickup. |
| 2 | `VIN_PROTECTED` | Pad 20  of U2 on F.Cu (108.862, 103.500) ↔ Pad 18  of U2 on F.Cu (108.862, 104.500) | Power | U2 VIN fanout crosses GND and PGOOD in local previews; rework input hot-loop copper and check current/thermal margin. |
| 3 | `ETH_TRD3_N` | Pad 2  of U12 on F.Cu (218.583, 139.500) ↔ Pad 5  of J10 on F.Cu (117.000, 66.000) | Ethernet | Rebuild coupled pair from PHY connector to ESD; verify impedance, skew and discontinuities. |
| 4 | `ETH_TRD3_N` | PTH pad 10  of J9 (229.715, 151.650) ↔ Pad 2  of U12 on F.Cu (218.583, 139.500) | Ethernet | Rebuild ESD-to-magnetics escape together with P companion, retaining pair symmetry. |
| 5 | `CAM_D0_N` | Pad 1  of U6 on F.Cu (103.582, 45.500) ↔ Pad 128  of J10 on F.Cu (154.000, 70.400) | CSI | Route D0 N/P together through the CM4 escape with verified impedance and skew. |
| 6 | `CAM_D0_P` | Pad 130  of J10 on F.Cu (154.000, 70.800) ↔ Pad 2  of U6 on F.Cu (103.582, 46.000) | CSI | D0 P companion to #5; do not close independently. |
| 7 | `CAM_D1_N` | Pad 5  of J11 on F.Cu (80.750, 30.350) ↔ Pad 4  of U6 on F.Cu (103.582, 47.000) | CSI | Camera-FPC D1 segment must preserve both legs and return path; check ESD placement. |
| 8 | `CAM_D1_N` | Pad 4  of U6 on F.Cu (103.582, 47.000) ↔ Pad 134  of J10 on F.Cu (154.000, 71.600) | CSI | D1 U6-to-CM4 matched breakout is not yet complete. |
| 9 | `CAM_D1_P` | Pad 136  of J10 on F.Cu (154.000, 72.000) ↔ Pad 5  of U6 on F.Cu (103.582, 47.500) | CSI | D1 P companion to #8; do not close independently. |
| 10 | `CAM_CLK_N` | Pad 140  of J10 on F.Cu (154.000, 72.800) ↔ Track  on B.Cu, length 0.3320 mm (106.406, 46.235) | CSI clock | Clock escape needs coupled return/skew verification against its existing P leg. |
| 11 | `FB_5V` | Track  on F.Cu, length 1.4120 mm (106.081, 107.568) ↔ Pad 1  of R7 on F.Cu (103.250, 103.238) | Power / feedback | Route quiet Kelvin feedback to R7, away from buck switch node; regulator area requires coordinated layout. |
| 12 | `RTD_HI` | Pad 13  of U40 on F.Cu (209.250, 119.850) ↔ Track  on F.Cu, length 0.5950 mm (202.175, 129.095) | RTD | Resolve protected excitation/sense escape with guarded low-noise geometry; no arbitrary jumper. |
| 13 | `COND_RCAL0` | Pad 32  of U42 on F.Cu (187.380, 104.250) ↔ Pad 1  of R127 on F.Cu (197.175, 108.500) | EC calibration | U42 fine-pitch escape to calibration resistor; keep calibration return and pickup quiet. |
| 14 | `COND_VSENSE_P` | Pad 39  of U42 on F.Cu (185.750, 101.620) ↔ Pad 2  of R131 on F.Cu (198.825, 113.500) | EC analogue | Positive sense escape must be reviewed with negative leg and excitation coupling. |
| 15 | `COND_VSENSE_M` | Pad 38  of U42 on F.Cu (186.250, 101.620) ↔ Track  on F.Cu, length 0.5200 mm (198.825, 111.000) | EC analogue | Negative sense companion to #14; preserve matched pickup. |
| 16 | `COND_IRQ` | Track  on B.Cu, length 0.9207 mm (179.686, 104.150) ↔ Pad 19  of U42 on F.Cu (184.250, 108.380) | EC control | Via previews collide with Ethernet/temp-alert or V3V3/excitation copper; needs revised U42 fanout. |
| 17 | `ADC_REF2V5` | Pad 22  of U40 on F.Cu (211.350, 116.750) ↔ Track  on F.Cu, length 1.7500 mm (211.350, 117.750) | ADC reference | Closed: local F.Cu route to U40.20/reference bypass, with REGCAPA jog and ground via moved 0.123 mm. |
| 18 | `AUX_D4_MCU` | Pad 20  of U36 on F.Cu (116.750, 116.175) ↔ Track  on F.Cu, length 3.3500 mm (66.175, 80.500) | Inactive legacy AUX | Intentional hold; old MCU copper is not an approved field receiver. Do not bridge to J1–J6. |
| 19 | `LED_1_PWM` | Pad 21  of U36 on F.Cu (117.250, 116.175) ↔ Pad 1  of R24 on F.Cu (200.175, 51.500) | Optical emitter control | PA7 escape and route to R24 not completed; hold driver LOW, keep route clear of ADC/high-impedance inputs. |
| 20 | `COND_CS` | Pad 37  of U36 on F.Cu (124.675, 112.250) ↔ Pad 15  of U42 on F.Cu (182.250, 108.380) | EC SPI | U36-to-U42 independent CS fanout pending; verify deselected reset bias before SPI sharing. |
| 21 | `COND_CS` | Pad 15  of U42 on F.Cu (182.250, 108.380) ↔ Pad 2  of R121 on F.Cu (198.825, 101.000) | EC SPI | U42-to-R121 CS bias branch pending; same chip select as #20, distinct open. |
| 22 | `MCU_TX` | Track  on B.Cu, length 2.2440 mm (101.101, 85.843) ↔ Pad 43  of U36 on F.Cu (124.675, 109.250) | USART1 TX | Closed: U36.43 reaches U39.7 and R47.2; no new clearance or net errors. |
| 23 | `RS485_RX` | Pad 4  of U26 on F.Cu (92.650, 128.905) ↔ Pad 53  of U36 on F.Cu (120.750, 104.825) | RS-485 | Logic-side RX escape pending; preserve isolation boundary and do not cross field return split. |
| 24 | `ADC_MOSI` | Pad 17  of U42 on F.Cu (183.250, 108.380) ↔ Pad 58  of U36 on F.Cu (118.250, 104.825) | Shared SPI | STM32-to-U42 MOSI trunk and pad escape pending; review alongside SCK and CS. |
| 25 | `ADC_MOSI` | Pad 29  of U40 on F.Cu (208.750, 115.150) ↔ Pad 17  of U42 on F.Cu (183.250, 108.380) | Shared SPI | MOSI branch to U40 pending; control stub and return before clock qualification. |
| 26 | `ADC_CS` | Pad 59  of U36 on F.Cu (117.750, 104.825) ↔ Pad 32  of U40 on F.Cu (207.250, 115.150) | ADC SPI | Closed: U36.59 and R4.2 reach U40.32 on In3.Cu with two through vias. Both MOSI opens still block ADC bring-up. |
| 27 | `PH_GLASS` | Pad 5  of U41 on F.Cu (235.863, 132.675) ↔ PTH pad 1  of J37 (246.000, 142.270) | High-impedance pH | Needs driven guard/leakage review and clean routing to J37; ordinary signal path not acceptable. |
| 28 | `COND_VREF_1V82` | Pad 1  of C111 on F.Cu (173.050, 108.500) ↔ Pad 43  of U42 on F.Cu (183.750, 101.620) | EC reference | Complete local decoupling/reference route without excitation or digital pickup; U42 escape pending. |
| 29 | `COND_FORCE_M_RETURN` | Pad 45  of U42 on F.Cu (182.750, 101.620) ↔ Pad 1  of R122 on F.Cu (200.675, 101.000) | EC excitation | Force-return escape to R122 pending; review against AC coupling, sense pairs and return geometry. |
