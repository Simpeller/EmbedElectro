"""Project-local symbols: pin-number evidence in docs/sw-eac-optics.md.
Physical land patterns: KiCad official kicad-footprints; compare to OEM package outline.
"""
from pathlib import Path
OUT = Path(__file__).parent

def symbol(name, ref, mpn, library, footprint, datasheet, pins):
    lines = ['(kicad_symbol_lib (version 20211014) (generator "embedr-project-local")',
             f' (symbol "{name}" (in_bom yes) (on_board yes)']
    for i, (key, value, y) in enumerate([('Reference',ref,8),('Value',mpn,-8),('Footprint',library+':'+footprint,0),('Datasheet',datasheet,0)]):
        lines.append(f'  (property "{key}" "{value}" (id {i}) (at 0 {y} 0) (effects (font (size 1.27 1.27)){" hide" if i>=2 else ""}))')
    extent=max(5.08,(len(pins)-1)*1.27+2.54)
    lines.append(f'  (symbol "{name}_0_1" (rectangle (start -5.08 {extent}) (end 5.08 {-extent}) (stroke (width 0.254) (type default)) (fill (type background))))')
    lines.append(f'  (symbol "{name}_1_1"')
    for idx,(number,label) in enumerate(pins):
        y=(len(pins)-1)*1.27-idx*2.54
        pin_type = 'no_connect' if label == 'NC' else 'passive'
        lines.append(f'   (pin {pin_type} line (at -10.16 {y:.2f} 0) (length 5.08) (name "{label}" (effects (font (size 1 1)))) (number "{number}" (effects (font (size 1 1)))))')
    lines += ['  )', ' )', ')']
    (OUT/(name+'.kicad_sym')).write_text('\n'.join(lines)+'\n')

symbol('AL8862SP-13','U','AL8862SP-13','Package_SO','SOIC-8-1EP_3.9x4.9mm_P1.27mm_EP2.41x3.3mm','https://www.diodes.com/datasheet/download/AL8862.pdf',
       [('1','SET'),('2','GND2'),('3','NC'),('4','VIN'),('5','SW5'),('6','SW6'),('7','GND7'),('8','CTRL'),('9','EP')])
symbol('OPA320AIDBVR','U','OPA320AIDBVR','Package_TO_SOT_SMD','SOT-23-5','https://www.ti.com/lit/ds/symlink/opa320.pdf',
       [('1','OUT'),('2','V-'),('3','+IN'),('4','-IN'),('5','V+')])
symbol('SRN6045TA-680M','L','SRN6045TA-680M','Inductor_SMD','L_Bourns_SRN6045TA','https://www.bourns.com/docs/Product-Datasheets/SRN6045TA.pdf',[('1','A'),('2','B')])
symbol('B160-13-F','D','B160-13-F','Diode_SMD','D_SMA','https://www.diodes.com/assets/Datasheets/B120_B-B160_B.pdf',[('1','K'),('2','A')])
symbol('SPECTRAL_QWIIC','J','BM04B-SRSS-TB(LF)(SN)','Connector_JST','JST_SH_BM04B-SRSS-TB_1x04-1MP_P1.00mm_Vertical','https://www.jst-mfg.com/product/detail_e.php?series=231',
       [('1','GND'),('2','V+'),('3','SDA'),('4','SCL'),('MP','SHIELD')])
for name, pins in [('LED_EMITTER_2P',['LED+','LED-']),('PHOTODIODE_2P',['K','A']),('SPECTRAL_INT_2P',['INT','GND'])]:
    symbol(name,'J','1715721','TerminalBlock_Phoenix','TerminalBlock_Phoenix_MKDS-1,5-2-5.08_1x02_P5.08mm_Horizontal','https://www.phoenixcontact.com/en-us/products/printed-circuit-board-terminal-mkds-15-2-508-1715721',[(str(i+1),pin) for i,pin in enumerate(pins)])
