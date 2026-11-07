# Bare U/V/W wet-pump sourcing request — awaiting manufacturer response

**Purpose:** obtain a purchasable motor-only pump for three independent **onboard** inverter channels. The user's confirmed 6–12 V motor-bus envelope and three exposed phases cannot be replaced by a two-wire/PWM pump with an integrated controller. This is an inquiry template, **not** an order, quote, confirmed MPN, approval to energize, or a qualified pump.

**Prospective manufacturers:** BLDC PUMP Co., Ltd. (DC55B-12120 and DC55E-12120 families; https://www.bldcpump.com/downloads/BLDC%20PUMP%20DC55B.pdf) and ZKSJ/BLDC PUMP via their product sales contacts. Their catalog DC55B-12120S/VR/PWM variants are **not verified** as bare three-lead motors: published wiring shows two supply wires (and sometimes a speed wire), and DC55B lists 10–18 V operation. Do not use those catalog ratings as three-phase winding ratings or assume that removing the built-in controller preserves the catalog pump performance. The motor-only variant may require custom fabrication, a different winding or a new order code.

## Message for manufacturer (user to send or provide a supplier contact)

> We are developing a 12 V industrial water-quality controller with three independent PCB-mounted three-phase BLDC inverters. Please quote three motor-only wet-side pumps plus one engineering sample, based on your DC55B/DC55E family **only if you can supply a variant without an integrated controller, ESC or Hall control board, with three exposed phase wires U, V and W**. Please provide an exact orderable variant code and the following signed/controlled data before we place an order:
>
> 1. Minimum/nominal/maximum **motor-side** DC-bus operating voltage, including operation over **6–12 V** and the startup/hydraulic limits at 6, 8, 10 and 12 V. If not supported, state the actual limits and recommended alternative winding; do not treat 10–18 V as equivalent.
> 2. Phase wiring, colour, conductor gauge and length; winding connection (wye/delta), line-to-line resistance at stated winding temperature, line-to-line inductance and test frequency, rotor pole pairs, back-EMF constant and Hall/sensorless interface. Confirm **no motor-control electronics** remain in the pump.
> 3. Continuous, startup, blocked-rotor and fault **phase RMS/peak current** versus bus voltage and fluid load; permissible PWM frequency, controller dead time, current-limit/shutdown thresholds and minimum startup speed. If a motor-only version lacks built-in dry-run/lock protection, give permissible fault time and required controller response.
> 4. Flow/head curve, fluid temperature and material compatibility, seals, allowable dry running, pressure limits and lifetime at 12 V. Specify any minimum flow for motor cooling.
> 5. Dimensioned mechanical outline: port/thread or barb diameters, inlet/outlet axes, mounting holes and fasteners, cable exit, weight and service clearance. Provide a wiring and mounting drawing or 3D model where available.
> 6. Exact MPN, MOQ, sample and production lead times, stock/price for sample and three units, replacement compatibility and revision control. Include the manufacturer's motor-only datasheet and any test report establishing the requested ratings.
>
> A standard **red/black two-wire fixed-speed pump or a red/black/yellow PWM-input version does not meet this inquiry**. Please explicitly confirm whether a raw U/V/W motor-only model exists; if not, say so rather than substituting a controller-integrated assembly.

## Acceptance gate for engineering

Keep the three MCF8329A-based inverter groups and separate protected 6–12 V pump inputs in source. Do **not** choose shunt value, MOSFET thermal limit, gate-driver parameters, conductor/terminal size, fuse profile or motor firmware tuning from a DC supply-current figure of a controller-integrated pump. Map the supplied exact motor variant and phase ratings to each inverter; validate at worst-case start, blocked rotor and hydraulic load, then document source and board fit. Until the vendor supplies the data and a sample can be tested, the motor subsystem is **engineering-incomplete** and all inverter/SSR commands remain OFF.
