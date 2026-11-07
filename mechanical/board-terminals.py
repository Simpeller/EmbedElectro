"""PCB STEP plus missing, exact-named KiCad Phoenix terminal-block 3D models.

Bare board is imported unmodified; all 24 Phoenix terminals, including nine
with obsolete .wrl-only board pointers, are added. Other components omitted from
this view to keep cloud STEP and two preview artifacts under the 20 MB cap.
Imported KiCad models are mechanical reference geometry, not proof of purchased
part SKU, screw clearance, no collisions, PCB routing or assembly readiness.
"""
import json
import os
from pathlib import Path
from build123d import Compound, Pos, Rot, import_step

INPUTS = Path(os.environ["EMBEDR_MECHANICAL_INPUTS_ROOT"])
MODEL_BY_FOOTPRINT = {
    "TerminalBlock_Phoenix_MKDS-3-3-5.08_1x03_P5.08mm_Horizontal": "mechanical/imports/mkds3-3pin.step",
    "TerminalBlock_Phoenix_MKDS-3-2-5.08_1x02_P5.08mm_Horizontal": "mechanical/imports/mkds3-2pin.step",
    "TerminalBlock_Phoenix_MKDS-1,5-8-5.08_1x08_P5.08mm_Horizontal": "mechanical/imports/mkds15-8pin.step",
    "TerminalBlock_Phoenix_MKDS-1,5-3-5.08_1x03_P5.08mm_Horizontal": "mechanical/imports/mkds15-3pin.step",
    "TerminalBlock_Phoenix_MKDS-1,5-2-5.08_1x02_P5.08mm_Horizontal": "mechanical/imports/mkds15-2pin.step",
}
TERMINAL_REFS = {"J1", "J2", "J3", "J5", "J9", "J10", "J11", "J12", "J13", "J14", "J16", "J21", "J22", "J23", "J24", "J25", "J26", "J27", "J29", "J30", "J31", "J32", "J34", "J35"}


def gen_step() -> Compound:
    with open(os.environ["EMBEDR_MECHANICAL_CONTEXT"], "r", encoding="utf-8") as f:
        context = json.load(f)
    board_sha = context["source"]["sha256"]
    if board_sha != "dbdee69e075e6c794af7b93b58393ff1959ae0525e18d43d0ae13c4b94c491d0":
        raise ValueError("Board changed; re-export board STEP and re-verify missing refs before rebuild")
    pcb = import_step(INPUTS / "mechanical/imports/bare-board.step")
    pcb.label = "pcb"
    terminals = []
    for component in context["components"]:
        ref = component["ref"]
        if ref not in TERMINAL_REFS:
            continue
        identity = component["footprint"].split(":")[-1]
        source = MODEL_BY_FOOTPRINT.get(identity)
        if source is None or component["side"] != "top":
            raise ValueError("Unexpected footprint or assembly side for " + ref)
        pose = component["pose"]
        solid = import_step(INPUTS / source)
        solid = Pos(pose["x"], pose["y"], pose["z"]) * Rot(0, 0, pose["rotationDeg"]) * solid
        solid.label = ref.lower()
        terminals.append(solid)
    if {s.label.upper() for s in terminals} != TERMINAL_REFS:
        raise ValueError("Expected Phoenix terminal references absent in PCB context")
    return Compound(children=[pcb, Compound(children=terminals, label="terminal-blocks")], label="board-with-terminals")
