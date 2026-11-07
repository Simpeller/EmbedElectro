"""Visual connector-body review; not an enclosure fit or mating verification."""
import os
from pathlib import Path
from build123d import Compound, Pos, Rot, import_step

ROOT = Path(os.environ["EMBEDR_MECHANICAL_INPUTS_ROOT"])
BOARD_STEP = ROOT / "mechanical/imports/latest-board-with-components.step"
GH_STEP = ROOT / "mechanical/imports/jst-gh-bm06b-ghs-tbt-6.step"


def gen_step():
    board = import_step(BOARD_STEP)
    board.label = "pcb"
    # CAD frame: KiCad bounds centre (146.5, 94.5); X=+KiCad X,
    # Y=-KiCad Y, Z=top surface. Library GH STEP offset/rotation is zero.
    # These positions are measured in the current board; not a suggested move.
    gh = import_step(GH_STEP)
    rows = (42.5, 61.5, 80.5, 99.0, 116.5, 134.0)
    bodies = []
    for i, y in enumerate(rows, start=1):
        instance = Pos(46.0 - 146.5, 94.5 - y, 1.566) * Rot(Z=-90) * gh
        instance.label = f"j{i}-gh6"
        bodies.append(instance)
    return Compound(children=[board, Compound(children=bodies, label="aux-gh-bodies")],
                    label="connector-review")
