"""Regenerate exact LM76005RNPR 30-pad + exposed-pad KiCad symbol.
Pin map: TI SNVSBK5A rev A, datasheet p.4. Package RNP0030B p.45-47.
This is a local part asset, not a schematic or fabrication claim.
"""
from pathlib import Path

PINS = {
    1: ("SW", "output"), 2: ("SW", "output"), 3: ("SW", "output"),
    4: ("SW", "output"), 5: ("SW", "output"), 6: ("BOOT", "passive"),
    7: ("NC7", "no_connect"), 8: ("VCC", "power_out"),
    9: ("BIAS", "power_in"), 10: ("RT", "input"),
    11: ("SS_TRK", "input"), 12: ("FB", "input"),
    13: ("AGND", "power_in"), 14: ("AGND", "power_in"),
    15: ("AGND", "power_in"), 16: ("PGOOD", "open_collector"),
    17: ("SYNC_MODE", "input"), 18: ("EN", "input"),
    19: ("NC19", "passive"), 20: ("PVIN", "power_in"),
    21: ("PVIN", "power_in"), 22: ("PVIN", "power_in"),
    23: ("NC23", "no_connect"), 24: ("PGND", "power_in"),
    25: ("PGND", "power_in"), 26: ("PGND", "power_in"),
    27: ("NC27", "passive"), 28: ("NC28", "passive"),
    29: ("NC29", "passive"), 30: ("NC30", "passive"),
    31: ("DAP", "power_in"),
}
assert sorted(PINS) == list(range(1, 32))

# Both buses are wired to the same logical power nets at every physical pad;
# distinguish the NC pin numbers so TI's grounding instruction is not lost.
footprint = "Texas_RNP0030B_WQFN-30-1EP_4x6mm_P0.5mm_EP1.8x4.5mm"
s = '''(kicad_symbol_lib (version 20211014) (generator "embedr-project-local")
 (symbol "LM76005RNPR" (pin_names (offset 0.254)) (in_bom yes) (on_board yes)
  (property "Reference" "U" (id 0) (at 0 26.67 0) (effects (font (size 1.27 1.27))))
  (property "Value" "LM76005RNPR" (id 1) (at 0 -26.67 0) (effects (font (size 1.27 1.27))))
  (property "Footprint" "Package_DFN_QFN:'''+footprint+'''" (id 2) (at 0 0 0) (effects (font (size 1.27 1.27)) hide))
  (property "Datasheet" "https://www.ti.com/lit/ds/symlink/lm76005.pdf" (id 3) (at 0 0 0) (effects (font (size 1.27 1.27)) hide))
  (property "Description" "3.5-60V 5A buck, RNP0030B, TI SNVSBK5A Rev A p4" (id 4) (at 0 0 0) (effects (font (size 1.27 1.27)) hide))
  (symbol "LM76005RNPR_0_1" (rectangle (start -15.24 24.13) (end 15.24 -24.13) (stroke (width 0.254) (type default)) (fill (type background))))
  (symbol "LM76005RNPR_1_1"
'''
LEFT = (7, 9, 10, 11, 13, 14, 15, 17, 18, 19, 20, 21, 22, 23, 27, 28, 29, 30, 31)
RIGHT = tuple(n for n in PINS if n not in LEFT)
for no, (name, typ) in PINS.items():
    left = no in LEFT
    x = -17.78 if left else 17.78
    rot = 0 if left else 180
    # Separate vertical pin rows on each side. The old global index wrapped at
    # 16 and superimposed distinct right-side pads (VCC and PGND, etc.).
    row = (LEFT if left else RIGHT).index(no)
    y = 22.86 - row * 2.54
    # no_connect still gets a pin, but symbol wiring never connects to it.
    s += f'   (pin {typ} line (at {x:.2f} {y:.2f} {rot}) (length 2.54) (name "{name}" (effects (font (size 1.27 1.27)))) (number "{no}" (effects (font (size 1.27 1.27)))))\n'
s += '  )\n )\n)\n'
Path(__file__).with_name("LM76005RNPR.kicad_sym").write_text(s)
print("wrote LM76005RNPR.kicad_sym, 31 pin numbers")
