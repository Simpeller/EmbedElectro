"""Compute collision-free F.Silkscreen positions for functional labels and
reference designators.  Read-only: loads the board with KiCad pcbnew, moves
texts in memory only, and writes a JSON list of editPcbGraphics edits.

usage: <kicad-python> silk_fix.py <board.kicad_pcb> <drc-report.json> <out.json>
"""
import json, math, sys
import pcbnew

BOARD, REPORT, OUT = sys.argv[1:4]
b = pcbnew.LoadBoard(BOARD)
F = pcbnew.F_SilkS
MM = pcbnew.FromMM
SILK_CLR = MM(0.12)      # rule 0.10 mm + margin
PAD_CLR = MM(0.17)       # silk to exposed copper/mask + margin
EDGE_CLR = MM(0.5)

# ---------------------------------------------------------------- obstacles
class Obs:
    def __init__(self, item, shape, clr, owner):
        self.item, self.shape, self.clr, self.owner = item, shape, clr, owner
        bb = item.GetBoundingBox()
        self.x0, self.y0 = bb.GetLeft() - clr, bb.GetTop() - clr
        self.x1, self.y1 = bb.GetRight() + clr, bb.GetBottom() + clr

GRID = MM(5)
grid = {}
def add_obs(o):
    for gx in range(int(o.x0 // GRID), int(o.x1 // GRID) + 1):
        for gy in range(int(o.y0 // GRID), int(o.y1 // GRID) + 1):
            grid.setdefault((gx, gy), []).append(o)

def remove_obs(item):
    for lst in grid.values():
        lst[:] = [o for o in lst if o.item is not item]

movable_ids = set()
rep = json.load(open(REPORT))
for v in rep['checks']['drc']['report']['violations']:
    if v['type'] not in ('silk_overlap', 'silk_over_copper'):
        continue
    for it in v['items']:
        dsc = it['description']
        if dsc.startswith('Reference field') or dsc.startswith('PCB text'):
            movable_ids.add(it['uuid'])

fp_of = {}
texts = {}
for fp in b.GetFootprints():
    ref = fp.Reference()
    texts[ref.m_Uuid.AsString()] = ref
    fp_of[ref.m_Uuid.AsString()] = fp
    for g in fp.GraphicalItems():
        if g.GetLayer() == F and g.m_Uuid.AsString() not in movable_ids:
            if isinstance(g, pcbnew.PCB_TEXT) and not g.IsVisible():
                continue
            add_obs(Obs(g, g.GetEffectiveShape(F), SILK_CLR, fp))
    for f in (fp.Reference(), fp.Value()):
        if f.GetLayer() == F and f.IsVisible() and f.m_Uuid.AsString() not in movable_ids:
            add_obs(Obs(f, f.GetEffectiveShape(F), SILK_CLR, fp))
    for p in fp.Pads():
        if p.IsOnLayer(pcbnew.F_Cu) or p.IsOnLayer(pcbnew.F_Mask):
            add_obs(Obs(p, p.GetEffectiveShape(pcbnew.F_Cu), PAD_CLR, fp))
for d in b.GetDrawings():
    if d.GetLayer() == F:
        texts[d.m_Uuid.AsString()] = d if isinstance(d, pcbnew.PCB_TEXT) else None
        if d.m_Uuid.AsString() not in movable_ids:
            add_obs(Obs(d, d.GetEffectiveShape(F), SILK_CLR, None))
    if d.GetLayer() == pcbnew.Edge_Cuts:
        add_obs(Obs(d, d.GetEffectiveShape(pcbnew.Edge_Cuts), EDGE_CLR, None))
edge = b.GetBoardEdgesBoundingBox()

fps = list(b.GetFootprints())
fp_boxes = {}
for fp in fps:
    bb = fp.GetBoundingBox(False)   # without texts
    fp_boxes[fp.GetReference()] = (bb.GetLeft(), bb.GetTop(), bb.GetRight(), bb.GetBottom())

def box_dist(bx, x, y):
    dx = max(bx[0] - x, 0, x - bx[2]); dy = max(bx[1] - y, 0, y - bx[3])
    return math.hypot(dx, dy)

def collides(t):
    bb = t.GetBoundingBox()
    if (bb.GetLeft() < edge.GetLeft() + EDGE_CLR or bb.GetRight() > edge.GetRight() - EDGE_CLR or
            bb.GetTop() < edge.GetTop() + EDGE_CLR or bb.GetBottom() > edge.GetBottom() - EDGE_CLR):
        return True
    s = t.GetEffectiveShape(F)
    seen = set()
    for gx in range(int(bb.GetLeft() // GRID) - 1, int(bb.GetRight() // GRID) + 2):
        for gy in range(int(bb.GetTop() // GRID) - 1, int(bb.GetBottom() // GRID) + 2):
            for o in grid.get((gx, gy), ()):
                if id(o) in seen:
                    continue
                seen.add(id(o))
                if o.item is t:
                    continue
                if o.x1 < bb.GetLeft() or o.x0 > bb.GetRight() or o.y1 < bb.GetTop() or o.y0 > bb.GetBottom():
                    continue
                if s.Collide(o.shape, o.clr):
                    return True
    return False

def set_text(t, x, y, rot, size, thick):
    t.SetTextSize(pcbnew.VECTOR2I(MM(size), MM(size)))
    t.SetTextThickness(MM(thick))
    t.SetTextAngle(pcbnew.EDA_ANGLE(rot, pcbnew.DEGREES_T))
    t.SetPosition(pcbnew.VECTOR2I(int(x), int(y)))

SIZES = [(1.0, 0.15), (0.8, 0.12), (0.7, 0.11), (0.6, 0.10)]

def search(t, anchor_box, own_ref, sizes, rots, max_gap_mm=3.0, ambiguity=True, step=0.25, rivals=None):
    """Return best (x,y,rot,size,thick) around anchor_box or None."""
    ax0, ay0, ax1, ay1 = anchor_box
    cx, cy = (ax0 + ax1) / 2, (ay0 + ay1) / 2
    best = None
    for si, (size, thick) in enumerate(sizes):
        for rot in rots:
            set_text(t, cx, cy, rot, size, thick)
            tb = t.GetBoundingBox(); hw, hh = tb.GetWidth() / 2, tb.GetHeight() / 2
            cands = []
            g = 0.15
            while g <= max_gap_mm + 1e-9:
                G = MM(g)
                for frac in (0.5, 0.3, 0.7, 0.0, 1.0, -0.3, 1.3):
                    xs = ax0 + (ax1 - ax0) * frac; ys = ay0 + (ay1 - ay0) * frac
                    cands += [(xs, ay0 - G - hh), (xs, ay1 + G + hh),
                              (ax0 - G - hw, ys), (ax1 + G + hw, ys)]
                g += step
            for (x, y) in cands:
                set_text(t, x, y, rot, size, thick)
                if collides(t):
                    continue
                d = math.hypot(x - cx, y - cy)
                if ambiguity and own_ref:
                    own = box_dist(fp_boxes[own_ref], x, y)
                    other = min(box_dist(bx, x, y) for r, bx in fp_boxes.items() if r != own_ref)
                    if other + MM(0.05) < own:
                        continue
                if rivals:
                    own = box_dist(anchor_box, x, y)
                    if any(box_dist(fp_boxes[r], x, y) + MM(0.5) < own for r in rivals):
                        continue
                score = d + si * MM(1.5) + (0 if rot in (0, 180) else MM(0.4))
                if best is None or score < best[0]:
                    best = (score, x, y, rot, size, thick)
            if best is not None and best[4] == size:
                break
        if best is not None:
            break
    if best is None:
        return None
    return best[1:]

edits = []
report = {'placed': [], 'hidden': [], 'failed': []}

def commit(t, res, uid, extra=None):
    x, y, rot, size, thick = res
    set_text(t, x, y, rot, size, thick)
    add_obs(Obs(t, t.GetEffectiveShape(F), SILK_CLR, None))
    e = {'action': 'update', 'id': uid, 'position': {'x': round(pcbnew.ToMM(x), 3), 'y': round(pcbnew.ToMM(y), 3)},
         'rotation': rot, 'sizeMm': size, 'widthMm': thick}
    if extra:
        e.update(extra)
    edits.append(e)

# ---------------------------------------------------------- functional labels
def fpbox(*refs):
    bxs = [fp_boxes[r] for r in refs]
    return (min(b[0] for b in bxs), min(b[1] for b in bxs), max(b[2] for b in bxs), max(b[3] for b in bxs))

LABELS = json.load(open(sys.argv[4])) if len(sys.argv) > 4 else []
label_texts = {}
for L in LABELS:
    uid = L.get('id')
    if L.get('delete'):
        t = texts.get(uid)
        if t is not None:
            remove_obs(t)
        edits.append({'action': 'delete', 'id': uid}); continue
    if uid and uid in texts and texts[uid] is not None:
        t = texts[uid]
        remove_obs(t)
    else:
        t = pcbnew.PCB_TEXT(b); t.SetLayer(F)
    t.SetText(L['text'])
    t.SetHorizJustify(pcbnew.GR_TEXT_H_ALIGN_CENTER); t.SetVertJustify(pcbnew.GR_TEXT_V_ALIGN_CENTER)
    box = fpbox(*L['anchor']) if 'anchor' in L else tuple(MM(v) for v in L['box'])
    rivals = None
    if 'anchor' in L and L['anchor'][0].startswith('J'):
        rivals = [r for r in fp_boxes if r.startswith('J') and r not in L['anchor']]
    res = search(t, box, L['anchor'][0] if 'anchor' in L else None,
                 [(0.8, 0.12), (0.7, 0.11), (0.6, 0.10)], L.get('rots', [0, 90]),
                 max_gap_mm=L.get('gap', 6.0), ambiguity=False, step=0.25, rivals=rivals)
    if res is None:
        report['failed'].append(L['text']); continue
    if uid and uid in texts and texts[uid] is not None:
        commit(t, res, uid, {'text': L['text']})
    else:
        x, y, rot, size, thick = res
        set_text(t, x, y, rot, size, thick)
        add_obs(Obs(t, t.GetEffectiveShape(F), SILK_CLR, None))
        edits.append({'action': 'add', 'kind': 'text', 'layer': 'F.Silkscreen', 'text': L['text'],
                      'position': {'x': round(pcbnew.ToMM(x), 3), 'y': round(pcbnew.ToMM(y), 3)},
                      'rotation': rot, 'sizeMm': size, 'widthMm': thick})
    report['placed'].append((L['text'], [round(pcbnew.ToMM(res[0]), 2), round(pcbnew.ToMM(res[1]), 2)], res[2], res[3]))
handled = {L.get('id') for L in LABELS}

# -------------------------------------------------------- reference fields
refs = [(uid, t) for uid, t in texts.items() if uid in movable_ids and uid in fp_of and uid not in handled]
refs.sort(key=lambda u: (fp_boxes[fp_of[u[0]].GetReference()][2] - fp_boxes[fp_of[u[0]].GetReference()][0]))
for uid, t in refs:
    fp = fp_of[uid]; r = fp.GetReference()
    res = search(t, fp_boxes[r], r, SIZES, [0, 90], max_gap_mm=2.0)
    if res is None:
        res = search(t, fp_boxes[r], r, SIZES[-1:], [0, 90], max_gap_mm=4.0)
    if res is None:
        edits.append({'action': 'update', 'id': uid, 'visible': False})
        report['hidden'].append(r)
    else:
        commit(t, res, uid)
        report['placed'].append((r, round(pcbnew.ToMM(res[0]), 2), round(pcbnew.ToMM(res[1]), 2), res[2], res[3]))

json.dump({'edits': edits, 'report': report}, open(OUT, 'w'), indent=1)
print('edits', len(edits), 'hidden', len(report['hidden']), report['hidden'], 'failed', report['failed'])
