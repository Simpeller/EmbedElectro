# EmbedElectro — Smart Water Edge AI Controller

This repository contains the Smart Water Edge AI Controller (SW-EAC), an STM32G474 controller with a Raspberry Pi Compute Module 4 interface, dedicated water-quality sensor front ends, and solid-state actuator command outputs.

**Status: engineering prototype.** The six-layer PCB is not fabrication-ready. Do not fabricate, energize, or commission this revision. The AUX connectors are present, but their sensor-power and signal interfaces are intentionally inactive.

## System specifications

- [System specification](specs/smart-water-edge-ai-controller.md) — overall requirements and interface history. Follow the dated decisions where they supersede older entries.
- [Six-port AUX and six-layer PCB specification](specs/aux-interface-bank.md) — governs the configurable AUX bank and service/update-path revision where it conflicts with older requirements.
- [Connector schedule](docs/connector-schedule.md), [AUX implementation audit](docs/aux-six-port-implementation-audit.md), and [AUX qualification matrix](docs/aux-qualification-test-matrix.md) — current implementation notes and outstanding verification.

## Project files

| Path | Contents |
| --- | --- |
| [`pcb/main.zen`](pcb/main.zen) | Zener electrical source |
| [`pcb/layout/`](pcb/layout/) | KiCad layout and board rules |
| [`pcb/vendor/`](pcb/vendor/) | Local component assets; see the [asset README](pcb/vendor/README.md) and [vendor notes](pcb/vendor/README.TXT) |
| [`firmware/`](firmware/) and [`platformio.ini`](platformio.ini) | STM32 firmware and the `sweac_g474` build environment |
| [`software/`](software/) | Edge-side software and tests |
| [`mechanical/`](mechanical/) | Mechanical models and fit-review files |
