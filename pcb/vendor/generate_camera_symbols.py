"""Project-local symbol authoring from Raspberry Pi 22-pin CSI and TI TPS2553 pin tables.
Source: https://www.raspberrypi.com/documentation/accessories/camera.html
        https://www.ti.com/lit/ds/symlink/tps2553.pdf
Footprint: Raspberry Pi official CM4IO-KiCAD.zip/Hirose_FH12-22S-0.5SH...kicad_mod.
"""
from pathlib import Path
head = '(kicad_symbol_lib (version 20211014) (generator "embedr-project-local")\n'
props = lambda ref,val,fp,ds: '\n'.join(f'  (property "{name}" "{value}" (id {i}) (at 0 {pos} 0) (effects (font (size 1.27 1.27)){" hide" if i>=2 else ""}))' for i,(name,value,pos) in enumerate([('Reference',ref,9),('Value',val,-9),('Footprint',fp,0),('Datasheet',ds,0)]))
def sym(name,ref,val,fp,ds,pins):
 out=head+f' (symbol "{name}" (in_bom yes) (on_board yes)\n'+props(ref,val,fp,ds)+'\n'
 yspan = (len(pins)-1)*1.27+3.81
 out+=f'  (symbol "{name}_0_1" (rectangle (start -5.08 {yspan}) (end 5.08 {-yspan}) (stroke (width 0.254) (type default)) (fill (type background))))\n'
 out+=f'  (symbol "{name}_1_1"\n'
 for idx,(num,pin) in enumerate(pins):
  y=(len(pins)-1)*1.27-idx*2.54
  out+=f'   (pin passive line (at -10.16 {y:.2f} 0) (length 5.08) (name "{pin}" (effects (font (size 1 1)))) (number "{num}" (effects (font (size 1 1)))))\n'
 out+='  )\n )\n)\n'
 Path('pcb/vendor/'+name+'.kicad_sym').write_text(out)
csi=['GND1','D0_N','D0_P','GND4','D1_N','D1_P','GND7','CLK_N','CLK_P','GND10','D2_N','D2_P','GND13','D3_N','D3_P','GND16','IO0','IO1','GND19','SCL','SDA','V3V3','MP']
sym('CM4_CAMERA_FPC22','J','FH12-22S-0.5SH(55)','CM4IO:Hirose_FH12-22S-0.5SH_1x22-1MP_P0.50mm_Horizontal','https://www.hirose.com/en/product/series/FH12',[(str(i),s) for i,s in enumerate(csi[:22],1)]+[('MP','SHIELD')])
sym('TPS2553DBVR','U','TPS2553DBVR','Package_TO_SOT_SMD:SOT-23-6','https://www.ti.com/lit/ds/symlink/tps2553.pdf',[(str(i),s) for i,s in enumerate(['IN','GND','EN','FAULT','ILIM','OUT'],1)])
