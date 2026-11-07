"""Generate the three EXACT, project-private KiCad assets for the TTurb power circuit.
Primary geometry: Traco TMR6 datasheet 2026-04-15 p4; ADI 90-0397 land pattern
and 21-0664 package drawing; Toshiba TLP291(SE Rev2 p9 land pattern.
Run from any cwd: python3 pcb/components/tturb-supply/generate_assets.py.
This script does not write or touch pcb/main.zen or pcb/layout/.
"""
from pathlib import Path
root = Path(__file__).resolve().parent / 'assets'
root.mkdir(exist_ok=True)

def sym(name, ref, pins, url):
    props = [
        ('Reference',ref,'0 8.89'),('Value',name,'0 -8.89'),
        ('Footprint','', '0 0'),('Datasheet',url,'0 0'),
    ]
    text = ['(kicad_symbol_lib (version 20231120) (generator "embedr-project-private")',
            f' (symbol "{name}" (pin_names (offset 1.016)) (in_bom yes) (on_board yes)']
    for key,val,pos in props:
        text.append(f'  (property "{key}" "{val}" (at {pos} 0) (effects (font (size 1.27 1.27))'+(' (hide yes)' if key in ('Footprint','Datasheet') else '')+'))')
    text.append(f'  (symbol "{name}_0_1" (rectangle (start -7.62 7.62) (end 7.62 -7.62) (stroke (width 0.254) (type default)) (fill (type background))))')
    text.append(f'  (symbol "{name}_1_1"')
    for number,label,typ,side,at in pins:
        x,y = at
        rot=0 if side=='L' else 180
        text.append(f'   (pin {typ} line (at {x} {y} {rot}) (length 2.54) (name "{label}" (effects (font (size 1.0 1.0)))) (number "{number}" (effects (font (size 1.0 1.0)))))')
    text.append('  ) ) )\n')
    (root/f'{name}.kicad_sym').write_text('\n'.join(text))

# Pad 5/8 physically exist but are explicitly NC on the SINGLE-output TMR6-1215.
sym('TMR_6_1215','U',[(n,s,'passive',side,(x,y)) for n,s,side,x,y in [
    ('1','NEG_VIN','L',-10.16,5.08),('2','POS_VIN','L',-10.16,2.54),
    ('3','REMOTE','L',-10.16,0),('5','NC_5','L',-10.16,-2.54),
    ('6','POS_VOUT','R',10.16,5.08),('7','NEG_VOUT','R',10.16,2.54),
    ('8','NC_8','R',10.16,-2.54)]], 'https://www.tracopower.com/products/tmr6.pdf')
sym('MAX17608ATC_T','U',[(n,s,typ,side,(x,y)) for n,s,typ,side,x,y in [
    ('1','IN_1','power_in','L',-10.16,6.35),('2','IN_2','power_in','L',-10.16,3.81),
    ('3','OVLO','input','L',-10.16,1.27),('4','UVLO','input','L',-10.16,-1.27),
    ('5','EN','input','L',-10.16,-3.81),('6','CLMODE','input','L',-10.16,-6.35),
    ('7','GND','power_in','R',10.16,-6.35),('8','SETI','input','R',10.16,-3.81),
    ('9','FLAG','open_collector','R',10.16,-1.27),('10','UVOV','open_collector','R',10.16,1.27),
    ('11','OUT_11','power_out','R',10.16,3.81),('12','OUT_12','power_out','R',10.16,6.35),
    ('13','EP','power_in','R',10.16,-8.89)]],
    'https://www.analog.com/media/en/technical-documentation/data-sheets/MAX17608-MAX17610.pdf')
sym('TLP291_GB_TP_SE','U',[(n,s,typ,side,(x,y)) for n,s,typ,side,x,y in [
    ('1','ANODE','passive','L',-10.16,2.54),('2','CATHODE','passive','L',-10.16,-2.54),
    ('3','EMITTER','passive','R',10.16,-2.54),('4','COLLECTOR','passive','R',10.16,2.54)]],
    'https://toshiba.semicon-storage.com/us/semiconductor/product/isolators-solid-state-relays/detail.TLP291(SE.html')

foot='''(footprint "TMR_6_1215_SIP8" (version 20240108) (generator "embedr-project-private")
 (layer "F.Cu") (descr "Traco TMR 6-1215 single output, pin-4 absent; bottom-view pin grid from 2026-04-15 drawing")
 (attr through_hole)
 (fp_text reference "REF**" (at 8.89 -6.3) (layer "F.SilkS") (effects (font (size 1 1) (thickness 0.15))))
 (fp_text value "TMR_6_1215" (at 8.89 6.5) (layer "F.Fab") (effects (font (size 1 1) (thickness 0.15))))
 (fp_rect (start -2 -3.5) (end 19.8 5.6) (stroke (width 0.12) (type default)) (fill none) (layer "F.Fab"))
 (fp_rect (start -2.3 -3.8) (end 20.1 5.9) (stroke (width 0.05) (type default)) (fill none) (layer "F.CrtYd"))
 (fp_line (start -2.0 -3.5) (end -2.0 -2.4) (stroke (width 0.12) (type default)) (layer "F.SilkS"))
 (fp_line (start -2.0 1.0) (end -2.0 5.6) (stroke (width 0.12) (type default)) (layer "F.SilkS"))
 (fp_line (start -2.0 5.6) (end 19.8 5.6) (stroke (width 0.12) (type default)) (layer "F.SilkS"))
 (fp_line (start 19.8 -3.5) (end 19.8 5.6) (stroke (width 0.12) (type default)) (layer "F.SilkS"))
 (fp_circle (center -1 0) (end -0.65 0) (stroke (width 0.12) (type default)) (fill none) (layer "F.SilkS"))
'''
for i,x in [(1,0),(2,2.54),(3,5.08),(5,10.16),(6,12.70),(7,15.24),(8,17.78)]:
    foot+=f' (pad "{i}" thru_hole {"rect" if i==1 else "circle"} (at {x} 0) (size 1.55 1.55) (drill 0.85) (layers "*.Cu" "*.Mask"))\n'
foot+=')\n'
(root/'TMR_6_1215_SIP8.kicad_mod').write_text(foot)

# 90-0397: outer pad 0.65 x 0.30; 2.95 column CENTRE spacing; row pitch 0.50;
# EP 1.70 x 2.50; body 3.00 x 3.00; no thermal vias are added by a footprint.
foot='''(footprint "MAX17608_TD1233_1C" (version 20240108) (generator "embedr-project-private")
 (layer "F.Cu") (descr "MAX17608 TD1233+1C; ADI/Maxim land pattern 90-0397") (attr smd)
 (fp_text reference "REF**" (at 0 -2.6) (layer "F.SilkS") (effects (font (size 1 1) (thickness 0.15))))
 (fp_text value "MAX17608ATC+T" (at 0 2.6) (layer "F.Fab") (effects (font (size 1 1) (thickness 0.15))))
 (fp_rect (start -1.5 -1.5) (end 1.5 1.5) (stroke (width 0.1) (type default)) (fill none) (layer "F.Fab"))
 (fp_rect (start -2.05 -1.8) (end 2.05 1.8) (stroke (width 0.05) (type default)) (fill none) (layer "F.CrtYd"))
 (fp_circle (center -2.03 -1.8) (end -1.88 -1.8) (stroke (width 0.12) (type default)) (fill none) (layer "F.SilkS"))
'''
for n in range(1,13):
    x=(-1.475 if n<=6 else 1.475)
    y=(-1.25+(n-1)*0.5) if n<=6 else (1.25-(n-7)*0.5)
    foot+=f' (pad "{n}" smd roundrect (at {x:.3f} {y:.2f}) (size 0.65 0.30) (layers "F.Cu" "F.Paste" "F.Mask") (roundrect_rratio 0.15))\n'
foot+=' (pad "13" smd rect (at 0 0) (size 1.70 2.50) (layers "F.Cu" "F.Mask"))\n'
for x in (-0.43,0.43):
    for y in (-0.61,0.61):
        foot+=f' (pad "" smd rect (at {x} {y}) (size 0.72 1.08) (layers "F.Paste"))\n'
foot+=')\n'
(root/'MAX17608_TD1233_1C.kicad_mod').write_text(foot)

# Toshiba 11-3C1: columns centres 6.30 apart; rows 1.27 apart;
# recommended pads 0.8 x 1.2, four pads (pin 1 left upper).
foot='''(footprint "TLP291_11_3C1" (version 20240108) (generator "embedr-project-private")
 (layer "F.Cu") (descr "Toshiba TLP291(GB-TP,SE SO4, 11-3C1, official land pattern") (attr smd)
 (fp_text reference "REF**" (at 0 -2.2) (layer "F.SilkS") (effects (font (size 1 1) (thickness 0.15))))
 (fp_text value "TLP291" (at 0 2.2) (layer "F.Fab") (effects (font (size 1 1) (thickness 0.15))))
 (fp_rect (start -2.5 -1.3) (end 2.5 1.3) (stroke (width 0.1) (type default)) (fill none) (layer "F.Fab"))
 (fp_rect (start -3.8 -1.55) (end 3.8 1.55) (stroke (width 0.05) (type default)) (fill none) (layer "F.CrtYd"))
 (fp_circle (center -2.7 -1.25) (end -2.55 -1.25) (stroke (width 0.12) (type default)) (fill none) (layer "F.SilkS"))
'''
for n,x,y in [(1,-3.15,-0.635),(2,-3.15,0.635),(3,3.15,0.635),(4,3.15,-0.635)]:
    foot+=f' (pad "{n}" smd roundrect (at {x} {y}) (size 0.8 1.2) (layers "F.Cu" "F.Paste" "F.Mask") (roundrect_rratio 0.15))\n'
foot+=')\n'
(root/'TLP291_11_3C1.kicad_mod').write_text(foot)
print('wrote', *(p.name for p in root.iterdir()), sep='\n')
