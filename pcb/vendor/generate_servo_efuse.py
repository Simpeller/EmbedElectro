"""Create TI RPW0010A (TPS25947) land from TI MPQF568 datasheet p.73.
Coordinates mm; pin 1 top-left, numbering counter-clockwise. Corner land
polygon follows the manufacturer L-shaped sample; DO NOT substitute generic
10-pin QFN pads for the 2 central full-length power terminals.
"""
from pathlib import Path
p = Path(__file__).parent / 'Actuator_Drive.pretty/Texas_RPW0010A.kicad_mod'
lines = ['(footprint "Texas_RPW0010A" (version 20221018) (generator "embedr-project-local")',
         ' (layer "F.Cu") (attr smd)',
         ' (descr "TI RPW0010A 2x2mm 10-pin VQFN-HR; TI TPS25947 SLVSFC9C p73 land")',
         ' (fp_text reference "REF**" (at 0 -2) (layer "F.SilkS") (effects (font (size 0.6 0.6) (thickness 0.1))))',
         ' (fp_text value "TPS259470ARPWR" (at 0 2) (layer "F.Fab") (effects (font (size 0.6 0.6) (thickness 0.1))))',
         ' (fp_rect (start -1 -1) (end 1 1) (stroke (width 0.08) (type default)) (fill none) (layer "F.Fab"))',
         ' (fp_rect (start -1.5 -1.5) (end 1.5 1.5) (stroke (width 0.05) (type default)) (fill none) (layer "F.CrtYd"))',
         ' (fp_circle (center -1.18 -1.22) (end -1.10 -1.22) (stroke (width 0.1) (type default)) (fill solid) (layer "F.SilkS"))']
# x = +/-0.725 and y = +/-0.875 for corner pad centers.
# L-shaped corner pad with inner leg stopping at y=0.65, retaining at least
# 0.2875mm to the adjacent 0.25mm lands on 0.475mm pitch. The previous
# 0.475mm endpoint produced an unacceptable 0.1125mm copper clearance.
corner = [(-1.2,-1.2),(-.6,-1.2),(-.6,-.65),(-.9,-.65),(-.9,-.725),(-1.2,-.725)]
for pin,sx,sy in [(1,1,1),(4,1,-1),(7,-1,-1),(10,-1,1)]:
    pts = corner if (sx,sy)==(1,1) else [(x*sx,y*sy) for x,y in corner]
    ax, ay = -.75*sx, -.9*sy
    v=' '.join('(xy %.3f %.3f)' % (x-ax,y-ay) for x,y in pts)
    lines.append(' (pad "%d" smd custom (at %.3f %.3f) (size 0.1 0.1) (layers "F.Cu" "F.Paste" "F.Mask") (options (clearance outline) (anchor rect)) (primitives (gr_poly (pts %s) (width 0) (fill yes))))' % (pin,ax,ay,v))
for n,x,y in [(2,-.9,-.2375),(3,-.9,.2375),(8,.9,.2375),(9,.9,-.2375)]:
    lines.append(' (pad "%d" smd roundrect (at %.4f %.4f) (size .6 .25) (layers "F.Cu" "F.Paste" "F.Mask") (roundrect_rratio .2))' % (n,x,y))
for n,x in [(5,-.3),(6,.3)]:
    lines.append(' (pad "%d" smd roundrect (at %.3f 0) (size .25 2.4) (layers "F.Cu" "F.Paste" "F.Mask") (roundrect_rratio .18))' % (n,x))
lines.append(')')
p.write_text('\n'.join(lines)+'\n')
print(p, len(lines))
