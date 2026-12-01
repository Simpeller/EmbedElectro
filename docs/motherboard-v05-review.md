# Motherboard v0.5 review — commissioning inhibited

Audit base `5c65883`; `git fetch origin` showed no newer `main` at audit start. Checked `pcb/main.zen`, the KiCad board pad map, the PCB and system BOMs, the target config, pin definitions and firmware. Requirements and this review describe intended operation, not bench evidence. The supplied v0.5 PDF is not redistributed here.

## Live CAD, I/O and gates

| Requirement | Live path / decision | Remaining hardware work |
|---|---|---|
| ACT-01 / ACT-03 | Five solid-state command chains. Master PA8; pump J24/25/26 = PC6/PC7/PC0, valve J35/36 = PC8/PC9. Exactly two independent valve commands supersede the three specified by ACT-03. Pump pins 2/3 are command/isolated return; pin 1 is separately limited auxiliary power, not motor power. Valve pins 1/2 are command/isolated return. | Exact external SSR/controller control ratings, dummy-load limits, isolation and fail-OFF behavior. No direct coil or pump load on these outputs. |
| SNS-06 | Three independent counters and calibration/stale handling implemented in portable code; no field pins enabled. J1–J6 GH6: 1/3 GND, 2 inactive VSEL, 4 inactive SIG, 5/6 inactive DATA. Candidate receiver inputs **PA4/PA5/PA6** (U36 pads 18/19/20; EXTI4/5/6 distinct), not assignments or active connectors. | Exact sensor MPNs, power/inrush, output topology/levels, edge polarity, minimum high/low widths, maximum pulse rate and cable/fault behavior. Confirm EXTI service latency at three-channel peak. If EXTI4 is used, PB4 ADC DOUT/RDY cannot own EXTI4 concurrently; use bounded SPI polling or reallocate. If edge-rate budget fails, select suitable timer capture pins after interface choice. |
| SNS-07 | J14 pads 1 limited 3.3 V (R43 33 Ω), 2 contact return (D5 TVS and R42 1 kΩ series), 3 GND; R41 10 kΩ pulldown to default LOW; U36.9 PC1. Board reports no open on the level signal chain. Intended NC dry contact between 1 and 2; opening reads LOW, and a short across the contact can mask a fault. Independent leak receiver is absent; firmware supplies leak unsafe. Candidate PC2/EXTI2 (U36.10) only. | Confirm contact specs, required cable short/open diagnostics, independent leak sensor topology and fault-state policy before selecting a receiver or removing the inhibit. No voltage injection into J14. |
| ACT-06 / ACT-07 | J30: 1 protected 12 V, 2 GND, 3 buffered PWM. J31: 1 separate servo supply, 2 GND. J32 is spectral INT, not servo. PA15 (U36.51) reserves TIM2 CH1 AF1 through U28; PB12 (U36.34) drives U27 EN, passive pull-down; PF0 (U36.5) reads pulled-up active-low FLT. TIM5 is already used for software I²C timing, not PWM. PA15/PB12 remain GPIO LOW. PF0 HIGH does not establish motion or safe power. | No approved servo model or pulse limits found. Approve frame period, min/neutral/max pulse, logic thresholds, idle/power sequencing, inrush/stall current, and acceptable fault reaction before enabling TIM2 output or eFuse. Measure actual shutoff, including timeout/reset, using a dummy load. |
| CTL-03 / DAT | USART1 PA9/PA10, service mux U39/J34 and CM4 RUN_PG PC5. CRC/sequence acquisition frame encoder implemented and host-tested; preserves raw, flags, calibration ID, STM32 monotonic timestamp and acquisition ID. No UART TX enabled or new authority granted. `MCU_TX` is open at U36.43 in native DRC. | Close TX route, verify CM4 vs service mux ownership and partial power, define sensor flags/units and receiver schema, session identity and CM4 time correlation; demonstrate on wire. RUN_PG does not prove a live link. |
| OPT-01–07 | Four TPS92612 drivers with INA180 monitors, four OPA320 TIAs retained. PA7/PB9/PB13/PB14 remain LOW. Shared U40 AD7124-8 routes four detector signals to AIN2–5; it is a multiplexed ADC, not four simultaneous converter cores. SPI1 PB3/4/5 and PB6 CS shared bus with AD5941 via a distinct CS PB15; RTD runtime is the existing user of U40. Existing optical math validates captured dark/reference/sample, not capture itself. | Close ADC SPI/reference opens, measure ADC/TIA settling/interchannel skew, arbitrate RTD/optical/EC, and prove interference handling. Approve optical-head/camera/spectrometer identities, gain, illumination current/duty, exposure/integration, trigger skew, wavelength and 550 nm calibration/path length. Define reference condition and measure dark/reference repeatability. No synchronized hardware capture demonstrated. |

Keep SWD PA13/PA14 and J34 service/recovery, CAN PA11/PA12, USART3 PC10/PC11/PD2 (isolated RS-485), and GPIO I²C PB10/PB11 reserved. AUX resource allocation above is provisional; **zero active AUX ports**. No new DMA allocation. Original local STM32 control, provisioning and commissioning inhibits remain unchanged. Neither portable module is wired into production acquisition or scheduling.

## Verification evidence

```sh
pio run -e sweac_g474
"$HOME/.platformio/packages/toolchain-gccarmnoneeabi/bin/arm-none-eabi-readelf" -A .pio/build/sweac_g474/firmware.elf
set -eu
 d=$(mktemp -d); trap 'rm -rf "$d"' EXIT
 for t in firmware/tests/test_*.c; do
   n=${t##*/}
   cc -std=c11 -Wall -Wextra -Werror -Ifirmware/include "$t" firmware/src/sweac_*.c -lm -o "$d/${n%.c}"
   "$d/${n%.c}"
 done
```

PlatformIO exit 0; STM32Cube/G474 startup; ELF reports v7E-M/Thumb-2; `.bin` produced. All **16** host tests exited 0, including independent flow, timer wrap, bounce rejection, missing calibration, faults and stale recovery, and frame round trip/invalid encoding. The Embedr catalog build could not resolve the custom board ID; normal PlatformIO project build is verified. No flash or physical test performed.

Fresh `runPcbChecks` (2026-12-01) on the unchanged six-layer PCB: stackup parity passes; Zen ERC **0 errors, 0 warnings, 82 advice**; native KiCad 10.0.3 DRC **29 opens / 29 errors**, **137 warnings** (46 dangling tracks, 5 dangling vias, 41 silk overlaps, 39 silk over copper, 6 hole-spacing); no other reported DRC errors. Existing power, camera/Ethernet, ADC, analogue, MCU TX and legacy AUX opens remain. No schematic/copper regeneration or rerouting was applied for unapproved circuits; no Freerouting used. DFM **blocked**, not failed on feature sizes: checker offers no compatible six-layer process. Do not fabricate or energize this incomplete layout.

## Dummy-load bench procedure — ALL PENDING

After safety/ERC/DRC review and authorization on a qualified prototype, isolate external motor/coil/servo supplies and use only current-limited bench sources, documented logic simulators and correctly rated dummy loads. Never bridge the isolated command return to logic ground with test instruments. Record PCB/firmware hashes, instrument settings and waveforms against approved limits.

1. **Three flows:** inject isolated, receiver-compatible pulse streams at independently varied rates on approved receiver inputs. Verify per-channel totals, calibration and rate against the generator with all three running; sweep minimum pulse width and maximum frequency. Stop and disconnect each independently, simulate bounce and faults, check invalid/stale status and inhibition without cross-counting. Do not inject pulses into the inactive AUX connectors on the current board.
2. **Level/leak:** simulate J14 NC contact only; verify closed/open/reset and unplug behavior, record that a contact short is undetected. On the approved leak receiver test dry/wet, disconnect, short and out-of-range states, confirm safe inhibition and no unintended rearm.
3. **Servo:** use a scope and approved dummy load, no motor. Observe J30 PWM and PB12/J30 power on reset, startup, valid minimum/neutral/maximum commands and invalid commands. Assert FLT and interrupt link/interlock freshness; measure time to PWM LOW and power OFF and confirm no automatic restart. Do not bypass commissioning in the normal build.
4. **Three pumps and two valves:** start with all outputs OFF; attach command-input-equivalent dummy loads only after rating/polarity review. Exercise each channel alone and approved combinations, confirm isolation and no cross-channel switching. Repeat with startup, reset, watchdog, link loss, stale/invalid inputs and power disturbances; capture deassertion and verify deliberate re-arm. Monitor command, electrical response and actual process feedback separately.
5. **Acquisition:** verify all four detector channels with safe electrical equivalents and controlled optical-dark/reference conditions, compare sequence IDs/timestamps to the CM4 record, and inject saturation, missing readings, clock and communication loss. Qualify optics, CSI/spectrometer and 550 nm independently before claiming system performance.

## Follow-up from `28d4a73` — routed core connections and bench preparation

Manually routed **MCU_TX** (U36.43 to existing U39.7/R47.2 island, on In3.Cu with one new through via and a local MCU_RX jog) and **ADC_REF2V5** (local U40 reference/decoupling). Connectivity walk confirms the three MCU_TX pads; the downstream CM4 translator, connector, mux selection and partial-power behavior still require electrical testing. Neither valve/pump topology nor the inactive AUX wiring changed. No Freerouting or paid job. [The routing ledger](motherboard-v05-routing.md) classifies all 29 baseline opens and records why each remaining open was not committed.

### Hydraulic schematic preparation (functional drawing, not fitted)

```text
Field supply (approval pending) -> per-port current limit / reverse blocking -> sensor supply
Flow 1 SIG -> TVS / series impedance -> bias / level shift / Schmitt filter -> PA4 (U36.18, EXTI4)
Flow 2 SIG -> same independent receiver                         -> PA5 (U36.19, EXTI5)
Flow 3 SIG -> same independent receiver                         -> PA6 (U36.20, EXTI6)
Leak SIG   -> protected independent fail-unsafe receiver       -> PC2 (U36.10, EXTI2)
Existing J14.1 limited 3.3 V -> NC contact -> J14.2 -> D5 + R42 -> PC1; R41 pulls LOW
```

All four candidates remain Hi-Z with IRQs disabled. Do not connect the existing GH6 signal or VSEL pins to these candidates yet. Approve each sensor MPN/pinout, allowable supply and peak current, common-ground or isolated return, wet output type/polarity, VOH/VOL or maximum off leakage and sink current, rated faults/transients, cable and capacitance, max Hz/shortest high and low pulses, and pulses per litre. For leak specify wet/dry/disconnect/short states and whether end-of-line supervision is required. Those decisions set clamping, bias, RC and Schmitt thresholds; no part values are provisionally fitted. Then verify worst-case threshold noise margin, filter delay versus minimum pulse width and shared EXTI ISR latency. PB4 DOUT/RDY remains polled if PA4 owns EXTI4. J14's pad walk confirms J14.2 to D5.1 and R42.1; the schematic uses PC1 beyond the resistor. A short across the NC contact looks healthy, so this revision has no short supervision. Correct the historical J14 NO wording where encountered.

### Servo and CM4

- TIM2/CH1 plan: edge-aligned PWM1, 1 MHz timer tick from actual timer clock, `PSC = Ftimer/1 MHz - 1`, `ARR = frame_us - 1`, `CCR1 = pulse_us`. At HSI16/APB1 DIV1, PSC=15. Frame and pulse limits have no production default. Future hardware integration must keep CC1E and eFuse enable low until policy allows; preload ARR/CCR1, transfer while output disabled, start from known phase, and on fault remove PWM and power without automatic rearm. Portable tests exhaust all 32 combinations of qualification, arm, fresh interlock, fresh link and active-low fault; out-of-bounds pulse, missing policy and wrong clock also fail off. On this branch PA15/PB12 still stay LOW; no hardware pulse generated.
- `sweac_g474_cm4_bench` opts into the acquisition encoder on USART1. **J34 must be physically disconnected** for the bench image (RUN_PG is not mux ownership feedback). Polling is nonblocking and sends at most one byte per call; power-good loss disables TX and discards the partial frame. Partials can time out on the receiver. Frames are deliberately invalid/raw-only with no calibration ID. Normal firmware remains RX-only; neither configuration grants actuator permission. On qualified hardware, scope PA9, U39 and CM4 RX; verify invalid records and CRC, then exercise RUN_PG loss and independently verify service operation with the normal build. Do not flash or power this incomplete board.

### Synchronized acquisition plan (not implemented on hardware)

1. Repair U40 CS and shared MOSI, then read ID/status and explicitly verify AIN2–AIN5 and LED-current monitor mapping. Keep the ADC and conductivity CS deasserted except during device-specific transfers and arbitrate the shared bus with RTD. Verify reference amplitude and noise despite its now-closed net.
2. Start an acquisition ID and monotonic timestamp; dark sample all detectors with all four emitter enables LOW. Enable one qualified emitter at a time; wait for measured LED/TIA and ADC filter settling, then timestamp each conversion and current monitor. AD7124 multiplexes detectors; record per-channel skew. For the 1 kΩ/470 nF nominal external filter, τ=0.47 ms and 5τ≈2.35 ms, not a guarantee of ADC settling. Repeat the timed sequence for a traceable reference and sample; invalidate unsettled, missing, clipped or stale channels. Leave emitters off until approved.
3. CM4 owns CSI and the existing GPIO4 / camera-FPC IO1 path. If the selected camera supports trigger, measure trigger-to-exposure and align it with the acquisition interval by a measured clock mapping; otherwise timestamp exposure and flag skew/association uncertainty rather than calling it synchronized. Qualify spectral integration similarly. Camera pin role, optical head, detector gain, wavelength selection (including 550 nm), exposure, settling and allowable skew remain bench gates.

### Follow-up verification and fabrication

`pio run -e sweac_g474 -e sweac_g474_cm4_bench`: both succeeded; ARM attributes v7E-M/Thumb-2. The host loop above passed **17** tests including the new servo-plan tests. Native KiCad 10.0.3 `pcb drc --format json --severity-error --severity-warning --exit-code-violations -o .embedr/agent-artifacts/v05-core-native-drc.json pcb/layout/main.kicad_pcb`: **29 → 27 opens**, warnings **137 → 137**; all remaining errors are opens. Final `runPcbChecks`: six-layer parity and ERC pass (0 errors/warnings, 82 advice); DFM remains blocked. Physical tests are **all pending**.

Retain 225 × 150 mm and the existing six-layer build (nominal 1.6 mm, calculated 1.566 mm; nominal outer 35 µm and inner 15.2 µm copper). Select a compatible process and confirm finished thickness tolerance including JST PH's 1.6 mm limit, dielectric materials/thickness/Dk, finished copper/plating and impedance for Ethernet and CSI; verify 0.127 mm design minima, 0.30 mm drill, 0.15 mm annulus, 0.50 mm hole-to-hole, 0.40 mm effective copper-to-edge and 0.80 mm minimum slots with that process. Resolve existing warnings and perform actual vendor DFM. This audit does not clear fabrication.

### ADC chip-select follow-up from `2abd0dd`

Closed `ADC_CS` using 0.16 mm copper on In3.Cu and two 0.60/0.30 mm through vias. A short B.Cu `RTD_SENSE_HI` detour clears the U40 escape; no component or other net changed. The continuity walk from U36.59 reaches U40.32 and the existing R4.2 pull-up. Local KiCad 10.0.3 DRC reports **27 → 26 opens**, **137 → 137 warnings**, and no new rule violations; source ERC passed. Both `ADC_MOSI` opens remain. The U40 SPI interface and RTD/optical noise performance are not demonstrated; review SPI edges and RTD pickup on qualified hardware. No power or firmware changes. DFM remains blocked without a matching six-layer process.
