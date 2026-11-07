"""Placement plan v2 (dry run; never saves the board).

1. Bottom-half footprints (bbox centre y >= SPLIT_Y) are mirrored about x = AXIS.
   Connectors (J*/P*) use rot' = -rot so their mating face mirrors (E<->W, N/S kept).
   Other parts use the rotation in {-r, 180-r, r, r+180} whose pad pattern best
   matches the mirrored pad pattern (keeps local pin adjacency for the router).
2. "_rigid": {conn: [x, y, rot]} moves a connector and its private support
   parts (net neighbours, not U/J, depth 2) as one rigid body.
3. "_translate": {name: {"refs": [...], "d": [dx, dy]}} shifts listed refs after step 1.
4. Plain overrides ref -> [x, y, rot] (absolute origin pose) win last.
Usage: plan2.py board.kicad_pcb plan.json overrides.json
Prints overlaps, pad-edge problems and an occupancy map.
"""
import json
import math
import sys

import pcbnew

BOARD, OUT, OVRF = sys.argv[1], sys.argv[2], sys.argv[3]
OVR = json.load(open(OVRF))
AXIS, SPLIT_Y, MM = 146.5, 96.5, 1e6
FIXED = set(OVR.get("_fixed", []))
NO_MIRROR = set(OVR.get("_no_mirror", []))
RIGID = OVR.get("_rigid", {})
TRANS = OVR.get("_translate", {})
MIRROR_DOMAINS = OVR.get("_mirror_domains", "ARNV")
FORCE_MIRROR = set(OVR.get("_force_mirror", []))
poses = {k: v for k, v in OVR.items() if not k.startswith("_")}
b = pcbnew.LoadBoard(BOARD)


def dom(f):
    nets = {p.GetNetname() for p in f.Pads()}
    s = " ".join(nets)
    if any(n.startswith("RS485") for n in nets): return "R"
    if "SSR_RETURN" in nets or "SSR_V12" in nets or any(n.startswith(("SSR_CH_", "PUMP_", "SSR_PSW", "SSR_GATE")) for n in nets): return "S"
    if any(k in s for k in ("OPT_", "PH_", "RTD", "AIN", "ADC_", "AVDD", "REFIN", "LMP")): return "A"
    if "AUX_D" in s or "LEVEL_CONTACT" in s: return "D"
    if any(k in s for k in ("LED_", "SET")): return "L"
    if "SERVO" in s: return "V"
    if any(k in s for k in ("ETH", "CAM", "SPEC", "PI_", "CM4")): return "C"
    if any(k in s for k in ("VIN", "SW_5V", "SW_3V3")): return "P"
    if "CAN" in s: return "N"
    return "M"


PWR = {"GND", "V3V3", "V5", "VIN_PROTECTED", "", "SSR_V12", "SSR_RETURN"}
byNet = {}
for f in b.GetFootprints():
    for p in f.Pads():
        byNet.setdefault(p.GetNetname(), set()).add(f.GetReference())


def cluster(ref):
    seen, front = {ref}, {ref}
    for _ in range(2):
        nf = set()
        for r in front:
            for p in b.FindFootprintByReference(r).Pads():
                n = p.GetNetname()
                if n in PWR or len(byNet.get(n, ())) > 6:
                    continue
                nf |= byNet[n]
        nf -= seen
        nf = {x for x in nf if not x.startswith(("U", "J", "MH"))}
        seen |= nf
        front = nf
    return seen


rigid_members = {}
for c in RIGID:
    for r in cluster(c):
        rigid_members[r] = c
skip = FIXED | set(poses) | set(rigid_members)


def pads(f):
    return [(p.GetPosition().x / MM, p.GetPosition().y / MM) for p in f.Pads()]


def setpose(f, x, y, rot):
    f.SetOrientationDegrees(rot)
    f.SetPosition(pcbnew.VECTOR2I(int(round(x * MM)), int(round(y * MM))))


def norm(a):
    return ((a + 180) % 360) - 180


plan = {}
for f in b.GetFootprints():
    ref = f.GetReference()
    if ref in skip or ref.startswith("MH") or ref in NO_MIRROR:
        continue
    if dom(f) not in MIRROR_DOMAINS and ref not in FORCE_MIRROR:
        continue
    bb = f.GetBoundingBox(False)
    if bb.GetCenter().y / MM < SPLIT_Y:
        continue
    r0 = f.GetOrientationDegrees()
    p0 = f.GetPosition()
    tgt = [(2 * AXIS - x, y) for x, y in pads(f)]
    cands = [-r0] if ref.startswith(("J", "P")) else [-r0, 180 - r0, r0, r0 + 180]
    best = None
    for rc in cands:
        f.SetOrientationDegrees(rc)
        f.SetPosition(p0)
        pp = pads(f)
        if not pp:
            continue
        dx = sum(t[0] - q[0] for t, q in zip(tgt, pp)) / len(pp)
        dy = sum(t[1] - q[1] for t, q in zip(tgt, pp)) / len(pp)
        err = sum((q[0] + dx - t[0]) ** 2 + (q[1] + dy - t[1]) ** 2 for t, q in zip(tgt, pp))
        if best is None or err < best[0] - 1e-6:
            best = (err, rc, p0.x / MM + dx, p0.y / MM + dy)
    _, rc, nx, ny = best
    setpose(f, nx, ny, norm(rc))
    plan[ref] = [round(nx, 3), round(ny, 3), norm(rc)]

for c, (cx, cy, crot) in RIGID.items():
    fc = b.FindFootprintByReference(c)
    ox, oy = fc.GetPosition().x / MM, fc.GetPosition().y / MM
    dr = crot - fc.GetOrientationDegrees()
    ca, sa = math.cos(math.radians(dr)), math.sin(math.radians(dr))
    for r, owner in rigid_members.items():
        if owner != c:
            continue
        f = b.FindFootprintByReference(r)
        px, py = f.GetPosition().x / MM - ox, f.GetPosition().y / MM - oy
        # KiCad: +angle is CCW on screen with y down -> (x, y) -> (x c + y s, -x s + y c)
        nx, ny = cx + px * ca + py * sa, cy - px * sa + py * ca
        nr = norm(f.GetOrientationDegrees() + dr)
        setpose(f, nx, ny, nr)
        plan[r] = [round(nx, 3), round(ny, 3), nr]

for name, t in TRANS.items():
    for r in t["refs"]:
        f = b.FindFootprintByReference(r)
        nx = f.GetPosition().x / MM + t["d"][0]
        ny = f.GetPosition().y / MM + t["d"][1]
        setpose(f, nx, ny, f.GetOrientationDegrees())
        plan[r] = [round(nx, 3), round(ny, 3), norm(f.GetOrientationDegrees())]

for ref, (x, y, rot) in poses.items():
    setpose(b.FindFootprintByReference(ref), x, y, rot)
    plan[ref] = [x, y, rot]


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


EL, ET, ER, EB = 34.0, 19.5, 259.0, 169.5

# 5. "_search": {name: {"refs": [...], "target": [x, y], "margin": 0.4}} rigidly
#    translates each group to the collision-free offset (0.5 mm grid) whose group
#    centroid is closest to target.  Groups are solved in order.
for name, s in OVR.get("_search", {}).items():
    grp = [b.FindFootprintByReference(r) for r in s["refs"]]
    gset = set(s["refs"])
    m = s.get("margin", 0.4)
    others = [box(f) for f in b.GetFootprints() if f.GetReference() not in gset]
    others += [tuple(k) for k in OVR.get("_keepouts", [])] + [tuple(k) for k in s.get("keepouts", [])]
    gb = [box(f) for f in grp]
    gx = sum((q[0] + q[2]) / 2 for q in gb) / len(gb)
    gy = sum((q[1] + q[3]) / 2 for q in gb) / len(gb)
    tx, ty = s["target"]
    cands = []
    for ix in range(-240, 241):
        for iy in range(-160, 161):
            dx, dy = ix * 0.5, iy * 0.5
            cands.append(((gx + dx - tx) ** 2 + (gy + dy - ty) ** 2, dx, dy))
    cands.sort()
    found = None
    for _, dx, dy in cands:
        ok = True
        for q in gb:
            a = (q[0] + dx - m, q[1] + dy - m, q[2] + dx + m, q[3] + dy + m)
            if a[0] < EL + 0.5 or a[1] < ET + 0.5 or a[2] > ER - 0.5 or a[3] > EB - 0.5:
                ok = False
                break
            for o in others:
                if a[0] < o[2] and o[0] < a[2] and a[1] < o[3] and o[1] < a[3]:
                    ok = False
                    break
            if not ok:
                break
        if ok:
            found = (dx, dy)
            break
    print("SEARCH", name, "offset", found)
    if found:
        for f in grp:
            p = f.GetPosition()
            nx, ny = p.x / MM + found[0], p.y / MM + found[1]
            setpose(f, nx, ny, f.GetOrientationDegrees())
            plan[f.GetReference()] = [round(nx, 3), round(ny, 3), norm(f.GetOrientationDegrees())]

json.dump(plan, open(OUT, "w"), indent=0)
fps = list(b.GetFootprints())
boxes = {f.GetReference(): box(f) for f in fps}
nprob = 0
refs = sorted(boxes)
for f in fps:
    ref = f.GetReference()
    for p in f.Pads():
        pb = p.GetBoundingBox()
        if pb.GetLeft() / MM < EL + 0.4 or pb.GetTop() / MM < ET + 0.4 or pb.GetRight() / MM > ER - 0.4 or pb.GetBottom() / MM > EB - 0.4:
            print("PAD-EDGE", ref, p.GetNumber())
            nprob += 1
            break
for i, a in enumerate(refs):
    A = boxes[a]
    for k in OVR.get("_keepouts", []):
        if a not in OVR.get("_keepout_allow", []) and min(A[2], k[2]) - max(A[0], k[0]) > 0.02 and min(A[3], k[3]) - max(A[1], k[1]) > 0.02:
            print("KEEPOUT", a, k)
            nprob += 1
    for o in refs[i + 1:]:
        O = boxes[o]
        ox = min(A[2], O[2]) - max(A[0], O[0])
        oy = min(A[3], O[3]) - max(A[1], O[1])
        if ox > 0.02 and oy > 0.02:
            print("OVERLAP %s %s %.2fx%.2f at (%.1f,%.1f)" % (a, o, ox, oy, max(A[0], O[0]), max(A[1], O[1])))
            nprob += 1
print("moved", len(plan), "problems", nprob)
if "--map" in sys.argv:
    W, H, C = 90, 60, 2.5
    g = [["." for _ in range(W)] for _ in range(H)]
    for ref, (x0, y0, x1, y1) in boxes.items():
        ch = ref[0]
        for gy in range(max(0, int((y0 - ET) / C)), min(H, int((y1 - ET) / C) + 1)):
            for gx in range(max(0, int((x0 - EL) / C)), min(W, int((x1 - EL) / C) + 1)):
                g[gy][gx] = ch if g[gy][gx] in (".", ch) else "*"
    print("\n".join("%3d %s" % (int(ET + i * C), "".join(r)) for i, r in enumerate(g)))
