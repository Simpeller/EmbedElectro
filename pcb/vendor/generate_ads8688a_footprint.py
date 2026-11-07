"""Generate a candidate ADS8688A DBT0038A land pattern; not commissioned.
Source: TI mpds368a / 4220221/A (05/2020), https://www.ti.com/lit/ml/mpds368a/mpds368a.pdf
TI example: 38x1.5 mm x 0.3 mm pads, 0.5 mm pitch, 5.8 mm pad-row centers.
Package body 9.65..9.75 x 4.35..4.45 mm, 1.2 mm max seated height.
Pin order per ADS8688A datasheet SBAS680 section 6 (top view):
https://www.ti.com/document-viewer/ADS8688A/datasheet/pin_configuration_and_functions
Independent unit/numbering check below; geometry and electrical behavior not qualified.
"""
from pathlib import Path
import re

out = Path(__file__).resolve().parent / 'AUX_Qualified.pretty' / 'ADS8688A_DBT0038A.kicad_mod'
name = out.stem
lines = [f'(module {name} (layer F.Cu)',
    '  (descr "TI ADS8688AIDBTR; DBT0038A TSSOP38; TI 4220221/A example land; asset only; no AUX connection")',
    '  (tags "ADS8688A DBT0038A TSSOP38 0.5mm")', '  (attr smd)',
    '  (fp_text reference REF** (at 0 -5.65) (layer F.SilkS) (effects (font (size 0.8 0.8) (thickness 0.12))))',
    f'  (fp_text value {name} (at 0 5.65) (layer F.Fab) (effects (font (size 0.8 0.8) (thickness 0.12))))']
for x1,y1,x2,y2 in [(-2.2,-4.85,2.2,-4.85),(2.2,-4.85,2.2,4.85),(2.2,4.85,-2.2,4.85),(-2.2,4.85,-2.2,-4.85)]:
    lines.append(f'  (fp_line (start {x1} {y1}) (end {x2} {y2}) (layer F.Fab) (width 0.1))')
# Pin 1 at upper left when viewed from the top; silk pin-1 cue above the pad row.
lines.append('  (fp_circle (center -3.85 -5.0) (end -3.74 -5.0) (layer F.SilkS) (width 0.12))')
for x1,y1,x2,y2 in [(-4.15,-5.35,4.15,-5.35),(4.15,-5.35,4.15,5.35),(4.15,5.35,-4.15,5.35),(-4.15,5.35,-4.15,-5.35)]:
    lines.append(f'  (fp_line (start {x1} {y1}) (end {x2} {y2}) (layer F.CrtYd) (width 0.05))')
for n in range(1,39):
    x = -2.9 if n <= 19 else 2.9
    y = -4.5 + (n-1)*0.5 if n <= 19 else 4.5 - (n-20)*0.5
    lines.append(f'  (pad {n} smd rect (at {x:.2f} {y:.2f}) (size 1.5 0.3) (layers F.Cu F.Paste F.Mask))')
lines.append(')')
out.write_text('\n'.join(lines)+'\n')
s=out.read_text()
nums=[int(n) for n in re.findall(r'^  \(pad (\d+) smd',s,re.M)]
assert nums == list(range(1,39))
assert 'pad 1 smd rect (at -2.90 -4.50)' in s
assert 'pad 19 smd rect (at -2.90 4.50)' in s
assert 'pad 20 smd rect (at 2.90 4.50)' in s
assert 'pad 38 smd rect (at 2.90 -4.50)' in s
print(f'Generated {out} with 38 unique 0.5mm-pitch pads; TI land pattern 5.8mm row centers')

# The TI ADS8688A SBAS680 Section 6 pin table (NOT ADS8684A's NC pins).
# Pin 20 is spelt AIN2_GND in TI's table. The 38-pad map is the physical
# numbering, not a reassignment of analogue pairs for schematic neatness.
pin_names = ('SDI RST/PD DAISY REFSEL REFIO REFGND REFCAP AGND AVDD '
             'AUX_IN AUX_GND AIN_6P AIN_6GND AIN_7P AIN_7GND '
             'AIN_0P AIN_0GND AIN_1P AIN_1GND AIN2_GND '
             'AIN_2P AIN_3GND AIN_3P AIN_4GND AIN_4P '
             'AIN_5GND AIN_5P AGND AGND AVDD AGND AGND '
             'DGND DVDD ALARM SDO SCLK CS').split()
assert len(pin_names) == 38
symname = 'ADS8688AIDBTR_CANDIDATE'
sl = ['(kicad_symbol_lib (version 20211014) (generator "embedr-project-local")',
      f' (symbol "{symname}" (in_bom yes) (on_board yes)',
      '  (property "Reference" "U" (id 0) (at 0 27.94 0) (effects (font (size 1.27 1.27))))',
      f'  (property "Value" "{symname}" (id 1) (at 0 -27.94 0) (effects (font (size 1.27 1.27))))',
      f'  (property "Footprint" "AUX_Qualified:{name}" (id 2) (at 0 0 0) (effects (font (size 1.27 1.27)) hide))',
      '  (property "Datasheet" "https://www.ti.com/lit/ds/symlink/ads8688a.pdf" (id 3) (at 0 0 0) (effects (font (size 1.27 1.27)) hide))',
      '  (property "Description" "CANDIDATE NOT INSTALLED; TI SBAS680 section 6 and DBT0038A MPDS368A; no field protection qualified" (id 4) (at 0 0 0) (effects (font (size 1.27 1.27)) hide))',
      f'  (symbol "{symname}_0_1" (rectangle (start -12.7 25.4) (end 12.7 -25.4) (stroke (width 0.254) (type default)) (fill (type background))))',
      f'  (symbol "{symname}_1_1"']
for n, pname in enumerate(pin_names, 1):
    typ = ('power_in' if pname in ('AGND','AVDD','DGND','DVDD','REFGND') else
           'output' if pname in ('SDO','ALARM','REFCAP') else
           'bidirectional' if pname == 'REFIO' else 'input')
    x = -17.78 if n <= 19 else 17.78
    y = 22.86 - (n-1)*2.54 if n <= 19 else -22.86 + (n-20)*2.54
    angle = 0 if n <= 19 else 180
    sl.append(f'   (pin {typ} line (at {x:.2f} {y:.2f} {angle}) (length 5.08) '
              f'(name "{pname}" (effects (font (size 1 1)))) '
              f'(number "{n}" (effects (font (size 1 1)))))')
sl += ['  )', ' )', ')']
sym = Path(__file__).resolve().parent / (symname + '.kicad_sym')
sym.write_text('\n'.join(sl)+'\n')
assert len(re.findall(r'^   \(pin ', sym.read_text(), re.M)) == 38
print(f'Generated {sym} with ADS8688A 38-pin vendor table mapping; candidate only')
