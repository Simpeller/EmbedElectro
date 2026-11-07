"""One-time guarded electrical migration for the user's 2026-11-06 terminal schedule.
Run from the project root. The KiCad board is NOT synchronized by this script.
"""
from pathlib import Path
from hashlib import sha256
p = Path('pcb/main.zen')
s = p.read_text()
assert sha256(s.encode()).hexdigest() == '3f38683c327c95b4d0ae857505f3c888d03b2faf1bf56a44401a0eefd0543c31', 'Source changed: review migration first'
Path('pcb/main.pre-2026-11-06.zen.bak').write_text(s)
def section(start, end, replacement):
    global s
    assert s.count(start) == 1 and s.count(end) == 1, (start, end)
    i, j = s.index(start), s.index(end)
    assert i < j
    s = s[:i] + replacement + '\n\n' + s[j:]
def replace(old, new):
    global s
    assert s.count(old) == 1, old
    s = s.replace(old, new)
# Retain the shared 12 V command isolator and its five optocoupled drivers.
section('# Legacy 330 || 680 ohm preload',
        '# Three separate 24V/125mA functional-isolated receiver power reservoirs.',
        '# The 54 mA preload was removed: not a Murata minimum-load requirement.\n'
        '# The shared 12 V isolated converter supplies three 12.5 mA relay coils\n'
        '# and two valve command inputs; worst-case valve currents and tolerance\n'
        '# remain to be measured against its 250 mA rated output.')
section('# Three separate 24V/125mA functional-isolated receiver power reservoirs.',
        '# Two series N-MOSFETs implement a hardware AND:',
        '# Three obsolete 4-20mA receivers and their three 24V isolated supplies were removed.\n'
        '# Digital pressure/DP instruments use the qualified field bus, not obsolete loop ADC pins.')
section('# Three onboard inverter power stages.',
        '# Dedicated externally supplied servo rail:',
        '# Three obsolete U/V/W motor inverters, individual motor inputs, and pump I2C mux\n'
        '# were removed. External pump controllers provide motor power/commutation.')
replace('''# Distinct isolated power/measurement domains. Physical barriers pending.
LOOP_V24 = [Power(voltage="24V", name="LOOP_%d_ISO_24V" % (i+1)) for i in range(3)]
LOOP_RETURN = [Ground(name="LOOP_%d_ISO_RETURN" % (i+1)) for i in range(3)]
LOOP_ADC = [Net("LOOP_%d_CURRENT_ADC" % (i+1)) for i in range(3)]
LOOP_DIAG_N = [Net("LOOP_%d_AMC_DIAG_N" % (i+1)) for i in range(3)]''',
'''# The valve SSR return and relay coils share ONE isolated 12 V command domain.
# Its isolation barrier and terminal spacing still require physical proof.''')
section('# Existing low-current SSR command is re-used as fail-closed pump permission.',
        'SERVO_PWM = Net()',
        '''# Pump enable is three separate Form C dry-contact relay terminals.
# Contact circuit MUST NOT connect to GND, SSR_RETURN or motor phases.
PUMP_COM = [Net("PUMP_%d_DRY_COM" % (i+1)) for i in range(3)]
PUMP_NO = [Net("PUMP_%d_DRY_NO" % (i+1)) for i in range(3)]
PUMP_NC = [Net("PUMP_%d_DRY_NC" % (i+1)) for i in range(3)]''')
replace('''# Three 3.3V-only logic inputs D2..D4; CAN and RS-485 are separate field buses.
# Removed D5..D13 are not current interfaces; level has a separate protected input.
AUX_INPUT_MCU = [Net("AUX_D%d_MCU" % (i+2)) for i in range(3)]
AUX_INPUT_FIELD = [Net("AUX_D%d_FIELD" % (i+2)) for i in range(3)]
AUX_3V3_FIELD = [Net("AUX_D%d_3V3" % (i+2)) for i in range(3)]''',
'''# Six independent 3.3V-only AUX inputs; protected dedicated level input remains.
AUX_INPUT_MCU = [Net("AUX_D%d_MCU" % (i+2)) for i in range(6)]
AUX_INPUT_FIELD = [Net("AUX_D%d_FIELD" % (i+2)) for i in range(6)]
AUX_3V3_FIELD = [Net("AUX_D%d_3V3" % (i+2)) for i in range(6)]''')
replace('for i in range(3):\n    label = "AUX_D%d"', 'for i in range(6):\n    label = "AUX_D%d"')
replace('''# D2/D3/D4 are the only fitted AUX inputs. Other MCU pins remain spare.''',
        '''# D2-D7 are all fitted AUX inputs. Each has its own 3.3 V limiter,\n# ESD clamp, MCU series resistor and default-low pull-down.''')
# Relay coil high-side switch shares the established default-OFF SSR optocoupler
# and master-enable gate. Omron G5V-1 coil=2/9, NC=1, NO=10, COM=5/6.
section('    # 680ohm 1W limits a short at 12.24V',
        '\n# Dedicated externally supplied servo rail:',
'''    if i < 2 or i == 4:
        pump = 2 if i == 4 else i
        # Omron G5V-1 DC12, coil 960 ohm / 12.5 mA nominal. Each coil
        # is fed from the isolated 12 V high-side PFET and returns only to
        # SSR_RETURN. The flyback diode clamps the coil during power-off.
        Component(name="PUMP_%d_FORM_C_RELAY" % (pump+1),
                  part=Part(mpn="G5V-1 DC12", manufacturer="Omron"),
                  symbol=Symbol(library="vendor/G5V-1_DC12.kicad_sym", name="G5V-1_DC12"),
                  footprint=File("vendor/Relay_THT.pretty/Relay_SPDT_Omron_G5V-1.kicad_mod"),
                  prefix="K", pins={"COIL_2": SSR_PSW[i], "COIL_9": SSR_RETURN,
                                    "NC_1": PUMP_NC[pump], "NO_10": PUMP_NO[pump],
                                    "COM_5": PUMP_COM[pump], "COM_6": PUMP_COM[pump]})
        Component(name="PUMP_%d_COIL_FLYBACK" % (pump+1),
                  part=Part(mpn="MRA4007T3G", manufacturer="onsemi"),
                  symbol=Symbol(library="vendor/MRA4007T3G.kicad_sym", name="MRA4007T3G"),
                  footprint=File("vendor/Diode_SMD.pretty/D_SMA.kicad_mod"),
                  prefix="D", pins={"A": SSR_RETURN, "K": SSR_PSW[i]})
        # Form C contacts are separate dry conductors; only NO is an enable.
        # NC closes without power, so it MUST NOT be wired as a pump-enable.
        TERMINAL_BLOCK_3P_5_08MM(name="PUMP_%d_DRY_CONTACT" % (pump+1),
                                  PIN_1=PUMP_COM[pump], PIN_2=PUMP_NO[pump],
                                  PIN_3=PUMP_NC[pump])
    else:
        # Only valve channels retain current-limited isolated +12V SSR inputs.
        Resistor(name="SSR_%d_FIELD_CURRENT_LIMIT" % (i+1), value="680ohm",
                 package="2512", power="1W", mpn="RC2512JK-07680RL",
                 manufacturer="YAGEO", P1=SSR_PSW[i], P2=SSR_OUT_POS[i])
        Resistor(name="SSR_%d_OUTPUT_DISCHARGE" % (i+1), value="100kohm",
                 package="0603", mpn="RC0603FR-07100KL",
                 manufacturer="YAGEO", P1=SSR_OUT_POS[i], P2=SSR_RETURN)
        Tvs(name="SSR_%d_FIELD_TVS" % (i+1), package="DO-214AA",
            direction="Bidirectional", reverse_standoff_voltage="15V",
            reverse_clamping_voltage="24.4V", peak_pulse_power="600W",
            mpn="SMBJ15CA", manufacturer="Littelfuse",
            K=SSR_OUT_POS[i], A=SSR_RETURN)
        Component(name="VALVE_%d_SSR_CONTROL" % (i-1),
                  part=Part(mpn="1715721", manufacturer="Phoenix Contact"),
                  symbol=Symbol(library="vendor/SSR_2WIRE_CONTROL.kicad_sym", name="SSR_2WIRE_CONTROL"),
                  footprint=File("vendor/TerminalBlock_Phoenix.pretty/TerminalBlock_Phoenix_MKDS-1,5-2-5.08_1x02_P5.08mm_Horizontal.kicad_mod"),
                  prefix="J", pins={"SSR_CMD+": SSR_OUT_POS[i], "SSR_RET": SSR_RETURN})''')
# MCU now assigns former loop-fault pins PC2-PC4 to AUX4-AUX6; no removed
# pump speed/fault functions are allowed on pins.
for old, new in [
    ("'PC2': LOOP_DIAG_N[0], # loop 1 AMC3302 active-low fault.", "'PC2': AUX_INPUT_MCU[3], # D5 protected 3.3V-only AUX."),
    ("'PC3': LOOP_DIAG_N[1], # loop 2 AMC3302 active-low fault.", "'PC3': AUX_INPUT_MCU[4], # D6 protected 3.3V-only AUX."),
    ("'PC4': LOOP_DIAG_N[2], # loop 3 AMC3302 active-low fault.", "'PC4': AUX_INPUT_MCU[5], # D7 protected 3.3V-only AUX."),
    ("'PB15': PUMP_SPEED[0], # TIM1_CH3N AF6; motor profile must select PWM speed mode.", "'PB15': NotConnected(), # former pump speed; reserved."),
    ("'PC12': PUMP_SPEED[1], # timer-less GPIO PWM; firmware jitter must be proven.", "'PC12': NotConnected(), # former pump speed; reserved."),
    ("'PF1': PUMP_SPEED[2], # no HSE fitted in this draft; software PWM timing pending.", "'PF1': NotConnected(), # former pump speed; reserved."),
    ("'PC13': PUMP_FAULT[0],", "'PC13': NotConnected(),"),
    ("'PC14': PUMP_FAULT[1],", "'PC14': NotConnected(),"),
    ("'PC15': PUMP_FAULT[2],", "'PC15': NotConnected(),"),
    ("'PB13': LED_PWM[2], # HRTIM1_CHC2 AF13; independent emitter 3 PWM.", "'PB13': NotConnected(), # third emitter removed."),
    ("'PB14': LED_PWM[3], # HRTIM1_CHD1 AF13; independent emitter 4 PWM.", "'PB14': NotConnected(), # fourth emitter removed."),
]:
    replace(old, new)
replace('''              "AIN1/IOUT/VBIAS": LOOP_ADC[0],''',
        '''              "AIN1/IOUT/VBIAS": NotConnected(),''')
replace('''              "AIN6/IOUT/VBIAS": LOOP_ADC[1],
              "AIN7/IOUT/VBIAS": LOOP_ADC[2],''',
        '''              "AIN6/IOUT/VBIAS": NotConnected(),
              "AIN7/IOUT/VBIAS": NotConnected(),''')
replace('''               "AIN12/IOUT/VBIAS": LED_CURRENT_ADC[2],
               "AIN13/IOUT/VBIAS": LED_CURRENT_ADC[3],''',
        '''               "AIN12/IOUT/VBIAS": NotConnected(),
               "AIN13/IOUT/VBIAS": NotConnected(),''')
replace('for i in range(4):\n    n = "ILLUM_%d"', 'for i in range(2):\n    n = "ILLUM_%d"')
replace('for i in range(4):\n    Component(name="LED_%d_FIELD"', 'for i in range(2):\n    Component(name="LED_%d_FIELD"')
for name in ('LED_PWM','LED_CTRL','LED_SET','LED_SENSE_IN','LED_CURRENT_OUT','LED_CURRENT_ADC'):
    replace('for i in range(4)]\n' + ('OPT_BIAS' if name=='LED_CURRENT_ADC' else 'LED_'), 'for i in range(2)]\n' + ('OPT_BIAS' if name=='LED_CURRENT_ADC' else 'LED_')) if False else None
# Constrain only LED array declarations, leaving the four photodiode arrays intact.
for name in ('LED_PWM','LED_CTRL','LED_SET','LED_SENSE_IN','LED_CURRENT_OUT','LED_CURRENT_ADC'):
    lines=s.splitlines(keepends=True)
    matching=[i for i,line in enumerate(lines) if line.startswith(name+' = [Net(') and 'for i in range(4)' in line]
    assert len(matching)==1, name
    lines[matching[0]]=lines[matching[0]].replace('range(4)','range(2)')
    s=''.join(lines)
# Four separately field-terminated low-noise photodiode paths (2 pins each).
section('# Four independent detector pairs share ONE eight-position block:',
        '# Adafruit AS7341 breakout 4698, off-board on compatible STEMMA QT cable.',
        '''# Four independent 2-pin field terminals, one per photodiode TIA input.
# A PCB screw terminal and cable insulation remain unqualified for leakage.
for i in range(4):
    Component(name="OPT_PD_%d_FIELD" % (i+1),
              part=Part(mpn="1715721", manufacturer="Phoenix Contact"),
              symbol=Symbol(library="vendor/PHOTODIODE_2P.kicad_sym", name="PHOTODIODE_2P"),
              footprint=File("vendor/TerminalBlock_Phoenix.pretty/TerminalBlock_Phoenix_MKDS-1,5-2-5.08_1x02_P5.08mm_Horizontal.kicad_mod"),
              prefix="J", pins={"K": OPT_PD_SUM[i], "A": GND})''')
# Remove obsolete and misleading architecture prose, not the preserved electronics.
section('# SmartSink motherboard four-layer electrical design in progress.',
        '\nGND = Ground()\n',
        '''# SmartSink four-layer source migration for the 2026-11-06 terminal schedule.
# NOT a functioning controller or fabrication-ready board. The physical board
# still contains stale footprints, pad nets and copper until validated sync/reroute.
# External pump controllers receive only dry-contact COM/NO/NC enables;
# no 4-20mA receiver or onboard U/V/W pump inverter is specified.
# Four photodiode TIAs and a two-wire RTD readout remain onboard.
# Unimplemented pH, conductivity, pressure/DP system interfaces and optical
# resonance chains, MCU/CM4 firmware and protection keep all outputs OFF.
# See docs/integration-validation.md and specs/smart-water-edge-ai-controller.md.''')
assert 'LOOP_' not in s and 'PUMP_SPEED' not in s and 'PUMP_PHASE' not in s and 'PUMP_FAULT[' not in s, 'Stale circuit reference'
p.write_text(s)
print('Revised source SHA-256:', sha256(s.encode()).hexdigest(), 'lines:', len(s.splitlines()))
