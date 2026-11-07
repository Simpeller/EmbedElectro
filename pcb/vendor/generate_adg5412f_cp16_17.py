"""Project-local exact CP-16-17 candidate: ADG5412F Rev B/C page 28.
Package dimensions are manufacturer outline, not an approved SMT assembly land pattern.
Do not place on the live board until land and paste pattern are reviewed.
"""
from pathlib import Path
p = Path(__file__).parent / 'AUX_Qualified.pretty' / 'ADI_CP-16-17_LFCSP-16-1EP_4x4mm_P0.65mm_EP2.6x2.6mm.kicad_mod'
p.parent.mkdir(parents=True, exist_ok=True)
name = p.stem
lines = [f'(footprint "{name}" (version 20240108) (generator "embedr-project-local") (layer "F.Cu")',
 ' (descr "ADI ADG5412FBCPZ CP-16-17 LFCSP_WQ 16+EP; source ADG5412F/ADG5413F datasheet page 28")',
 ' (attr smd)',
 ' (property "Reference" "REF**" (at 0 -3 0) (layer "F.SilkS") (effects (font (size 0.8 0.8) (thickness 0.12))))',
 f' (property "Value" "{name}" (at 0 3 0) (layer "F.Fab") (effects (font (size 0.8 0.8) (thickness 0.12))))',
 ' (fp_rect (start -2 -2) (end 2 2) (stroke (width 0.1) (type default)) (fill none) (layer "F.Fab"))',
 ' (fp_rect (start -2.4 -2.4) (end 2.4 2.4) (stroke (width 0.05) (type default)) (fill none) (layer "F.CrtYd"))',
 ' (fp_circle (center -1.65 -1.65) (end -1.52 -1.65) (stroke (width 0.1) (type default)) (fill none) (layer "F.Fab"))',
 ' (fp_circle (center -2.35 -2.35) (end -2.23 -2.35) (stroke (width 0.12) (type default)) (fill none) (layer "F.SilkS"))']
# Top view KiCad: pins 1-4 left (top to bottom), 5-8 bottom (left to right),
# 9-12 right (bottom to top), 13-16 top (right to left).
for i in range(4):
 y = -0.975 + 0.65*i
 lines.append(f' (pad "{i+1}" smd rect (at -1.85 {y:.3f}) (size 0.65 0.35) (layers "F.Cu" "F.Paste" "F.Mask"))')
for i in range(4):
 x = -0.975 + 0.65*i
 lines.append(f' (pad "{i+5}" smd rect (at {x:.3f} 1.85) (size 0.35 0.65) (layers "F.Cu" "F.Paste" "F.Mask"))')
for i in range(4):
 y = 0.975 - 0.65*i
 lines.append(f' (pad "{i+9}" smd rect (at 1.85 {y:.3f}) (size 0.65 0.35) (layers "F.Cu" "F.Paste" "F.Mask"))')
for i in range(4):
 x = 0.975 - 0.65*i
 lines.append(f' (pad "{i+13}" smd rect (at {x:.3f} -1.85) (size 0.35 0.65) (layers "F.Cu" "F.Paste" "F.Mask"))')
# 2.6 mm EP sits inside datasheet's 2.5-2.7 mm range, pin 17 tied VSS.
# Conservative 4-window paste pattern, 47.9% aperture coverage: 4*0.81/6.76.
lines.append(' (pad "17" smd rect (at 0 0) (size 2.6 2.6) (layers "F.Cu" "F.Mask"))')
for x in (-0.65,0.65):
 for y in (-0.65,0.65):
  lines.append(f' (pad "" smd rect (at {x:.2f} {y:.2f}) (size 0.90 0.90) (layers "F.Paste"))')
lines.append(')')
p.write_text('\n'.join(lines)+'\n')
print(p)
