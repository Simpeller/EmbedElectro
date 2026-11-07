"""Read-only geometry fixture for the project-local TI REE0036A footprint.

Run with KiCad's bundled Python on macOS:
/Applications/KiCad/KiCad.app/Contents/Frameworks/Python.framework/Versions/3.9/bin/python3 pcb/validate_mcf8329a_footprint.py

Manufacturer reference: TI REE0036A drawing 4226725/A, April 2021,
https://www.ti.com/lit/ml/mpqf647/mpqf647.pdf (land pattern example, page 2).
TI shows 36 x 0.6 x 0.2 mm lands, 0.4 mm pitch, R0.05 typical,
2.7 x 3.7 mm exposed pad. This project footprint's existing 0.825 x 0.2
perimeter pads differ in length from TI's example; this fixture checks that
all 36 have unchanged historical centers, are contiguous single-pad copper,
and clear each other. It is not board DRC or solder-process validation.
"""
from collections import Counter
from hashlib import sha256
from math import hypot
from pathlib import Path
import pcbnew

PATH = Path(__file__).resolve().parent / 'vendor/Actuator_Drive.pretty/MCF8329A_REE0036A.kicad_mod'
F = pcbnew.FootprintLoad(str(PATH.parent), PATH.stem)
assert F, 'KiCad failed to load exact footprint'
assert F.GetFPID().GetLibItemName() == 'MCF8329A_REE0036A'
mm = lambda n: n / 1_000_000
pads = list(F.Pads())
named = [p for p in pads if p.GetNumber()]
assert len(named) == 37 and Counter(p.GetNumber() for p in named) == Counter(str(i) for i in range(1, 38))
assert len(pads) == 43 and all(p.GetLayerSet().Contains(pcbnew.F_Paste) and not p.GetLayerSet().Contains(pcbnew.F_Cu) for p in pads if not p.GetNumber())
by_number = {int(p.GetNumber()): p for p in named}
rects = []
for n, p in by_number.items():
    x, y = mm(p.GetPosition().x), mm(p.GetPosition().y)
    w, h = mm(p.GetSize().x), mm(p.GetSize().y)
    assert p.GetLayerSet().Contains(pcbnew.F_Cu), n
    assert p.GetLayerSet().Contains(pcbnew.F_Mask), n
    assert p.GetShape() != pcbnew.PAD_SHAPE_CUSTOM, n
    if n == 37:
        assert (x, y, w, h) == (0, 0, 2.7, 3.7), (n, x, y, w, h)
        assert p.GetShape() == pcbnew.PAD_SHAPE_RECT, n
        assert not p.GetLayerSet().Contains(pcbnew.F_Paste), n
    else:
        if n <= 10:
            expected = (-1.9625, round(-1.8 + (n - 1) * 0.4, 4), 0.825, 0.2)
        elif n <= 18:
            expected = (round(-1.4 + (n - 11) * 0.4, 4), 2.4625, 0.2, 0.825)
        elif n <= 28:
            expected = (1.9625, round(1.8 - (n - 19) * 0.4, 4), 0.825, 0.2)
        else:
            expected = (round(1.4 - (n - 29) * 0.4, 4), -2.4625, 0.2, 0.825)
        assert all(abs(a-b) < 1e-6 for a, b in zip((x,y,w,h), expected)), (n, (x,y,w,h), expected)
        assert p.GetShape() == pcbnew.PAD_SHAPE_ROUNDRECT, n
        assert p.GetLayerSet().Contains(pcbnew.F_Paste), n
        assert round(mm(p.GetRoundRectCornerRadius()), 6) == 0.05, n
        assert min(w,h) >= 0.127, n
    rects.append((n, x, y, w, h))
# Bounding rectangles conservatively underestimate actual roundrect-pad spacing.
spacings = []
for i, (n,x,y,w,h) in enumerate(rects):
    for k,X,Y,W,H in rects[i+1:]:
        dx = max(0, abs(x-X) - (w+W)/2)
        dy = max(0, abs(y-Y) - (h+H)/2)
        spacings.append((hypot(dx,dy), n, k))
smallest = min(spacings)
assert smallest[0] >= 0.127, smallest
print('KiCad:', pcbnew.GetBuildVersion())
print('SHA256:', sha256(PATH.read_bytes()).hexdigest())
print('pad map: left 1..10 top-to-bottom; bottom 11..18 left-to-right; right 19..28 bottom-to-top; top 29..36 right-to-left; center EP 37')
print('37 copper pads + 6 paste-only windows; perimeter 0.825 x 0.2 mm / 0.2 x 0.825 mm; EP 2.7 x 3.7 mm')
print('minimum conservative rectangular pad-to-pad spacing: %.4f mm (%d:%d)' % smallest)
print('PASS: all 36 perimeter lands KiCad roundrect, minimum copper minor dimension 0.2 mm > 0.127 mm')
