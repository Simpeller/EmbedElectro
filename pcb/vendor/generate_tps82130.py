"""TPS82130SILR exact package symbol; TI SLVSCY5F Table 5-1.
SIL0008C 2.8x3mm MicroSiP, 8 terminals plus exposed ground pad 9.
MicroSiP integrates buck IC+inductor INSIDE a board-soldered package: not a plug-in module.
"""
from pathlib import Path
p=Path(__file__).parent
pins=[(1,'EN','input'),(2,'VIN','power_in'),(3,'GND','power_in'),
      (4,'VOUT','power_out'),(5,'VOUT','power_out'),(6,'FB','input'),
      (7,'PG','open_collector'),(8,'SS_TR','input'),(9,'EP','power_in')]
s='''(kicad_symbol_lib (version 20211014) (generator "embedr-project-local")
(symbol "TPS82130SILR" (in_bom yes) (on_board yes)
  (property "Reference" "U" (id 0) (at 0 12.7 0) (effects (font (size 1.27 1.27))))
  (property "Value" "TPS82130SILR" (id 1) (at 0 -12.7 0) (effects (font (size 1.27 1.27))))
  (property "Footprint" "Package_LGA:Texas_SIL0008C_MicroSiP-8-1EP_2.8x3mm_P0.65mm_EP1.1x1.9mm" (id 2) (at 0 0 0) (effects (font (size 1.27 1.27)) hide))
  (property "Datasheet" "https://www.ti.com/lit/ds/symlink/tps82130.pdf" (id 3) (at 0 0 0) (effects (font (size 1.27 1.27)) hide))
  (symbol "TPS82130SILR_0_1" (rectangle (start -8.89 10.16) (end 8.89 -10.16) (stroke (width 0.254) (type default)) (fill (type background))))
  (symbol "TPS82130SILR_1_1"
'''
for idx,(number,name,typ) in enumerate(pins):
    left=number in (1,2,3,8,9)
    x, rot = (-11.43,0) if left else (11.43,180)
    row = (1,2,3,8,9).index(number) if left else (4,5,6,7).index(number)
    y = 7.62 - row*3.81
    s+=f'   (pin {typ} line (at {x} {y:.2f} {rot}) (length 2.54) (name "{name}" (effects (font (size 1.27 1.27)))) (number "{number}" (effects (font (size 1.27 1.27)))))\n'
s+='  )\n )\n)\n'
(p/'TPS82130SILR.kicad_sym').write_text(s)
print('TPS82130 pin numbers',len(pins))
