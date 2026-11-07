"""Project-local KiCad symbol for ADM2587EBRWZ (ADI Rev H, Table 10).
Standard KiCad SOIC-20W footprint uses ADI RW-20 drawing referenced in its descr.
Not a footprint geometry generator; keep F.Silkscreen/land pattern in synced asset.
"""
from pathlib import Path
pins = [(1,'GND1','power_in'),(2,'VCC','power_in'),(3,'GND1','power_in'),
        (4,'RxD','output'),(5,'RE','input'),(6,'DE','input'),(7,'TxD','input'),
        (8,'VCC','power_in'),(9,'GND1','power_in'),(10,'GND1','power_in'),
        (11,'GND2','power_in'),(12,'VISOOUT','power_out'),(13,'Y','output'),
        (14,'GND2','power_in'),(15,'Z','output'),(16,'GND2','power_in'),
        (17,'B','input'),(18,'A','input'),(19,'VISOIN','power_in'),
        (20,'GND2','power_in')]
assert [n for n,_,_ in pins] == list(range(1,21))
lines = ['(kicad_symbol_lib (version 20211014) (generator "embedr-project-local")',
 '  (symbol "ADM2587EBRWZ" (in_bom yes) (on_board yes)',
 '    (property "Reference" "U" (id 0) (at 0 23 0) (effects (font (size 1.27 1.27))))',
 '    (property "Value" "ADM2587EBRWZ" (id 1) (at 0 -23 0) (effects (font (size 1.27 1.27))))',
 '    (property "Footprint" "Package_SO:SOIC-20W_7.5x12.8mm_P1.27mm" (id 2) (at 0 0 0) (effects (font (size 1.27 1.27)) hide))',
 '    (property "Datasheet" "https://www.analog.com/media/en/technical-documentation/data-sheets/adm2582e-2587e.pdf" (id 3) (at 0 0 0) (effects (font (size 1.27 1.27)) hide))',
 '    (symbol "ADM2587EBRWZ_0_1" (rectangle (start -10.16 19.05) (end 10.16 -19.05) (stroke (width 0.254) (type default)) (fill (type background))))',
 '    (symbol "ADM2587EBRWZ_1_1"']
for n, name, typ in pins:
    left=n<=10
    x=-12.7 if left else 12.7
    y=16.51-(n-1 if left else 20-n)*3.556
    lines.append(f'      (pin {typ} line (at {x} {y:.3f} {0 if left else 180}) (length 2.54) (name "{name}" (effects (font (size 1.27 1.27)))) (number "{n}" (effects (font (size 1.27 1.27)))))')
lines += ['    )','  )',')']
Path(__file__).with_name('ADM2587EBRWZ.kicad_sym').write_text('\n'.join(lines)+'\n')
