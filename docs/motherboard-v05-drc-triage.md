# v0.5 native DRC warning triage

KiCad 10.0.3, `9473a18` baseline → current board. Coordinates in mm in the KiCad board frame; objects are named as reported by DRC. No rule exceptions were adopted or requested.

## `hole_to_hole` — 6 → 3 → 1

Coordinate local fanout, paired transitions and drill tolerance; no waiver.

| Objects and locations | Disposition |
|---|---|
| Via [COND_IRQ] on F.Cu - B.Cu (199.848, 104.182); Via [GND] on F.Cu - B.Cu (199.288, 104.734) | Fixed in CAD |
| Via [GND] on F.Cu - B.Cu (116.153, 73.674); Via [CM4_RESET_GPIO] on F.Cu - B.Cu (115.928, 74.400) | Fixed in CAD |
| Via [V3V3] on F.Cu - B.Cu (91.575, 70.282); Via [GND] on F.Cu - B.Cu (91.092, 70.886) | Fixed in CAD |
| Via [PI_TX] on F.Cu - B.Cu (104.618, 87.916); Via [PI_TX] on F.Cu - B.Cu (104.360, 87.173) | Fixed: moved second via to (104.400, 87.133) |
| Via [CAM_CLK_P] on F.Cu - B.Cu (102.169, 39.186); Via [CAM_CLK_N] on F.Cu - B.Cu (102.687, 38.668) | Open |
| Via [COND_VREF_2V5] on F.Cu - B.Cu (179.797, 103.495); Via [COND_IRQ] on F.Cu - B.Cu (179.035, 103.499) | Fixed: moved IRQ via to (178.975, 103.499) |

## `silk_over_copper` — 39 → 28

Clear exposed pads; preserve polarity/pin-one and connector markings.

| Objects and locations | Disposition |
|---|---|
| Reference field of R127 (198.000, 107.070); Pad 2 [GND] of R125 on F.Cu (198.825, 106.000) | Open |
| Reference field of R129 (198.000, 109.570); Pad 2 [COND_RCAL1] of R127 on F.Cu (198.825, 108.500) | Open |
| Reference field of R131 (198.000, 112.070); Pad 2 [COND_VSENSE_M] of R129 on F.Cu (198.825, 111.000) | Open |
| Reference field of R43 (160.170, 39.963); Pad 2 [SSR_CH_1_GPIO] of R87 on F.Cu (159.850, 38.385) | Open |
| Segment of U35 on F.Silkscreen (116.250, 25.700); Pad 3 [SSR_V12] of U35 on F.Cu (117.000, 36.200) | Open |
| Segment of U35 on F.Silkscreen (116.250, 25.700); Pad 4 [SSR_RETURN] of U35 on F.Cu (117.000, 29.450) | Open |
| Segment of U35 on F.Silkscreen (139.750, 41.300); Pad 1 [GND] of U35 on F.Cu (139.000, 29.450) | Open |
| Segment of U35 on F.Silkscreen (139.750, 41.300); Pad 2 [VIN_PROTECTED] of U35 on F.Cu (139.000, 36.200) | Open |
| Reference field of C100 (174.000, 99.570); Pad 1 [AVDD] of C99 on F.Cu (173.225, 98.500) | Open |
| Reference field of C100 (174.000, 99.570); Pad 2 [GND] of C99 on F.Cu (174.775, 98.500) | Open |
| Reference field of C101 (174.000, 102.070); Pad 1 [COND_AVDD_REG] of C100 on F.Cu (173.225, 101.000) | Open |
| Reference field of C101 (174.000, 102.070); Pad 2 [GND] of C100 on F.Cu (174.775, 101.000) | Open |
| Reference field of C102 (174.000, 104.570); Pad 1 [V3V3] of C101 on F.Cu (173.225, 103.500) | Open |
| Reference field of C102 (174.000, 104.570); Pad 2 [GND] of C101 on F.Cu (174.775, 103.500) | Open |
| Reference field of C111 (174.000, 106.820); Pad 1 [COND_DVDD_REG] of C102 on F.Cu (173.225, 106.000) | Open |
| Reference field of C111 (174.000, 106.820); Pad 2 [GND] of C102 on F.Cu (174.775, 106.000) | Open |
| Reference field of C113 (193.000, 103.070); Pad 1 [COND_VREF_2V5] of C112 on F.Cu (192.225, 102.000) | Open |
| Reference field of C113 (193.000, 103.070); Pad 2 [GND] of C112 on F.Cu (193.775, 102.000) | Open |
| Reference field of R125 (198.000, 104.570); Pad 2 [COND_FORCE_P_AC] of R123 on F.Cu (198.825, 103.500) | Open |
| Reference field of R121 (198.000, 99.570); Pad 2 [GND] of C110 on F.Cu (196.275, 98.500) | Open |
| Reference field of R123 (198.000, 102.070); Pad 2 [COND_CS] of R121 on F.Cu (198.825, 101.000) | Open |
| Reference field of D22 (187.500, 139.150); Pad 2 [OPT_PD_3_SUM] of R58 on F.Cu (189.175, 139.500) | Open |
| PCB text 'INCOMPLETE DRAFT - DO NOT BUILD OR POWER' on F.Silkscreen (83.000, 72.000); Pad 3 [CM4_BOOT_BUF] of U37 on F.Cu (95.862, 70.950) | Fixed in CAD |
| PCB text 'INCOMPLETE DRAFT - DO NOT BUILD OR POWER' on F.Silkscreen (83.000, 72.000); Pad 3 [CM4_RESET_BUF] of U38 on F.Cu (101.862, 70.950) | Fixed in CAD |
| PCB text 'INCOMPLETE DRAFT - DO NOT BUILD OR POWER' on F.Silkscreen (83.000, 72.000); Pad 4 [CM4_RESET_GPIO] of U38 on F.Cu (104.138, 70.950) | Fixed in CAD |
| PCB text 'INCOMPLETE DRAFT - DO NOT BUILD OR POWER' on F.Silkscreen (83.000, 72.000); Pad 1 [CM4_VREF] of C90 on F.Cu (107.725, 72.500) | Fixed in CAD |
| PCB text 'INCOMPLETE DRAFT - DO NOT BUILD OR POWER' on F.Silkscreen (83.000, 72.000); Pad 2 [GND] of C90 on F.Cu (109.275, 72.500) | Fixed in CAD |
| Circle of U27 on F.Silkscreen (132.180, 130.720); Pad 1 [SERVO_POWER_EN] of U27 on F.Cu (131.750, 130.400) | Open |
| PCB text 'INCOMPLETE DRAFT - DO NOT BUILD OR POWER' on F.Silkscreen (83.000, 72.000); Pad 1 [CM4_VREF] of C87 on F.Cu (91.225, 72.500) | Fixed in CAD |
| PCB text 'INCOMPLETE DRAFT - DO NOT BUILD OR POWER' on F.Silkscreen (83.000, 72.000); Pad 2 [GND] of C87 on F.Cu (92.775, 72.500) | Fixed in CAD |
| Reference field of R126 (201.500, 104.570); Pad 2 [COND_IRQ] of R124 on F.Cu (202.325, 103.500) | Open |
| Reference field of R128 (201.500, 107.070); Pad 2 [COND_VMID] of R126 on F.Cu (202.325, 106.000) | Open |
| Reference field of R132 (201.500, 112.070); Pad 2 [COND_VMID] of R130 on F.Cu (202.325, 111.000) | Open |
| Reference field of R130 (201.500, 109.570); Pad 2 [COND_RESET_N] of R128 on F.Cu (202.325, 108.500) | Open |
| Reference field of R124 (201.500, 102.070); Pad 2 [COND_FORCE_M_AC] of R122 on F.Cu (202.325, 101.000) | Open |
| Segment on F.Silkscreen (196.800, 148.600); PTH pad 3 [COND_FIELD_SENSE_M] of J38 (196.840, 148.000) | Fixed in CAD |
| Segment on F.Silkscreen (198.200, 150.300); PTH pad 3 [COND_FIELD_SENSE_M] of J38 (196.840, 148.000) | Fixed in CAD |
| Segment on F.Silkscreen (200.000, 150.000); PTH pad 2 [COND_FIELD_SENSE_P] of J38 (201.920, 148.000) | Fixed in CAD |
| PCB text 'SW-EAC  /  ENGINEERING SAMPLE' on F.Silkscreen (175.000, 147.670); PTH pad 1 [OPT_PD_1_OUT] of J17 (180.000, 146.500) | Fixed in CAD |

## `silk_overlap` — 41 → 29

Reposition references or move nonessential outline to assembly artwork while preserving field pin identification.

| Objects and locations | Disposition |
|---|---|
| Segment of J29 on F.Silkscreen (191.340, 154.180); Reference field of J38 (199.380, 154.300) | Open |
| Reference field of D20 (181.500, 139.150); Reference field of C70 (181.860, 138.180) | Open |
| Segment of R125 on F.Silkscreen (197.763, 106.522); Reference field of R127 (198.000, 107.070) | Open |
| Reference field of R128 (201.500, 107.070); Reference field of R127 (198.000, 107.070) | Open |
| Reference field of R123 (198.000, 102.070); Reference field of R124 (201.500, 102.070) | Open |
| Segment of R122 on F.Silkscreen (201.263, 101.522); Reference field of R124 (201.500, 102.070) | Open |
| Reference field of R126 (201.500, 104.570); Segment of R124 on F.Silkscreen (201.263, 104.022) | Open |
| Segment of R127 on F.Silkscreen (197.763, 109.022); Reference field of R129 (198.000, 109.570) | Open |
| Reference field of R129 (198.000, 109.570); Reference field of R130 (201.500, 109.570) | Open |
| Reference field of R131 (198.000, 112.070); Segment of R129 on F.Silkscreen (197.763, 111.522) | Open |
| Reference field of R131 (198.000, 112.070); Reference field of R132 (201.500, 112.070) | Open |
| Segment of R130 on F.Silkscreen (201.263, 111.522); Reference field of R132 (201.500, 112.070) | Open |
| Segment of R128 on F.Silkscreen (201.263, 109.022); Reference field of R130 (201.500, 109.570) | Open |
| Segment of C99 on F.Silkscreen (173.859, 99.010); Reference field of C100 (174.000, 99.570) | Open |
| Reference field of C101 (174.000, 102.070); Segment of C100 on F.Silkscreen (173.859, 101.510) | Open |
| Reference field of C106 (181.500, 97.070); Reference field of C107 (185.000, 97.070) | Open |
| Reference field of C107 (185.000, 97.070); Reference field of C108 (188.500, 97.070) | Open |
| Reference field of C109 (192.000, 97.070); Reference field of C108 (188.500, 97.070) | Open |
| Reference field of C102 (174.000, 104.570); Segment of C101 on F.Silkscreen (173.859, 104.010) | Open |
| Segment of C102 on F.Silkscreen (173.859, 106.510); Reference field of C111 (174.000, 106.820) | Open |
| Reference field of R128 (201.500, 107.070); Segment of R126 on F.Silkscreen (201.263, 106.522) | Open |
| Reference field of R125 (198.000, 104.570); Segment of R123 on F.Silkscreen (197.763, 104.022) | Open |
| Reference field of R126 (201.500, 104.570); Reference field of R125 (198.000, 104.570) | Open |
| Reference field of C106 (181.500, 97.070); Reference field of C105 (178.000, 97.070) | Open |
| Reference field of R123 (198.000, 102.070); Segment of R121 on F.Silkscreen (197.763, 101.522) | Open |
| Reference field of R121 (198.000, 99.570); Reference field of R122 (201.500, 99.570) | Open |
| Reference field of C109 (192.000, 97.070); Reference field of C110 (195.500, 97.070) | Open |
| PCB text 'INCOMPLETE DRAFT - DO NOT BUILD OR POWER' on F.Silkscreen (83.000, 72.000); Reference field of C90 (108.500, 71.070) | Fixed in CAD |
| PCB text 'INCOMPLETE DRAFT - DO NOT BUILD OR POWER' on F.Silkscreen (83.000, 72.000); Segment of C90 on F.Silkscreen (108.359, 71.990) | Fixed in CAD |
| Polygon of Q10 on F.Silkscreen (74.838, 44.490); Reference field of Q10 (76.000, 43.600) | Open |
| Reference field of R116 (103.000, 72.570); PCB text 'INCOMPLETE DRAFT - DO NOT BUILD OR POWER' on F.Silkscreen (83.000, 72.000) | Fixed in CAD |
| PCB text 'INCOMPLETE DRAFT - DO NOT BUILD OR POWER' on F.Silkscreen (83.000, 72.000); Segment of U37 on F.Silkscreen (97.000, 71.560) | Fixed in CAD |
| Segment of U37 on F.Silkscreen (97.000, 71.560); PCB text 'INCOMPLETE DRAFT - DO NOT BUILD OR POWER' on F.Silkscreen (83.000, 72.000) | Fixed in CAD |
| PCB text 'INCOMPLETE DRAFT - DO NOT BUILD OR POWER' on F.Silkscreen (83.000, 72.000); Segment of U38 on F.Silkscreen (103.000, 71.560) | Fixed in CAD |
| PCB text 'INCOMPLETE DRAFT - DO NOT BUILD OR POWER' on F.Silkscreen (83.000, 72.000); Segment of U38 on F.Silkscreen (103.000, 71.560) | Fixed in CAD |
| PCB text 'INCOMPLETE DRAFT - DO NOT BUILD OR POWER' on F.Silkscreen (83.000, 72.000); Reference field of C87 (92.000, 71.070) | Fixed in CAD |
| Segment of C87 on F.Silkscreen (91.859, 71.990); PCB text 'INCOMPLETE DRAFT - DO NOT BUILD OR POWER' on F.Silkscreen (83.000, 72.000) | Fixed in CAD |
| PCB text 'SW-EAC  /  ENGINEERING SAMPLE' on F.Silkscreen (175.000, 147.670); Segment of J17 on F.Silkscreen (178.620, 147.770) | Fixed in CAD |
| PCB text 'SW-EAC  /  ENGINEERING SAMPLE' on F.Silkscreen (175.000, 147.670); Segment of J17 on F.Silkscreen (181.380, 147.770) | Fixed in CAD |
| PCB text 'SW-EAC  /  ENGINEERING SAMPLE' on F.Silkscreen (175.000, 147.670); Segment of J17 on F.Silkscreen (178.620, 147.770) | Fixed in CAD |
| Segment of J38 on F.Silkscreen (209.500, 153.000); Reference field of J29 (196.540, 153.180) | Open |

## `track_dangling` — 46 → 26

Validate surviving copper against pad/zone topology before trimming; keep power and differential-pair routes coordinated with their opens.

| Objects and locations | Disposition |
|---|---|
| Track [V5] on B.Cu, length 1.1760 mm (108.027, 83.693) | Open |
| Track [GND] on F.Cu, length 0.9000 mm (62.175, 98.000) | Open |
| Track [GND] on F.Cu, length 0.9000 mm (62.175, 115.500) | Open |
| Track [GND] on F.Cu, length 2.8860 mm (58.825, 98.000) | Open |
| Track [GND] on F.Cu, length 0.9000 mm (67.825, 80.500) | Open |
| Track [GND] on F.Cu, length 1.4142 mm (106.000, 97.500) | Open |
| Track [GND] on F.Cu, length 9.6500 mm (46.000, 45.580) | Open |
| Track [GND] on F.Cu, length 3.5250 mm (59.825, 134.025) | Open |
| Track [GND] on F.Cu, length 0.7000 mm (56.350, 48.500) | Open |
| Track [GND] on F.Cu, length 0.9950 mm (61.538, 105.005) | Open |
| Track [GND] on F.Cu, length 0.6200 mm (68.975, 24.600) | Open |
| Track [GND] on F.Cu, length 0.9000 mm (67.825, 42.500) | Open |
| Track [GND] on F.Cu, length 0.9000 mm (54.175, 141.500) | Open |
| Track [GND] on F.Cu, length 0.6200 mm (59.025, 24.600) | Open |
| Track [GND] on F.Cu, length 4.3558 mm (58.095, 45.580) | Open |
| Track [GND] on F.Cu, length 2.9200 mm (55.650, 45.580) | Open |
| Track [GND] on F.Cu, length 6.5250 mm (58.825, 115.500) | Open |
| Track [GND] on F.Cu, length 0.7000 mm (57.350, 67.500) | Open |
| Track [GND] on F.Cu, length 7.1842 mm (56.095, 85.580) | Open |
| Track [GND] on F.Cu, length 0.9000 mm (68.825, 61.500) | Open |
| Track [GND] on B.Cu, length 8.3495 mm (46.000, 99.000) | Open |
| Track [AUX_D3_DATA_A_UNCONNECTED] on F.Cu, length 2.1213 mm (57.962, 60.000) | Fixed in CAD |
| Track [AUX_D3_DATA_A_UNCONNECTED] on F.Cu, length 11.9620 mm (46.000, 60.000) | Fixed in CAD |
| Track [V3V3] on F.Cu, length 0.8287 mm (55.538, 42.500) | Open |
| Track [V3V3] on F.Cu, length 2.1751 mm (59.000, 132.962) | Open |
| Track [V3V3] on F.Cu, length 0.0771 mm (56.483, 61.446) | Open |
| Track [ETH_TRD3_P] on F.Cu, length 2.4980 mm (107.724, 76.207) | Open |
| Track [ETH_TRD3_P] on F.Cu, length 0.7170 mm (115.764, 65.669) | Open |
| Track [AUX_D5_MCU] on F.Cu, length 1.0501 mm (57.175, 98.000) | Fixed in CAD |
| Track [AUX_D6_MCU] on F.Cu, length 1.0465 mm (57.175, 115.500) | Fixed in CAD |
| Track [AUX_D2_MCU] on F.Cu, length 3.3500 mm (62.825, 42.500) | Fixed in CAD |
| Track [AUX_D3_MCU] on F.Cu, length 3.3500 mm (63.825, 61.500) | Fixed in CAD |
| Track [AUX_D4_MCU] on F.Cu, length 3.3500 mm (66.175, 80.500) | Fixed in CAD |
| Track [AUX_D7_MCU] on F.Cu, length 0.9320 mm (57.516, 129.841) | Fixed in CAD |
| Track [AUX_D7_MCU] on F.Cu, length 1.0168 mm (55.825, 141.500) | Fixed in CAD |
| Track [ADC_SCLK] on F.Cu, length 7.5731 mm (139.342, 112.725) | Fixed in CAD |
| Track [AUX_D2_DATA_A_UNCONNECTED] on F.Cu, length 10.4620 mm (46.000, 40.500) | Fixed in CAD |
| Track [AUX_D2_DATA_A_UNCONNECTED] on F.Cu, length 2.8284 mm (56.462, 40.500) | Fixed in CAD |
| Track [AUX_D4_3V3] on F.Cu, length 1.6256 mm (57.313, 81.650) | Fixed in CAD |
| Track [AUX_D7_3V3] on F.Cu, length 8.0380 mm (46.000, 134.000) | Fixed in CAD |
| Track [AUX_D7_3V3] on F.Cu, length 0.7071 mm (54.038, 134.000) | Fixed in CAD |
| Track [AUX_D3_FIELD] on F.Cu, length 1.8682 mm (46.000, 65.080) | Fixed in CAD |
| Track [AUX_D3_FIELD] on F.Cu, length 6.9311 mm (57.274, 66.401) | Fixed in CAD |
| Track [AUX_D3_FIELD] on F.Cu, length 1.0990 mm (56.650, 67.500) | Fixed in CAD |
| Track [AUX_D6_3V3] on F.Cu, length 0.9370 mm (60.601, 124.500) | Fixed in CAD |
| Track [AUX_D6_3V3] on B.Cu, length 1.4200 mm (46.000, 116.500) | Fixed in CAD |

## `via_dangling` — 5 → 5

Verify the retained side and return/reference coverage before removing or re-escaping.

| Objects and locations | Disposition |
|---|---|
| Via [CM4_VREF] on F.Cu - B.Cu (90.104, 76.392) | Open |
| Via [PI_TX] on F.Cu - B.Cu (115.586, 76.268) | Open |
| Via [PI_TX] on F.Cu - B.Cu (108.583, 87.762) | Open |
| Via [V3V3] on F.Cu - B.Cu (174.115, 110.291) | Open |
| Via [V3V3] on F.Cu - B.Cu (97.805, 82.636) | Open |
