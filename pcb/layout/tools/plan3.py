#!/usr/bin/env python3
"""Satellite placer (dry run): re-attach support parts to their parent pins.

Reads pcb/layout/tools/board_dump.json (KiCad export of refs, Zen Path names,
poses, courtyard bboxes and pad nets). Parents, connectors, ICs and locked parts
stay fixed. Each mover gets an anchor (parent ref + net); the placer searches
the nearest collision-free courtyard position (0.25 mm grid, rotations
0/90/180/270) that minimises the distance from the mover's pad on that net to
the parent's pad on that net. Writes plan3_result.json; never edits the board.
"""
import json, math, re, sys

D = {f["ref"]: f for f in json.load(open("pcb/layout/tools/board_dump.json"))}
OUT = (34.0, 19.5, 259.0, 169.5)
EDGE = 1.0
GAP = 0.25
RAILS = {"GND", "SSR_RETURN", "RS485_ISOGND"}

# (path regex, parent ref, anchor net or None=auto, max acceptable distance)
RULES = [
    (r"^MCU_VDD_\d", "U36", "V3V3", 3.0),
    (r"^VDDA_(BULK|HF)", "U36", None, 3.0),
    (r"^VREF_(BULK|HF)", "U36", None, 3.0),
    (r"^MCU_NRST_", "U36", "NRST", 4.0),
    (r"^ADC_CS_IDLE", "U36", "ADC_CS", 5.0),
    (r"^ADC_(AVDD|IOVDD|REFOUT|REGCAPA|REGCAPD)_BYPASS", "U37", None, 3.0),
    (r"^BUCK_OUTPUT_\d", "L1", "V5", 6.0),
    (r"^BUCK_FB_(HIGH|LOW)", "U2", "FB_5V", 4.0),
    (r"^BUCK_PGOOD_PULLUP", "U2", "BUCK_PGOOD", 5.0),
    (r"^BUCK_VCC", "U2", "VCC_5V", 2.5),
    (r"^BUCK_BIAS", "U2", "V5", 4.0),
    (r"^CM4_TO_MCU_PG_CM4_BYPASS", "U8", "CM4_VREF", 3.0),
    (r"^CM4_TO_MCU_PG_MCU_BYPASS", "U8", "V3V3", 3.0),
    (r"^CM4_TO_MCU_UART_CM4_BYPASS", "U9", "CM4_VREF", 3.0),
    (r"^CM4_TO_MCU_UART_MCU_BYPASS", "U9", "V3V3", 3.0),
    (r"^MCU_TO_CM4_UART_CM4_BYPASS", "U21", "CM4_VREF", 3.0),
    (r"^MCU_TO_CM4_UART_MCU_BYPASS", "U21", "V3V3", 3.0),
    (r"^CM4_UART_RX_IDLE", "U21", "PI_RX", 5.0),
    (r"^CM4_UART_TX_IDLE", "U9", "PI_TX", 5.0),
    (r"^MCU_UART_RX_IDLE", "U9", "MCU_RX", 5.0),
    (r"^MCU_UART_TX_IDLE", "U21", "MCU_TX", 5.0),
    (r"^MCU_CM4_PG_DEFAULT_LOW", "U8", "MCU_CM4_POWER_GOOD", 5.0),
    (r"^SSR_ISO_INPUT", "U35", "VIN_PROTECTED", 5.0),
    (r"^SSR_ISO_OUTPUT", "U35", "SSR_V12", 5.0),
    (r"^ETH_(GREEN|YELLOW)_LED_LIMIT", "J9", None, 8.0),
    (r"^ETH_PHY_CT_BYPASS", "J9", "ETH_CT", 6.0),
    (r"^LEVEL_CONTACT_ESD", "J14", "LEVEL_CONTACT_FIELD", 6.0),
    (r"^LEVEL_INPUT_SERIES", "J14", "LEVEL_CONTACT_FIELD", 8.0),
    (r"^LEVEL_SUPPLY_LIMIT", "J14", "LEVEL_CONTACT_3V3", 8.0),
    (r"^LEVEL_DEFAULT_LOW", "R60", "LEVEL_CONTACT_MCU", 4.0),
    (r"^SPEC_INT_ESD", "J32", "SPEC_INT_FIELD", 6.0),
    (r"^SPEC_INT_SERIES", "J32", "SPEC_INT_FIELD", 8.0),
    (r"^SPEC_(SCL|SDA)_ESD", "J33", None, 6.0),
    (r"^SPEC_(IN|OUT)_BYPASS", "U29", None, 3.0),
    (r"^SPEC_ILIM_SET", "U29", "SPEC_ILIM", 4.0),
    (r"^PUMP_1_AUX_12V_LIMIT", "J24", "PUMP_1_AUX_12V_LIMITED", 10.0),
    (r"^PUMP_2_AUX_12V_LIMIT", "J25", "PUMP_2_AUX_12V_LIMITED", 10.0),
    (r"^PUMP_3_AUX_12V_LIMIT", "J26", "PUMP_3_AUX_12V_LIMITED", 10.0),
    (r"^SSR_(\d)_FIELD_CURRENT_LIMIT", "Q{0}", "SSR_CH_{0}_PSW", 6.0),
    (r"^SSR_(\d)_FIELD_TVS", "TERM{0}", "SSR_CH_{0}_OUT_POS", 8.0),
    (r"^SSR_(\d)_OUTPUT_DISCHARGE", "TERM{0}", "SSR_CH_{0}_OUT_POS", 10.0),
    (r"^SSR_(\d)_GATE_DEFAULT_OFF", "Q{0}", "SSR_CH_{0}_GATE", 4.0),
    (r"^SSR_(\d)_GPIO_DEFAULT_OFF", "OPTO{0}", "SSR_CH_{0}_GPIO", 4.0),
    (r"^SSR_(\d)_INPUT_LIMIT", "OPTO{0}", "SSR_CH_{0}_LED_A", 4.0),
    (r"^OPT_BIAS_DECOUPLE", "U25", "OPT_BIAS", 4.0),
    (r"^OPT_PD_(\d)_VDD", "TIA{0}", "AVDD", 3.0),
    (r"^ILLUM_(\d)_V5_LOCAL", "DRV{0}", "V5", 3.0),
    (r"^ILLUM_(\d)_V5_BULK", "DRV{0}", "V5", 5.0),
    (r"^ILLUM_(\d)_MON_BYPASS", "MON{0}", "AVDD", 3.0),
    (r"^CALIBRATION_EEPROM_BYPASS", "U3", "V3V3", 3.0),
    (r"^RS485_LOGIC_(HF|BULK)", "U26", "V3V3", 4.0),
    (r"^RS485_ISO_VDD_HF", "U26", "RS485_VISO", 3.0),
    (r"^CAN_LOCAL_BYPASS", "U7", "V3V3", 3.0),
    (r"^SERVO_PWM_BUFFER_BYPASS", "U28", "V5", 3.0),
    (r"^SERVO_EFUSE_INPUT", "U27", "SERVO_INPUT_12V", 4.0),
    (r"^SERVO_EFUSE_OUTPUT", "U27", "SERVO_PROTECTED_12V", 4.0),
    (r"^CAMERA_SWITCH_(IN|OUT)", "U5", None, 3.0),
    (r"^VIN_FUSE", "J12", "VIN_RAW", 8.0),
]
ALIAS = {
    "OPTO1": "U30", "OPTO2": "U31", "OPTO3": "U32", "OPTO4": "U33", "OPTO5": "U34",
    "TERM1": "J24", "TERM2": "J25", "TERM3": "J34", "TERM4": "J35", "TERM5": "J26",
    "TIA1": "U22", "TIA2": "U23", "TIA3": "U24", "TIA4": "U25",
    "DRV1": "U14", "DRV2": "U16", "DRV3": "U18", "DRV4": "U20",
    "MON1": "U13", "MON2": "U15", "MON3": "U17", "MON4": "U19",
}
# Parts that move as a whole (IC relocations), anchored to another part's net.
IC_MOVES = {"U29": ("J33", "SPEC_V3V3", 6.0)}


def rot(x, y, th):
    c, s = math.cos(math.radians(th)), math.sin(math.radians(th))
    return (x * c + y * s, -x * s + y * c)


def local_geom(f):
    th = f["rot"]
    inv = lambda X, Y: rot(X - f["x"], Y - f["y"], -th)
    xs, ys = [], []
    for X, Y in ((f["bb"][0], f["bb"][1]), (f["bb"][2], f["bb"][3]), (f["bb"][0], f["bb"][3]), (f["bb"][2], f["bb"][1])):
        a, b = inv(X, Y); xs.append(a); ys.append(b)
    pads = [(p["net"], inv(p["x"], p["y"])) for p in f["pads"]]
    return (min(xs), min(ys), max(xs), max(ys)), pads


def placed_box(lb, x, y, th):
    pts = [rot(a, b, th) for a, b in ((lb[0], lb[1]), (lb[2], lb[3]), (lb[0], lb[3]), (lb[2], lb[1]))]
    return (x + min(p[0] for p in pts), y + min(p[1] for p in pts), x + max(p[0] for p in pts), y + max(p[1] for p in pts))


def hit(a, b):
    return a[0] < b[2] + GAP and b[0] < a[2] + GAP and a[1] < b[3] + GAP and b[1] < a[3] + GAP


def resolve(rule, path):
    rx, parent, net, lim = rule
    m = re.match(rx, path)
    if not m:
        return None
    g = m.groups()
    ch = g[0] if g and g[0] and g[0].isdigit() else None
    if ch:
        parent = parent.format(ch); net = net.format(ch) if net else None
    parent = ALIAS.get(parent, parent)
    return parent, net, lim


movers = []  # (ref, parent, net, lim)
for ref, f in D.items():
    if f["locked"]:
        continue
    for r in RULES:
        res = resolve(r, f["path"])
        if res:
            movers.append((ref,) + res); break
for ref, (parent, net, lim) in IC_MOVES.items():
    movers.insert(0, (ref, parent, net, lim))

used_anchor = {}

def anchor_pad(parent, net, mover):
    pf = D[parent]
    mnets = {p["net"] for p in D[mover]["pads"]} - RAILS
    cands = [p for p in pf["pads"] if (net and p["net"] == net) or (not net and p["net"] in mnets)]
    if not cands:
        return None
    # spread multiple caps of the same rail over the parent's distinct pins
    key = (parent, cands[0]["net"])
    k = used_anchor.get(key, 0); used_anchor[key] = k + 1
    p = cands[k % len(cands)]
    return p["net"], p["x"], p["y"]


def dist_now(ref, net, ax, ay):
    return min(math.hypot(p["x"] - ax, p["y"] - ay) for p in D[ref]["pads"] if p["net"] == net)

moving = set()
plan = []
moved_parents = set(IC_MOVES)
for ref, parent, net, lim in movers:
    a = anchor_pad(parent, net, ref)
    if not a:
        print("NOANCHOR", ref, parent, net); continue
    anet, ax, ay = a
    if not any(p["net"] == anet for p in D[ref]["pads"]):
        print("NONET", ref, anet); continue
    d0 = dist_now(ref, anet, ax, ay)
    if d0 <= lim and ref not in IC_MOVES and parent not in moved_parents:
        continue
    moving.add(ref)
    plan.append([ref, parent, anet, ax, ay, lim, d0])

fixed_boxes = [(r, tuple(f["bb"])) for r, f in D.items() if r not in moving]
_mov = {p[0] for p in plan}
plan.sort(key=lambda p: 0 if p[0] in IC_MOVES else (3 if p[1] in _mov else (1 if p[5] <= 3.0 else 2)))
OFFS = sorted(((i * 0.25, j * 0.25) for i in range(-100, 101) for j in range(-100, 101)), key=lambda o: o[0] ** 2 + o[1] ** 2)

results, boxes = [], list(fixed_boxes)
placed_now = set()
for ref, parent, anet, ax, ay, lim, d0 in plan:
    if parent in moved_parents or parent in placed_now:
        pp = [p for p in D[parent]["pads"] if p["net"] == anet]
        if pp:
            ax, ay = pp[0]["x"], pp[0]["y"]
    f = D[ref]; lb, lpads = local_geom(f)
    best = None
    for dx, dy in OFFS:
        if best and math.hypot(dx, dy) > best[0] + 6:
            break
        for th in (0, 90, 180, 270):
            for pn, (px, py) in lpads:
                if pn != anet:
                    continue
                ox, oy = rot(px, py, th)
                x, y = ax + dx - ox, ay + dy - oy
                bx = placed_box(lb, x, y, th)
                if bx[0] < OUT[0] + EDGE or bx[1] < OUT[1] + EDGE or bx[2] > OUT[2] - EDGE or bx[3] > OUT[3] - EDGE:
                    continue
                if any(hit(bx, b) for _, b in boxes):
                    continue
                d = math.hypot(dx, dy)
                if not best or d < best[0] - 1e-6:
                    best = (d, round(x, 3), round(y, 3), th, bx)
        if best and best[0] <= 0.01:
            break
    if not best:
        print("NOFIT", ref); continue
    boxes.append((ref, best[4]))
    placed_now.add(ref)
    if True:
        # update the moved part's absolute pads for its satellites
        th = best[3]
        f2 = dict(f); f2["pads"] = []
        lp = local_geom(f)[1]
        f2["pads"] = [{"net": n, "x": best[1] + rot(lx, ly, th)[0], "y": best[2] + rot(lx, ly, th)[1]} for n, (lx, ly) in lp]
        D[ref] = f2
    results.append({"ref": ref, "x": best[1], "y": best[2], "rotation": best[3], "parent": parent, "net": anet,
                    "before_mm": round(d0, 1), "after_mm": round(best[0], 1)})

json.dump(results, open("pcb/layout/tools/plan3_result.json", "w"), indent=1)
for r in results:
    flag = "" if r["after_mm"] <= max(3.5, 0) else "  <-- still far"
    print(f'{r["ref"]:5} -> {r["parent"]:4} {r["net"][:22]:22} {r["before_mm"]:6.1f} -> {r["after_mm"]:5.1f}{flag}')
print("moves", len(results))
