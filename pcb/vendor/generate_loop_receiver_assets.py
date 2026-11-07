"""Project-local exact assets; source: TI AMC3302 SBAS938A pin table, TI DWE0016A 4223098/A,
TI TLV6001 SLOS900D DBV pin table, E-Switch EG2201 P040070 Rev D drawing.
Run from project root: python3 pcb/vendor/generate_loop_receiver_assets.py. No KiCad board mutation.
"""
from pathlib import Path
v = Path(__file__).resolve().parent

def sym(name, pins, footprint, datasheet, description):
    props = [("Reference", "SW" if name == "EG2201" else "U", 10.16),
             ("Value", name, -10.16), ("Footprint", footprint, 0),
             ("Datasheet", datasheet, 0), ("Description", description, 0)]
    out = ['(kicad_symbol_lib (version 20211014) (generator "embedr-project-local")',
           f' (symbol "{name}" (in_bom yes) (on_board yes)']
    for i, (k, val, y) in enumerate(props):
        out.append(f'  (property "{k}" "{val}" (id {i}) (at 0 {y} 0) (effects (font (size 1.27 1.27)){" hide" if i > 1 else ""}))')
    out.append(f'  (symbol "{name}_0_1" (rectangle (start -5.08 8.89) (end 5.08 -8.89) (stroke (width 0.254) (type default)) (fill (type background))))')
    out.append(f'  (symbol "{name}_1_1"')
    for i, (num, label, typ) in enumerate(pins):
        left = i < (len(pins) + 1) // 2
        col = i if left else (i - (len(pins)+1)//2)
        x, angle = (-10.16, 0) if left else (10.16, 180)
        y = 7.62 - 2.54 * col
        out.append(f'   (pin {typ} line (at {x} {y} {angle}) (length 5.08) (name "{label}" (effects (font (size 1 1)))) (number "{num}" (effects (font (size 1 1)))))')
    out += ['  )', ' )', ')']
    (v / (name + '.kicad_sym')).write_text('\n'.join(out) + '\n')

sym('AMC3302DWER', [
    (1,'DCDC_OUT','power_out'), (2,'DCDC_HGND','power_in'),
    (3,'HLDO_IN','power_in'), (4,'NC','no_connect'),
    (5,'HLDO_OUT','power_out'), (6,'INP','input'),
    (7,'INN','input'), (8,'HGND','power_in'),
    (9,'GND','power_in'), (10,'OUTN','output'),
    (11,'OUTP','output'), (12,'VDD','power_in'),
    (13,'LDO_OUT','power_out'), (14,'DIAG','open_collector'),
    (15,'DCDC_GND','power_in'), (16,'DCDC_IN','power_in'),
], 'LoopReceiver:TI_DWE0016A', 'https://www.ti.com/lit/ds/symlink/amc3302.pdf',
    'AMC3302DWER 16-pin DWE isolated 50mV amplifier with integrated DC/DC')
sym('TLV6001IDBVR', [
    (1,'OUT','output'), (2,'V-','power_in'),
    (3,'+IN','input'), (4,'-IN','input'), (5,'V+','power_in'),
], 'Package_TO_SOT_SMD:SOT-23-5', 'https://www.ti.com/lit/ds/symlink/tlv6001.pdf',
    'TLV6001IDBVR, non-R pinout, DBV five-lead opamp')
sym('EG2201', [
    (1,'A_ON','passive'), (2,'A_COM','passive'), (3,'A_OTHER','passive'),
    (4,'B_ON','passive'), (5,'B_COM','passive'), (6,'B_OTHER','passive'),
], 'LoopReceiver:EG2201', 'https://configured-product-images.s3.amazonaws.com/2D/specs/EG2201.pdf',
    'EG2201 non-shorting DPDT 0.3A 30V switch; each pole connects COM to ON or OTHER')
sym('MRA4007T3G', [
    (1,'K','passive'), (2,'A','passive'),
], 'Diode_SMD:D_SMA', 'https://www.onsemi.com/download/data-sheet/pdf/mra4003t3-d.pdf',
    'MRA4007T3G silicon rectifier, SMA, 1A, 1000V, cathode band pad 1')

pretty = v / 'LoopReceiver.pretty'
pretty.mkdir(exist_ok=True)
lines = ['(footprint "TI_DWE0016A" (version 20240108) (generator "embedr-project-local")',
         ' (layer "F.Cu")',
         ' (descr "TI DWE0016A 4223098/A: 16 1.65x0.60mm pads 1.27mm pitch row span 9.75mm; body 7.4..7.6 by 10.1..10.5mm")',
         ' (property "Reference" "REF**" (at 0 -6.7 0) (layer "F.SilkS") (effects (font (size 1 1) (thickness 0.15))))',
         ' (property "Value" "TI_DWE0016A" (at 0 6.7 0) (layer "F.Fab") (effects (font (size 1 1) (thickness 0.15))))',
         ' (attr smd)',
         ' (fp_rect (start -3.75 -5.15) (end 3.75 5.15) (stroke (width 0.12) (type default)) (fill none) (layer "F.Fab"))',
         ' (fp_rect (start -6.15 -5.70) (end 6.15 5.70) (stroke (width 0.05) (type default)) (fill none) (layer "F.CrtYd"))',
         ' (fp_circle (center -4.85 -5.55) (end -4.60 -5.55) (stroke (width 0.16) (type default)) (fill none) (layer "F.SilkS"))']
for n in range(1, 17):
    x = -4.875 if n <= 8 else 4.875
    y = round(-4.445 + (n-1)*1.27, 3) if n <= 8 else round(4.445 - (n-9)*1.27, 3)
    lines.append(f' (pad "{n}" smd rect (at {x} {y}) (size 1.65 0.6) (layers "F.Cu" "F.Paste" "F.Mask"))')
lines += [')']
(pretty / 'TI_DWE0016A.kicad_mod').write_text('\n'.join(lines)+'\n')

lines = ['(footprint "EG2201" (version 20240108) (generator "embedr-project-local")',
         ' (layer "F.Cu")',
         ' (descr "E-Switch EG2201 P040070 rev D: 16x6.5mm body; 6x0.7mm leads on x=-4/0/4 y=+-1.25; four 1.5mm NPTH at x=+-7.5 y=+-3")',
         ' (property "Reference" "REF**" (at 0 -5.0 0) (layer "F.SilkS") (effects (font (size 1 1) (thickness 0.15))))',
         ' (property "Value" "EG2201" (at 0 5.0 0) (layer "F.Fab") (effects (font (size 1 1) (thickness 0.15))))',
         ' (attr through_hole)',
         ' (fp_rect (start -8 -3.25) (end 8 3.25) (stroke (width 0.1) (type default)) (fill none) (layer "F.Fab"))',
         ' (fp_rect (start -8.7 -3.95) (end 8.7 3.95) (stroke (width 0.05) (type default)) (fill none) (layer "F.CrtYd"))']
for n in range(1,7):
    x = (-4,0,4)[(n-1)%3]
    y = -1.25 if n <=3 else 1.25
    lines.append(f' (pad "{n}" thru_hole circle (at {x} {y}) (size 1.4 1.4) (drill 0.7) (layers "*.Cu" "*.Mask"))')
for x in (-7.5,7.5):
    for y in (-3,3):
        lines.append(f' (pad "" np_thru_hole circle (at {x} {y}) (size 1.5 1.5) (drill 1.5) (layers "*.Cu" "*.Mask"))')
lines += [')']
(pretty / 'EG2201.kicad_mod').write_text('\n'.join(lines)+'\n')
