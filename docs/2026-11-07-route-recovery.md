# Routing recovery — 2026-11-07 (PCB-only, not released)

Primary source: `pcb/main.zen`. Live board: `pcb/layout/main.kicad_pcb`, SHA-256 `a8d3c6e0d54ee14aa82f329fdddaee529478ab25b1cc2836fcc99b4e9caf9a1c` after local repairs. Board revision from the last applied edit: `e339db09f6faa9e4c4eec5af4409795970879f51df54d770d8a6ce7d8c3a5724`. Live board remains 225 × 150 mm, four copper layers; PCBWay standard rigid 4-layer 1 oz profile. Preserve logic GND, RS485_ISOGND and SSR/channel returns as separate nets.

## Changes applied

- Rejected Freerouting remainder candidate `de834cf0-c4f1-453e-9859-b05d1c45a772` was **not** applied. Its inspection contains an added dangling `ETH_TRD0_P` track on In2.Cu and two new hole-spacing warnings. The attempted `applyPcbBoardCandidate` was invalid because a route result is not a registered board-edit preview; the original board was preserved.
- With revision-checked `editPcbCopper` previews, moved the `SPEC_SCL`, `SWDIO` and GND vias and their attached short track endpoints to clear four PCBWay via-hole-spacing errors. Native DRC remained at 136 open connections, and the three KiCad hole-spacing warnings resolved. The second GND adjustment also addressed the fourth PCBWay finding (which KiCad had not warned about).
- With `connectPcbPlanePads` at 2.5 mm stub reach, connected `J10.132` and `J10.138` to existing GND plane vias: 136 → 134 open connections, no added DRC violations. The five remaining GND pads `J10.144`, `.150`, `.155`, `.7` and `U36.27` remained blocked by other-net copper even when previewed at 5 mm; do not infer that they are connected.
- Relocated J13 reference from the board edge to (243, 49) mm; `silk_edge_clearance` warning resolved.
- Relocated the full-size, front-side `INCOMPLETE DRAFT - DO NOT BUILD OR POWER` legend to (83, 72) mm, visibly clear of nearby pads and outline in the reviewed F.SilkS/Edge.Cuts image. No new native DRC violations; silkscreen findings reduced by seven.

## Revision-specific validation

Latest `runPcbChecks`: `.embedr/agent-artifacts/pcb-checks-86f507c0-df8a-45b8-83b4-d616f9c3db58.json` (2026-11-07 07:55 UTC). Configuration PASS; four-layer source/board/stackup agreement PASS; Zen ERC PASS (0 errors/warnings, 58 advice); PCBWay DFM PASS (0 findings, 21 rules configured); KiCad DRC FAIL (134 unconnected errors, 344 silkscreen warnings). No orderable quote or fabrication approval. Source built successfully with 336 electrical components. Fresh checks are needed after any edit.

## Blocking limits and next routing action

`autoLayoutPcbBoard` with `preserve_valid` copper and routing layers F.Cu/In2.Cu/B.Cu was attempted three times, including after the user freed more disk; all stopped **before** routing with `Billing is still settling another paid request. Retry PCB automation shortly.` No paid candidate was produced. The user requires at least 3 GiB free before synchronization/routing. At 07:55, `df -k .` reported 3,962,708 KiB = 3.78 GiB free, but this has fluctuated below the threshold: **remeasure immediately before every router or sync**. Routing must be resumed only after the condition and billing availability; the router's native paid approval is the approval route. Do not substitute a hand-drawn whole-board route.

Physical review remains open: J36 (pH BNC) courtyard/body envelope reaches x = 279.9 mm beyond the x = 259 mm board edge; a designed connector overhang may be intended, but enclosure/front-panel clearance and mounting must be checked. Source docs flag pH electrode 10 bar qualification, high-impedance guard/leakage and field-side safety as unresolved. Do not energize, attach field loops, fabricate or order this draft. Once routing is complete, inspect all copper layers, complete missing GND pads, fix remaining silk and native findings and run fresh ERC/DRC/PCBWay DFM before any purchasing decision.
