"""Update only the source connector table's PCB coordinates from verified current-board positions.
Historical appendix and handoff notes are intentionally not rewritten. No KiCad edits.
"""
from pathlib import Path

p = Path('docs/connector-schedule.md')
s = p.read_text()
coords = [
    (46, 40.5), (46, 60), (46, 80.5), (249, 45), (249, 65),
    (249, 113.5), (188.5, 157.5), (168, 159.5), (224, 158),
    (119, 96.5), (84, 28.5), (58, 149.5), (249.5, 143),
    (158, 26.5), (184.4, 25.5), (46, 105), (98, 147),
    (46, 121), (99, 138.5), (120, 159.5), (130, 147),
    (144, 159.5), (129, 138.5), (166.5, 26), (204, 26.5),
    (225, 26.5), (197.5, 159.5), (234, 140.5), (89, 159.5),
    (249, 135), (73, 159.5), (105, 159.5), (203, 40),
    (249, 79.5), (249, 94.5), (47, 141),
]
notes = {
    4: ' — right; digital AUX should move left',
    5: ' — right; digital AUX should move left',
    6: ' — right; digital AUX should move left',
    9: ' — locked; 0.29 mm margin, mechanical fit unqualified',
    13: ' — optical connector; mating clearance unqualified',
    36: ' — left; analogue-right reorganisation pending',
}
lines = s.splitlines(keepends=True)
changed = []
in_table = False
for idx, line in enumerate(lines):
    if line.startswith('## 1. Authoritative source connector schedule'):
        in_table = True
    if line.startswith('## 2. Historical physical-board appendix'):
        in_table = False
    if not in_table or not line.startswith('| J'):
        continue
    cells = line.rstrip('\n').split('|')
    ref = cells[1].strip()
    if not (ref.startswith('J') and ref[1:].isdigit() and len(cells) == 11):
        continue
    n = int(ref[1:])
    if n not in range(1, 37):
        raise ValueError(ref)
    x, y = coords[n - 1]
    cells[8] = ' PCB (' + str(x) + ', ' + str(y) + ')' + notes.get(n, '') + ' '
    lines[idx] = '|'.join(cells) + '\n'
    changed.append(ref)
assert changed == ['J' + str(n) for n in range(1, 37)], changed
p.write_text(''.join(lines))
print('Updated 36 current J coordinates; no KiCad files changed')
