"""Project-local AD7124-8BCPZ (CP-32-12) KiCad assets.

Source: ADI AD7124-8 Rev F, pp 15-17 (Table 7, Fig 9), p94 (Fig 129).
Mirrored copy of ADI Rev F: docs/references/AD7124-8-revF-mirror.pdf.
BCPZ is CP-32-12, 5.0 mm square, 0.75 mm nominal height, 0.5 mm
perimeter pitch, 3.6 mm nominal square exposed pad, EP to AVSS.
Chosen LAND PATTERN (not an ADI recommended pad drawing): 0.65 mm
radial x 0.30 mm tangential NSMD pads at 2.35 mm radial center;
3.6 mm square EP. As fabricated inspect solder mask dam/assembly paste;
compare to ADI evaluation board CAD before an order. Courtyard ±2.95 mm.
"""
from pathlib import Path

HERE = Path(__file__).parent
MPN = "AD7124-8BCPZ"
PINS = [
    "REGCAPD", "IOVDD", "DGND", "AIN0/IOUT/VBIAS",
    "AIN1/IOUT/VBIAS", "AIN2/IOUT/VBIAS/P1", "AIN3/IOUT/VBIAS/P2",
    "AIN4/IOUT/VBIAS/P3", "AIN5/IOUT/VBIAS/P4", "AIN6/IOUT/VBIAS",
    "AIN7/IOUT/VBIAS", "REFIN1(+)", "REFIN1(-)",
    "AIN8/IOUT/VBIAS", "AIN9/IOUT/VBIAS", "AIN10/IOUT/VBIAS",
    "AIN11/IOUT/VBIAS", "AIN12/IOUT/VBIAS", "AIN13/IOUT/VBIAS",
    "AIN14/IOUT/VBIAS/REFIN2(+)", "AIN15/IOUT/VBIAS/REFIN2(-)",
    "REFOUT", "AVSS", "REGCAPA", "PSW", "AVDD", "SYNC",
    "DOUT/RDY", "DIN", "SCLK", "CLK", "CS", "EP",
]
assert len(PINS) == 33 and len(set(PINS)) == 33
URL = 'https://www.analog.com/media/en/technical-documentation/data-sheets/ad7124-8.pdf'

# Draw conventional top-view pin order: 1..8 left top to bottom, 9..16
# bottom left to right, 17..24 right bottom to top, 25..32 top right to left.
lines = [
    '(kicad_symbol_lib (version 20211014) (generator "embedr-project-local")',
    f'  (symbol "{MPN}" (in_bom yes) (on_board yes)',
    '    (property "Reference" "U" (id 0) (at 0 17.78 0) (effects (font (size 1.27 1.27))))',
    f'    (property "Value" "{MPN}" (id 1) (at 0 -17.78 0) (effects (font (size 1.27 1.27))))',
    f'    (property "Footprint" "Package_DFN_QFN:ADI_CP-32-12_5x5mm_P0.5mm_EP3.6mm" (id 2) (at 0 0 0) (effects (font (size 1.27 1.27)) hide))',
    f'    (property "Datasheet" "{URL}" (id 3) (at 0 0 0) (effects (font (size 1.27 1.27)) hide))',
    f'    (symbol "{MPN}_0_1" (rectangle (start -12.7 15.24) (end 12.7 -15.24) (stroke (width 0.254) (type default)) (fill (type background))))',
    f'    (symbol "{MPN}_1_1"',
]
for i, name in enumerate(PINS, 1):
    typ = ('power_in' if name in ('AVDD', 'IOVDD', 'AVSS', 'DGND') else 'passive')
    if i <= 8:
        x, y, angle = -15.24, 12.7 - (i-1)*2.54, 0
    elif i <= 16:
        x, y, angle = -8.89 + (i-9)*2.54, -17.78, 90
    elif i <= 24:
        x, y, angle = 15.24, -12.7 + (i-17)*2.54, 180
    elif i <= 32:
        x, y, angle = 8.89 - (i-25)*2.54, 17.78, 270
    else:
        x, y, angle = 0, -17.78, 90
    num = str(i) if i <= 32 else '33'
    # Datasheet names an EP rather than a numbered signal pin. KiCad EP=33.
    lines.append(f'      (pin {typ} line (at {x:.2f} {y:.2f} {angle}) (length 2.54) '
                 f'(name "{name}" (effects (font (size 1.0 1.0)))) '
                 f'(number "{num}" (effects (font (size 1.0 1.0)))))')
lines += ['    )', '  )', ')', '']
(HERE / f'{MPN}.kicad_sym').write_text('\n'.join(lines))

f = [
    '(footprint "ADI_CP-32-12_5x5mm_P0.5mm_EP3.6mm"',
    '  (version 20240108) (generator "embedr-project-local") (layer "F.Cu")',
    '  (descr "AD7124-8BCPZ CP-32-12, ADI Rev F Fig 129; project-chosen NSMD land pattern; 5x5 mm, 3.6 mm EP")',
    '  (attr smd)',
    '  (fp_text reference "REF**" (at 0 -3.45) (layer "F.SilkS") (effects (font (size 0.8 0.8) (thickness 0.12))))',
    f'  (fp_text value "{MPN}" (at 0 3.45) (layer "F.Fab") (effects (font (size 0.8 0.8) (thickness 0.12))))',
    '  (fp_rect (start -2.5 -2.5) (end 2.5 2.5) (stroke (width 0.10) (type default)) (fill none) (layer "F.Fab"))',
    '  (fp_rect (start -2.95 -2.95) (end 2.95 2.95) (stroke (width 0.05) (type default)) (fill none) (layer "F.CrtYd"))',
    '  (fp_circle (center -2.90 -2.90) (end -2.72 -2.90) (stroke (width 0.10) (type default)) (fill solid) (layer "F.SilkS"))',
    '  (fp_text user "${REFERENCE}" (at 0 0) (layer "F.Fab") (effects (font (size 0.65 0.65) (thickness 0.10))))',
]
for i in range(1, 33):
    p = -1.75 + ((i-1) % 8)*0.5
    if i <= 8:      x, y, ang = -2.35, p, 0
    elif i <= 16:   x, y, ang = p, 2.35, 90
    elif i <= 24:   x, y, ang = 2.35, -p, 0
    else:           x, y, ang = -p, -2.35, 90
    # For a 90° pad KiCad's width axis becomes vertical; 0.65 radial.
    f.append(f'  (pad "{i}" smd rect (at {x:.2f} {y:.2f} {ang}) (size 0.65 0.30) (layers "F.Cu" "F.Paste" "F.Mask"))')
f.append('  (pad "33" smd rect (at 0 0) (size 3.60 3.60) (layers "F.Cu" "F.Mask"))')
# Four paste windows / roughly 55% coverage of the EP, avoid solder float.
for x in (-0.68, 0.68):
    for y in (-0.68, 0.68):
        f.append(f'  (pad "" smd rect (at {x:.2f} {y:.2f}) (size 1.28 1.28) (layers "F.Paste"))')
f += [')', '']
(HERE / 'Package_DFN_QFN.pretty').mkdir(exist_ok=True)
(HERE / 'Package_DFN_QFN.pretty' / 'ADI_CP-32-12_5x5mm_P0.5mm_EP3.6mm.kicad_mod').write_text('\n'.join(f))
print(f'Generated {MPN} exact pin symbol, 32 pads and EP')
