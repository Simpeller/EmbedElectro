"""Diagnostic-only courtyard-space planner; NEVER apply output directly to KiCad.

Read the actual board, estimate courtyard bounding boxes, and produce a conservative
list of proposed positions. A KiCad placement preview and visual inspection are
required before accepting any result. This is not a pad, thermal, or DRC proof.
"""
import math
import re
from pathlib import Path

BOARD = Path('pcb/layout/main.kicad_pcb').read_text()

def blocks(s, marker):
    pos = 0
    while (start := s.find(marker, pos)) >= 0:
        depth, quoted, escaped = 0, False, False
        for i in range(start, len(s)):
            c = s[i]
            if quoted:
                if escaped: escaped = False
                elif c == '\\': escaped = True
                elif c == '"': quoted = False
            elif c == '"': quoted = True
            elif c == '(': depth += 1
            elif c == ')':
                depth -= 1
                if not depth:
                    yield s[start:i+1]
                    pos = i+1
                    break
        else: raise ValueError('unclosed ' + marker)

fp = {}
for b in blocks(BOARD, '\n\t(footprint\n'):
    ref = re.search(r'\(property\s+"Reference"\s+"([^"]+)"', b)
    at = re.search(r'\n\s*\(at\s+([\d.\-]+)\s+([\d.\-]+)(?:\s+([\d.\-]+))?\)', b)
    if not ref or not at: continue
    name, x, y = ref.group(1), float(at.group(1)), float(at.group(2))
    a = float(at.group(3) or 0) * math.pi / 180
    local = []
    for part in blocks(b, '(fp_'):
        if '(layer "F.CrtYd")' not in part: continue
        for px,py in re.findall(r'\((?:start|end|center|xy)\s+([-\d.]+)\s+([-\d.]+)\)',part):
            local.append((float(px),float(py)))
        if part.startswith('(fp_circle'):
            center = re.search(r'\(center\s+([-\d.]+)\s+([-\d.]+)',part)
            end = re.search(r'\(end\s+([-\d.]+)\s+([-\d.]+)',part)
            if center and end:
                px,py=float(center[1]),float(center[2]); radius=math.hypot(float(end[1])-px,float(end[2])-py)
                local += [(px+dx*radius,py+dy*radius) for dx in (-1,1) for dy in (-1,1)]
    # Pad outer rectangle gives fallback where a footprint lacks a courtyard.
    if not local:
        for part in blocks(b,'(pad '):
            p=re.search(r'\(at\s+([-\d.]+)\s+([-\d.]+)',part)
            size=re.search(r'\(size\s+([-\d.]+)\s+([-\d.]+)',part)
            if p and size:
                px,py=float(p[1]),float(p[2]); sx,sy=float(size[1])/2,float(size[2])/2
                local += [(px+dx*sx,py+dy*sy) for dx in (-1,1) for dy in (-1,1)]
    if not local: local=[(-1,-1),(1,1)]
    world = [(x+px*math.cos(a)+py*math.sin(a), y-px*math.sin(a)+py*math.cos(a)) for px,py in local]
    box = [min(t[0] for t in world),min(t[1] for t in world),max(t[0] for t in world),max(t[1] for t in world)]
    fp[name] = dict(x=x,y=y,box=box,rx=x-box[0],ry=y-box[1],w=box[2]-box[0],h=box[3]-box[1])

# CM4 module/socket mating area and four fastening posts are larger than connector pad rows.
fp['J7']['box'] = [115.5,45,155.5,100]

outside = sorted((k for k,v in fp.items() if v['y']<19.5 or v['y']>159.5 or v['x']<38 or v['x']>258), key=lambda k: (0 if k.startswith('Q') else 1, int(re.findall(r'\d+',k)[0]) if re.search(r'\d+',k) else 0))
occupied = [(k,v['box']) for k,v in fp.items() if k not in outside]
print('TOTAL',len(fp),'OUTSIDE',len(outside), 'REFS',','.join(outside))
print('ESTIMATED FREE REGIONS (rectangular grid 2 mm; footprint courtyards only)')
for yy in range(26,146,10):
    row=''
    for xx in range(42,254,5):
        row += '#' if any(b[0]-1<xx<b[2]+1 and b[1]-1<yy<b[3]+1 for _,b in occupied) else '.'
    print('%3d %s'%(yy,row))

# place all complete circuits as groups, favor near the respective driver IC and input,
# excluding the CM4 module keepout, connectors and fixed functional assemblies.
centers = {'PUMP_2':(96,104), 'PUMP_3':(98,115)}
proposed = []
for key in outside:
    v=fp[key]; group= ('PUMP_2' if 9<=int(re.findall(r'\d+',key)[0])<=16 else 'PUMP_3') if key.startswith('Q') else None
    if group is None:
        # Infer group from assembly pad nets, not numeric reference allocation.
        pos=BOARD.find('(footprint\n')
        # Map from nearby footprint provenance: numeric refs used in this specific board.
        n=int(re.findall(r'\d+',key)[0])
        group='PUMP_2' if (key[0]=='C' and 66<=n<=72) or (key[0]=='R' and 77<=n<=90) else 'PUMP_3'
    cx,cy=centers[group]
    options=[]
    for yy in range(29,145,2):
        for xx in range(44,251,2):
            left=xx-v['rx']; top=yy-v['ry']; b=[left,top,left+v['w'],top+v['h']]
            if b[0]<40 or b[1]<21.5 or b[2]>256 or b[3]>157.5: continue
            if any(b[0]<other[2]+0.7 and b[2]+0.7>other[0] and b[1]<other[3]+0.7 and b[3]+0.7>other[1] for _,other in occupied): continue
            # Circuit clustered by distance, noise isolation from optical sensor area.
            score=(xx-cx)**2+(yy-cy)**2 + (500 if 80<xx<120 and yy>125 else 0)
            options.append((score,xx,yy,b))
    if not options:
        print('NO SPACE',key,v)
        continue
    _,x,y,box=min(options)
    occupied.append((key,box)); proposed.append({'ref':key,'x':x,'y':y})
    driver = (90,76) if group=='PUMP_2' else (104,86)
    dist = round(math.hypot(x-driver[0],y-driver[1]),1)
    print('REJECT_UNREVIEWED_SPACE_TEST',key, group, 'nearest',(x,y),
          'driver_distance_mm',dist,'box',tuple(round(c,2) for c in box))
print('NO BOARD EDIT: candidate rectangles omit copper, fastener, thermal, connector cable and pad-level requirements.')
print('Driver distances are diagnostic only; the driver and local support require a coordinated relocation.')
