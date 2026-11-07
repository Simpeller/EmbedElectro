"""Compute a bottom-half mirror placement plan (dry run, never saves the board).

Bottom-half footprints (bbox centre y >= SPLIT_Y) are mirrored about x = AXIS:
new bbox centre = (2*AXIS - cx, cy), rotation = -rot.  Fixed refs never move.
Overrides (ref -> [x, y, rot]) are applied afterwards as absolute origin poses.
Writes plan JSON (ref -> [x, y, rot]) for applyPcbPlacement and prints checks
and an occupancy map of the resulting layout.
"""
import json
import sys

import pcbnew

BOARD, OUT = sys.argv[1], sys.argv[2]
OVR = json.load(open(sys.argv[3])) if len(sys.argv) > 3 else {}
AXIS = 146.5
SPLIT_Y = 96.5
FIXED = set(OVR.get("_fixed", []))
MOVE_ANYWAY = set(OVR.get("_force_mirror", []))
NO_MIRROR = set(OVR.get("_no_mirror", []))
poses = {k: v for k, v in OVR.items() if not k.startswith("_")}
MM = 1e6

b = pcbnew.LoadBoard(BOARD)


def centre(f):
    bb = f.GetBoundingBox(False)
    return (bb.GetCenter().x / MM, bb.GetCenter().y / MM)


plan = {}
for f in b.GetFootprints():
    ref = f.GetReference()
    if ref in FIXED or ref.startswith("MH") or ref in poses:
        continue
    cx, cy = centre(f)
    if (cy >= SPLIT_Y and ref not in NO_MIRROR) or ref in MOVE_ANYWAY:
        rot = -f.GetOrientationDegrees()
        f.SetOrientationDegrees(rot)
        ncx, ncy = centre(f)
        p = f.GetPosition()
        tx, ty = 2 * AXIS - cx, cy
        nx = p.x / MM + (tx - ncx)
        ny = p.y / MM + (ty - ncy)
        f.SetPosition(pcbnew.VECTOR2I(int(round(nx * MM)), int(round(ny * MM))))
        plan[ref] = [round(nx, 3), round(ny, 3), ((rot + 180) % 360) - 180]
for ref, (x, y, rot) in poses.items():
    f = b.FindFootprintByReference(ref)
    f.SetOrientationDegrees(rot)
    f.SetPosition(pcbnew.VECTOR2I(int(x * MM), int(y * MM)))
    plan[ref] = [x, y, rot]

json.dump(plan, open(OUT, "w"), indent=0)


def box(f):
    try:
        cy = f.GetCourtyard(pcbnew.F_CrtYd)
        if cy.OutlineCount() > 0:
            bb = cy.BBox()
            return (bb.GetLeft() / MM, bb.GetTop() / MM, bb.GetRight() / MM, bb.GetBottom() / MM)
    except Exception:
        pass
    bb = f.GetBoundingBox(False)
    return (bb.GetLeft() / MM, bb.GetTop() / MM, bb.GetRight() / MM, bb.GetBottom() / MM)


edge = b.GetBoardEdgesBoundingBox()
EL, ET, ER, EB = edge.GetLeft() / MM, edge.GetTop() / MM, edge.GetRight() / MM, edge.GetBottom() / MM
fps = list(b.GetFootprints())
boxes = {f.GetReference(): box(f) for f in fps}
seen = set()
nprob = 0
for f in fps:
    ref = f.GetReference()
    for p in f.Pads():
        pb = p.GetBoundingBox()
        l, t, r, bo = pb.GetLeft() / MM, pb.GetTop() / MM, pb.GetRight() / MM, pb.GetBottom() / MM
        if l < EL + 0.4 or t < ET + 0.4 or r > ER - 0.4 or bo > EB - 0.4:
            print("PAD-EDGE", ref, p.GetNumber())
            nprob += 1
            break
    a = boxes[ref]
    for other, o in boxes.items():
        if other == ref or (other, ref) in seen:
            continue
        if a[0] < o[2] and o[0] < a[2] and a[1] < o[3] and o[1] < a[3]:
            seen.add((ref, other))
            ox = min(a[2], o[2]) - max(a[0], o[0])
            oy = min(a[3], o[3]) - max(a[1], o[1])
            if ox > 0.02 and oy > 0.02:
                print("OVERLAP %s %s %.2fx%.2f at (%.1f,%.1f)" % (ref, other, ox, oy, max(a[0], o[0]), max(a[1], o[1])))
                nprob += 1
print("moved", len(plan), "problems", nprob)
