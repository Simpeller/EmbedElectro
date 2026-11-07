"""Dry-run placement checker: applies proposed poses in memory only (never saves)
and reports courtyard-bbox overlaps and board-outline violations.
Usage: python3 place_check.py <board> <plan.json>
plan.json: {"REF": [x, y, rot], ...}
"""
import json
import sys

import pcbnew

board_path, plan_path = sys.argv[1], sys.argv[2]
plan = json.load(open(plan_path))
b = pcbnew.LoadBoard(board_path)
MM = 1e6
for ref, (x, y, rot) in plan.items():
    f = b.FindFootprintByReference(ref)
    if f is None:
        print("MISSING", ref)
        continue
    f.SetPosition(pcbnew.VECTOR2I(int(x * MM), int(y * MM)))
    f.SetOrientationDegrees(rot)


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
allow_overhang = set(plan.get("_overhang", [])) if isinstance(plan, dict) else set()
fps = list(b.GetFootprints())
boxes = {f.GetReference(): box(f) for f in fps}
problems = 0
for ref in plan:
    if ref.startswith("_"):
        continue
    a = boxes[ref]
    f = b.FindFootprintByReference(ref)
    # pads must be inside outline with 0.4 mm margin
    for p in f.Pads():
        pb = p.GetBoundingBox()
        l, t, r, bo = pb.GetLeft() / MM, pb.GetTop() / MM, pb.GetRight() / MM, pb.GetBottom() / MM
        if l < EL + 0.4 or t < ET + 0.4 or r > ER - 0.4 or bo > EB - 0.4:
            print("PAD-EDGE", ref, p.GetNumber(), round(l, 2), round(t, 2), round(r, 2), round(bo, 2))
            problems += 1
    for other, o in boxes.items():
        if other == ref or (other in plan and other < ref):
            continue
        if a[0] < o[2] and o[0] < a[2] and a[1] < o[3] and o[1] < a[3]:
            ox = min(a[2], o[2]) - max(a[0], o[0])
            oy = min(a[3], o[3]) - max(a[1], o[1])
            print("OVERLAP", ref, other, "%.2f x %.2f mm" % (ox, oy))
            problems += 1
print("problems", problems)
