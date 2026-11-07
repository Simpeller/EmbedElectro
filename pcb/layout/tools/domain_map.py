"""Classify footprints into functional/isolation domains by pad nets and print
per-domain bounding boxes plus an ASCII occupancy map (read-only)."""
import sys
import pcbnew

b = pcbnew.LoadBoard(sys.argv[1] if len(sys.argv) > 1 else "pcb/layout/main.kicad_pcb")
MM = 1e6

def dom(f):
    nets = {p.GetNetname() for p in f.Pads()}
    s = " ".join(nets)
    if any(n.startswith("RS485") for n in nets): return "R"   # isolated RS-485
    if "SSR_RETURN" in nets or "SSR_V12" in nets or any(n.startswith(("SSR_CH_", "PUMP_", "SSR_PSW", "SSR_GATE")) for n in nets): return "S"
    if any(k in s for k in ("OPT_", "PH_", "RTD", "AIN", "ADC_", "AVDD", "REFIN", "LMP")): return "A"
    if "AUX_D" in s or "LEVEL_CONTACT" in s: return "D"
    if any(k in s for k in ("LED_", "SET")): return "L"
    if any(k in s for k in ("SERVO",)): return "V"
    if any(k in s for k in ("ETH", "CAM", "SPEC", "PI_", "CM4")): return "C"
    if any(k in s for k in ("VIN", "SW_5V", "SW_3V3")): return "P"
    if any(k in s for k in ("CAN",)): return "N"
    return "M"

doms = {}
for f in b.GetFootprints():
    d = dom(f)
    bb = f.GetBoundingBox(False)
    doms.setdefault(d, []).append((f.GetReference(), bb.GetLeft()/MM, bb.GetTop()/MM, bb.GetRight()/MM, bb.GetBottom()/MM))

names = dict(R="RS485 iso", S="SSR iso", A="analog", D="digital AUX", L="LED drv", V="servo", C="CM4/eth/cam/spec", P="power", N="CAN", M="MCU/misc")
for d, items in sorted(doms.items()):
    x0 = min(i[1] for i in items); y0 = min(i[2] for i in items)
    x1 = max(i[3] for i in items); y1 = max(i[4] for i in items)
    print(f"{d} {names[d]:18s} n={len(items):3d} bbox x {x0:6.1f}..{x1:6.1f} y {y0:6.1f}..{y1:6.1f}")
    if d in "RSAD": print("   ", " ".join(sorted(i[0] for i in items)))

# occupancy map 2.5 mm cells, x 34..259, y 19.5..169.5
W, H, C = 90, 60, 2.5
grid = [["." for _ in range(W)] for _ in range(H)]
for d, items in doms.items():
    for r, x0, y0, x1, y1 in items:
        for gy in range(max(0, int((y0-19.5)/C)), min(H, int((y1-19.5)/C)+1)):
            for gx in range(max(0, int((x0-34)/C)), min(W, int((x1-34)/C)+1)):
                grid[gy][gx] = d if grid[gy][gx] in (".", d) else "*"
print("\n".join("".join(r) for r in grid))
