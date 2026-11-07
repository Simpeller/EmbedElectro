"""Generate KiCad 20211014 project-local symbols from manufacturer pin tables.
TMUX1574 Rev C PW top view; JST eGH BM06B-GHS-TBT numbering.
"""
from pathlib import Path
out = Path(__file__).with_name('UpdateParts.kicad_sym')

def make(name, ref, value, footprint, url, pins):
    header = f'''  (symbol "{name}" (in_bom yes) (on_board yes)
    (property "Reference" "{ref}" (id 0) (at 0 13.97 0) (effects (font (size 1.27 1.27))))
    (property "Value" "{value}" (id 1) (at 0 -13.97 0) (effects (font (size 1.27 1.27))))
    (property "Footprint" "{footprint}" (id 2) (at 0 0 0) (effects (font (size 1.27 1.27)) hide))
    (property "Datasheet" "{url}" (id 3) (at 0 0 0) (effects (font (size 1.27 1.27)) hide))
    (symbol "{name}_0_1" (rectangle (start -7.62 11.43) (end 7.62 -11.43) (stroke (width 0.254) (type default)) (fill (type background))))
    (symbol "{name}_1_1"
'''
    lines=[]
    for idx,(number,pin,kind) in enumerate(pins):
        left = idx%2 == 0
        y = 8.89 - (idx//2)*2.54
        x,rot = (-10.16,0) if left else (10.16,180)
        lines.append(f'      (pin {kind} line (at {x} {y:g} {rot}) (length 2.54) (name "{pin}" (effects (font (size 1.27 1.27)))) (number "{number}" (effects (font (size 1.27 1.27)))))')
    return header+'\n'.join(lines)+'\n    )\n  )\n'

mux = [(1,'SEL','input'),(2,'S1A','bidirectional'),(3,'S1B','bidirectional'),(4,'D1','bidirectional'),(5,'S2A','bidirectional'),(6,'S2B','bidirectional'),(7,'D2','bidirectional'),(8,'GND','power_in'),(9,'D3','bidirectional'),(10,'S3B','bidirectional'),(11,'S3A','bidirectional'),(12,'D4','bidirectional'),(13,'S4B','bidirectional'),(14,'S4A','bidirectional'),(15,'EN_N','input'),(16,'VDD','power_in')]
con = [(str(i),f'C{i}','passive') for i in range(1,7)] + [('MP','MP','passive')]
text='(kicad_symbol_lib (version 20211014) (generator "embedr-update-local")\n'
text+=make('TMUX1574PWR','U','TMUX1574PWR','UpdateParts:TSSOP-16_4.4x5mm_P0.65mm','https://www.ti.com/lit/ds/symlink/tmux1574.pdf',mux)
text+=make('BM06B_GHS_TBT','J','BM06B-GHS-TBT(LF)(SN)','UpdateParts:JST_GH_BM06B-GHS-TBT_1x06-1MP_P1.25mm_Vertical','https://www.jst-mfg.com/product/pdf/eng/eGH.pdf',con)
text+=')\n'
out.write_text(text)
