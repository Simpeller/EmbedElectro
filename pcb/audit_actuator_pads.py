"""Read-only actuator pad audit of a KiCad inspection.json exported by inspectPcbBoard.

Usage: python3 pcb/audit_actuator_pads.py <inspection.json>
This verifies assigned pad nets, NOT routing, footprint qualification or safety.
"""
import json
import sys
from collections import defaultdict

if len(sys.argv) != 2:
    raise SystemExit('usage: python3 pcb/audit_actuator_pads.py <inspection.json>')
board = json.load(open(sys.argv[1]))
parts = {f['ref']: f for f in board['footprints']}
errors = []
for i in range(1, 4):
    p = 'PUMP_%d_' % i
    driver = 'U%d' % (19 + 3*i)
    protection = 'U%d' % (17 + 3*i)
    # Ref numbers changed after the four photodiode terminals became one J13.
    field = 'J%d' % (16 + 2*i)
    supply = 'J%d' % (17 + 2*i)
    def pads(ref):
        if ref not in parts:
            errors.append('missing part ' + ref)
            return {}
        return {pad['number']:pad['net'] for pad in parts[ref]['pads'] if pad['number']}
    dp = pads(driver)
    fp = pads(field)
    sp = pads(supply)
    pp = pads(protection)
    for pin, net in {'5':p+'VIN_6_TO_12V', '10':p+'U', '14':p+'V',
                     '18':p+'W','21':p+'LSS','22':p+'SP_KELVIN',
                     '23':p+'SN_KELVIN','24':p+'DRVOFF',
                     '27':p+'SPEED_PWM','29':p+'CFG_SDA',
                     '30':p+'CFG_SCL','35':p+'FAULT_N'}.items():
        if dp.get(pin) != net:
            errors.append('%s pad %s expected %s, got %s' %(driver,pin,net,dp.get(pin)))
    for pin, net in {'1':p+'U','2':p+'V','3':p+'W'}.items():
        if fp.get(pin) != net:
            errors.append('%s pad %s: %s != %s'%(field,pin,fp.get(pin),net))
    if sp.get('1') != p+'INPUT_RAW' or sp.get('2') != 'GND':
        errors.append('%s input pad mapping: %r' %(supply,sp))
    if pp.get('1') != p+'INPUT_RAW' or pp.get('10') != p+'BR_GATE':
        errors.append('%s protection pad mapping: %r' %(protection,pp))
    phase_fets = defaultdict(list)
    for ref, f in parts.items():
        if not (ref.startswith('Q') and f['value'] == 'PSMN4R1-60YL'):
            continue
        nets = {x['net'] for x in f['pads'] if x['number'] in ('1','5')}
        for phase in 'UVW':
            if p+phase in nets:
                phase_fets[phase].append(ref)
    for phase in 'UVW':
        if len(phase_fets[phase]) != 2:
            errors.append('%s%s: expected high and low MOSFET, found %s'%(p,phase,phase_fets[phase]))
    allrefs = [driver,protection,field,supply]+sum(phase_fets.values(),[])
    out = [r for r in allrefs if r in parts and not (38 < parts[r]['position']['x'] < 258 and 19.5 < parts[r]['position']['y'] < 159.5)]
    print('Pump %d: IC=%s, protector=%s, phases=%s, outputs=%s, input=%s; %d key footprints off-board: %s' %
          (i,driver,protection,dict(phase_fets),field,supply,len(out),','.join(out)))
servo = {r:{x['number']:x['net'] for x in parts[r]['pads'] if x['number']}
         for r in ('U31','J27','J28') if r in parts}
for ref, pin, net in [('J28','1','SERVO_INPUT_12V'),('J28','2','GND'),
                      ('J27','1','SERVO_PROTECTED_12V'),('J27','2','GND'),
                      ('J27','3','SERVO_PWM_FIELD')]:
    if servo.get(ref,{}).get(pin) != net:
        errors.append('%s:%s expected %s got %s'%(ref,pin,net,servo.get(ref,{}).get(pin)))
print('Servo: eFuse U31; supply J28 -> output J27; mapped pads:',servo)
print('AUDIT:', 'FAIL: '+'; '.join(errors) if errors else 'PASS (pad net assignments only; no routed-copper proof)')
if errors:
    raise SystemExit(1)
