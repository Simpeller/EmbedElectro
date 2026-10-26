"""Private KiCad SSR-command assets from manufacturer drawings.
RECOM REC3-RW(Z) rev 1/2024 pp. 1,2,6: 9-36V Z 4:1 variant,
/H4/A plastic DIP24 WITHOUT /CTRL (pinning identical to 2:1 variant);
Toshiba TLP291(SE rev 2.0 2019 pp. 1,9,14: SO4, GB grade;
Diodes BSS84 DS30149 rev 27 p1; AOS AO3401A rev 3.1 p1.
The SOT-23 land pattern is the exact project-installed onsemi SOT-23-9.0.3
with compatible G=1, S=2, D=3 pad numbering on both P-MOSFETs.
"""
from pathlib import Path
root = Path(__file__).parent

def symbol(name, ref, props, pins, width=10.16, height=10.16):
    def prop(k,v,n,y):
        return f'  (property "{k}" "{v}" (id {n}) (at 0 {y} 0) (effects (font (size 1.27 1.27))' + (' hide' if n>=2 else '') + '))\n'
    s=f'(kicad_symbol_lib (version 20211014) (generator "embedr-project-local")\n(symbol "{name}" (in_bom yes) (on_board yes)\n'
    for idx, (k,v) in enumerate([('Reference',ref),('Value',name),('Footprint',props.get('footprint','')),('Datasheet',props['datasheet'])]):
        s+=prop(k,v,idx, height+2.54 if idx==0 else -height-2.54 if idx==1 else 0)
    s+=f'  (symbol "{name}_0_1" (rectangle (start {-width} {height}) (end {width} {-height}) (stroke (width 0.254) (type default)) (fill (type background))))\n'
    s+=f'  (symbol "{name}_1_1"\n'
    for num, label, typ, side, y in pins:
        x,angle=(-width-2.54,0) if side=='L' else (width+2.54,180)
        s+=f'    (pin {typ} line (at {x} {y} {angle}) (length 2.54) (name "{label}" (effects (font (size 1.27 1.27)))) (number "{num}" (effects (font (size 1.27 1.27)))))\n'
    return s+'  )\n )\n)\n'

symbols=[
 ('REC3_2412SRWZ_H4_A','U',{'datasheet':'https://recom-power.com/pdf/Econoline/REC3-RW.pdf','footprint':'SSR_Isolation:REC3_2412SRW_H4_A'},[
  ('2','-VIN','power_in','L',7.62),('3','-VIN','power_in','L',5.08),('22','+VIN','power_in','L',2.54),('23','+VIN','power_in','L',0),
  ('9','NC9','passive','R',7.62),('11','NC11','passive','R',5.08),('14','+VOUT','power_out','R',2.54),('16','-VOUT','power_out','R',0)]),
 ('TLP291_GB_TP_SE','U',{'datasheet':'https://toshiba.semicon-storage.com/info/TLP291_datasheet_en_20190527.pdf?did=12884&prodName=TLP291','footprint':'SSR_Isolation:TLP291_SE_SO4'},[
  ('1','A','input','L',2.54),('2','K','input','L',-2.54),('4','C','open_collector','R',2.54),('3','E','passive','R',-2.54)]),
 ('PMOS_GSD_SOT23','Q',{'datasheet':'https://www.diodes.com/datasheet/download/BSS84.pdf','footprint':'Package_TO_SOT_SMD:SOT-23'},[
  ('1','G','input','L',0),('2','S','passive','R',2.54),('3','D','passive','R',-2.54)]),
 ('PMOS_GSD_SOT23_AO3401A','Q',{'datasheet':'https://www.aosmd.com/sites/default/files/res/datasheets/AO3401A.pdf','footprint':'Package_TO_SOT_SMD:SOT-23'},[
  ('1','G','input','L',0),('2','S','passive','R',2.54),('3','D','passive','R',-2.54)]),
]
for name,ref,props,pins in symbols:
    (root/(name+'.kicad_sym')).write_text(symbol(name,ref,props,pins))

p=root/'SSR_Isolation.pretty';p.mkdir(exist_ok=True)

def rect(layer,x1,y1,x2,y2,w):
    return f'  (fp_rect (start {x1} {y1}) (end {x2} {y2}) (stroke (width {w}) (type default)) (fill none) (layer "{layer}"))\n'

def hdr(name,ref='REF**'):
    return f'(footprint "{name}" (version 20240108) (generator "embedr-project-local") (layer "F.Cu")\n  (property "Reference" "{ref}" (at 0 -12.5 0) (layer "F.SilkS") (effects (font (size 1 1) (thickness 0.15))))\n  (property "Value" "{name}" (at 0 12.5 0) (layer "F.Fab") (effects (font (size 1 1) (thickness 0.15))))\n'
# Drawing top view: x=0 is the ABSENT optional pin 1, pins 2/3 at 2.54/5.08;
# row separation 15.24, top 23/22 and bottom 2/3 etc. NC9/11 physically exist.
name='REC3_2412SRW_H4_A'
s=hdr(name);s+='  (descr "RECOM REC3-2412SRW/H4/A DIP24 plastic /A pinning NO CTRL; rev 1/2024 p6; 31.8x20.3x10.2mm")\n  (attr through_hole)\n'
s+=rect('F.Fab',-3.2,-10.15,28.6,10.15,0.1)
s+=rect('F.CrtYd',-3.5,-10.45,28.9,10.45,0.05)
s+=f'  (fp_text user "ISO" (at 13 0 0) (layer "F.SilkS") (effects (font (size 1.25 1.25) (thickness 0.18))))\n'
for n,x,y in [(2,2.54,7.62),(3,5.08,7.62),(9,20.32,7.62),(11,25.4,7.62),
              (23,2.54,-7.62),(22,5.08,-7.62),(16,20.32,-7.62),(14,25.4,-7.62)]:
    shape='rect' if n==2 else 'circle'
    s+=f'  (pad "{n}" thru_hole {shape} (at {x} {y}) (size 1.7 1.7) (drill 1.0) (layers "*.Cu" "*.Mask"))\n'
(p/(name+'.kicad_mod')).write_text(s+')\n')
# Top view: pin1 bottom left, pin2 bottom right, pin4 top left,
# pin3 top right, 1.27-mm column spacing and 6.3-mm row spacing.
name='TLP291_SE_SO4';s=hdr(name)
s+='  (descr "Toshiba TLP291(SE SO4 11-3C1; exact land pattern 0.8x1.2, centers 1.27x6.3mm (2019 rev2 p9)")\n  (attr smd)\n'
s+=rect('F.Fab',-1.3,-2.275,1.3,2.275,0.1)+rect('F.CrtYd',-1.65,-3.85,1.65,3.85,0.05)
s+='  (fp_circle (center -1.6 2.3) (end -1.48 2.3) (stroke (width 0.15) (type default)) (fill solid) (layer "F.SilkS"))\n'
for n,x,y in [(1,-0.635,3.15),(2,0.635,3.15),(3,0.635,-3.15),(4,-0.635,-3.15)]:
    s+=f'  (pad "{n}" smd roundrect (at {x} {y}) (size 0.8 1.2) (layers "F.Cu" "F.Paste" "F.Mask") (roundrect_rratio 0.125))\n'
(p/(name+'.kicad_mod')).write_text(s+')\n')
print('authored four symbol libraries and two exact vendor footprints')
