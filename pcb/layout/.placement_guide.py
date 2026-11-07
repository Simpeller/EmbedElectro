"""Temporary, read-only candidate coordinates for manual PCB placement review."""
import re, math, json, sys
from pathlib import Path
board=Path(__file__).with_name('main.kicad_pcb').read_text()
items={}
fp_pat=r'\n\s*\(footprint\s*\n'
for block in re.split(fp_pat,board)[1:]:
    ref=re.search(r'\(property\s+"Reference"\s+"([^"]+)"',block)
    at=re.search(r'\n\s*\(at ([\d.-]+) ([\d.-]+)(?: ([\d.-]+))?\)',block)
    if not ref or not at:continue
    ref=ref[1]; x,y,a=float(at[1]),float(at[2]),float(at[3] or 0)
    ext=[]
    # Courtyard line and rectangle endpoints expressed in footprint-local millimeters.
    for geom in re.finditer(r'\((?:fp_rect|fp_line)\s+\(start\s+([-\d.]+)\s+([-\d.]+)\)\s+\(end\s+([-\d.]+)\s+([-\d.]+)\)(?:(?!\(fp_rect|\(fp_line|\(pad\s).){0,700}?\(layer\s+"F.CrtYd"\)',block,re.S):
        vals=list(map(float,geom.groups()));ext.extend([(vals[0],vals[1]),(vals[2],vals[3])])
    if not ext:
        for pad in re.finditer(r'\(pad\s+"[^"]*"\s+\S+\s+\S+\s+\(at\s+([-\d.]+)\s+([-\d.]+)',block):
            ext.append((float(pad[1]),float(pad[2])))
        ext=[(min((xx for xx,yy in ext),default=-1)-1,min((yy for xx,yy in ext),default=-1)-1),(max((xx for xx,yy in ext),default=1)+1,max((yy for xx,yy in ext),default=1)+1)]
    xs=[q[0] for q in ext];ys=[q[1] for q in ext]; xmin,xmax,ymin,ymax=min(xs),max(xs),min(ys),max(ys)
    rad=math.radians(a);co,si=math.cos(rad),math.sin(rad)
    xy=[(co*xx+si*yy,-si*xx+co*yy) for xx in (xmin,xmax) for yy in (ymin,ymax)]
    lo=(min(xx for xx,yy in xy),min(yy for xx,yy in xy),max(xx for xx,yy in xy),max(yy for xx,yy in xy))
    path=re.search(r'\(property\s+"Path"\s+"([^"]+)"',block)
    items[ref]={'x':x,'y':y,'rotation':a,'box':lo,'path':path[1] if path else '', 'footprint':block.split('"',2)[1]}

def rect(ref,x,y):
    a=items[ref]['box'];return (x+a[0],y+a[1],x+a[2],y+a[3])
def intersects(a,b,gap=.55):
    return a[0]<b[2]+gap and a[2]+gap>b[0] and a[1]<b[3]+gap and a[3]+gap>b[1]
active={r:rect(r,v['x'],v['y']) for r,v in items.items() if 38<=v['x']<=258 and 19.5<=v['y']<=159.5}
# Read-only aid; retain manually selected functional zones. (unit: mm)
targets={}
for ref,v in items.items():
    if ref in active:continue
    name=v['path']
    if name.startswith('PUMP_2_'):
        if 'BR_' in name: target=(91,100); region=(82,100,95,141)
        elif 'BOOT_' in name or 'GATE_R' in name:target=(229,68);region=(204,238,32,101)
        else:target=(233,85);region=(201,241,33,105)
    elif name.startswith('PUMP_3_'):
        if 'BR_' in name:target=(182,116);region=(157,203,95,142)
        elif 'BOOT_' in name or 'GATE_R' in name:target=(209,94);region=(180,238,70,124)
        else:target=(210,101);region=(170,239,89,141)
    else:continue
    targets[ref]=(target,region)
# Assign bulks first, and 0603 detail last; deterministic on stable refs.
refs=sorted(targets,key=lambda r:(-((items[r]['box'][2]-items[r]['box'][0])*(items[r]['box'][3]-items[r]['box'][1])),r))
placements=[];missing=[]
for ref in refs:
    (tx,ty),(xlo,xhi,ylo,yhi)=targets[ref]
    choices=[]
    for x10 in range(int(xlo*2),int(xhi*2)+1):
        x=x10/2
        for y10 in range(int(ylo*2),int(yhi*2)+1):
            y=y10/2; b=rect(ref,x,y)
            if b[0]<39 or b[2]>257 or b[1]<20.5 or b[3]>158.5:continue
            if any(intersects(b,ab) for ab in active.values()):continue
            # Penalize distance to functional group, prefer convenient 0.5mm grid.
            choices.append(((x-tx)**2+(y-ty)**2,x,y,b))
    if choices:
        _,x,y,b=min(choices)
        active[ref]=b;placements.append({'ref':ref,'x':x,'y':y})
    else:missing.append(ref)
print('suggestions:',json.dumps(placements, separators=(',',':')))
print('missing:',missing)
for p in placements:
    v=items[p['ref']];print(f"{p['ref']:5s} {p['x']:6.1f} {p['y']:6.1f} {v['path'][:28]:28s} {v['footprint'].split(':')[-1]}")
