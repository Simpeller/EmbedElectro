"""Project-local symbols and exact Littelfuse 0451003.MRL land pattern.
Data: Phoenix 1715721 drawing, Littelfuse 451/453 datasheet,
Diodes Inc B560C-13-F datasheet. Only two-pin schematic symbols are
synthesized; Phoenix and SMC footprints are copied from KiCad libraries.
"""
from pathlib import Path
root = Path(__file__).parent
assets = [
    ("FIELD_24V", "J", "1715721", "Phoenix Contact", "TerminalBlock_Phoenix:TerminalBlock_Phoenix_MKDS-1,5-2-5.08_1x02_P5.08mm_Horizontal", "https://www.phoenixcontact.com/en-us/products/printed-circuit-board-terminal-mkds-15-2-508-1715721", ["VIN+", "VIN-"]),
    ("FUSE_24V", "F", "0451003.MRL", "Littelfuse", "Fuse:Fuse_451_Nano2_2410", "https://www.littelfuse.com/assetdocs/fuse-451-and-453-datasheet?assetguid=533cd5cc-956c-4243-867f-6ab5a62f6ba1", ["IN", "OUT"]),
    ("DIODE_REVERSE", "D", "B560C-13-F", "Diodes Incorporated", "Diode_SMD:D_SMC", "https://www.diodes.com/datasheet/download/B560C.pdf", ["K", "A"]),
]
s = '(kicad_symbol_lib (version 20211014) (generator "embedr-project-local")\n'
for name, ref, mpn, maker, footprint, ds, pins in assets:
    s += f''' (symbol "{name}" (in_bom yes) (on_board yes)
    (property "Reference" "{ref}" (id 0) (at 0 5.08 0) (effects (font (size 1.27 1.27))))
    (property "Value" "{mpn}" (id 1) (at 0 -5.08 0) (effects (font (size 1.27 1.27))))
    (property "Footprint" "{footprint}" (id 2) (at 0 0 0) (effects (font (size 1.27 1.27)) hide))
    (property "Datasheet" "{ds}" (id 3) (at 0 0 0) (effects (font (size 1.27 1.27)) hide))
    (symbol "{name}_0_1" (rectangle (start -3.81 2.54) (end 3.81 -2.54) (stroke (width 0.254) (type default)) (fill (type background))))
    (symbol "{name}_1_1"
'''
    for i, label in enumerate(pins):
        # Diode KiCad footprint D_SMC: 1=K, 2=A; other symbols: 1=IN, 2=OUT.
        x, rot = (-6.35, 0) if i == 0 else (6.35, 180)
        s += f'      (pin passive line (at {x} 0 {rot}) (length 2.54) (name "{label}" (effects (font (size 1.27 1.27)))) (number "{i+1}" (effects (font (size 1.27 1.27)))))\n'
    s += '    )\n )\n'
s += ')\n'
(root/'FieldParts.kicad_sym').write_text(s)
# Littelfuse 451/453 recommended pad layout: overall 6.86 mm, 1.96 mm gap,
# 2.95 mm pad height, body nominal 6.10 x 2.69 mm. Pad centres +/-2.205 mm.
f = '''(footprint "Fuse_451_Nano2_2410" (version 20240108) (generator pcbnew)
 (layer "F.Cu") (descr "Littelfuse 451 Nano2 0451003.MRL; 451/453 datasheet recommended pad layout")
 (attr smd)
 (fp_text reference "REF**" (at 0 -2.5) (layer "F.SilkS") (effects (font (size 1 1) (thickness 0.15))))
 (fp_text value "0451003.MRL" (at 0 2.5) (layer "F.Fab") (effects (font (size 1 1) (thickness 0.15))))
 (fp_rect (start -3.05 -1.345) (end 3.05 1.345) (stroke (width 0.1) (type default)) (fill none) (layer "F.Fab"))
 (fp_rect (start -3.55 -1.8) (end 3.55 1.8) (stroke (width 0.05) (type default)) (fill none) (layer "F.CrtYd"))
 (pad "1" smd rect (at -2.205 0) (size 2.45 2.95) (layers "F.Cu" "F.Paste" "F.Mask"))
 (pad "2" smd rect (at 2.205 0) (size 2.45 2.95) (layers "F.Cu" "F.Paste" "F.Mask"))
)\n'''
p = root/'Fuse.pretty'
p.mkdir(exist_ok=True)
(p/'Fuse_451_Nano2_2410.kicad_mod').write_text(f)
print('generated 3 field symbols and 451 Nano2 land pattern')
