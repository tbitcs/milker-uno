# Kit paths and qualification (planning, not a qualified kit)

**No kit described here is qualified, tested as a kit, certified, or
cleared for use on a person.** This document adapts an external
engineering review of 2026-12-16 into two planning paths and the gates
a repeatable kit would have to pass. It does not replace
[BUILD-GUIDE.md](../BUILD-GUIDE.md), which documents the one reference
conversion that was actually built, or [SAFETY.md](../SAFETY.md).
Adults only, experimental hardware, not a medical device, no medical,
therapeutic, or performance claims.

## Where things actually stand

The reference unit works: firmware build 6 is running on the owner's
unit, and the physical protocol-v2 run and EdgeLab BLE control
(suction, hold, blow, auto, STOP release, disconnect release) were
confirmed on that one unit on 2026-12-15. One working unit is not a
qualified kit. The warnings in SAFETY.md all still apply, in short:

- **Trapped vacuum:** coils-off is hold, not release. With no power
  the firmware can release nothing, and boot deliberately does not
  blow.
- **STOP blows:** STOP, dead-man expiry, and disconnect run a
  2 second blow at 100% pump when vacuum may be trapped, and blow
  grips; the dose has not been bench-measured.
- **Unauthenticated BLE:** any client in radio range can command a
  powered device. Interlocks apply; access control does not.
- **No pressure measurement and no fitted manual relief** in the
  reference build. Firmware limits are time and duty backstops, not
  pressure limits or safe doses.

**Required safety upgrades before any kit claim:** a manual relief /
dump that works with no power, reachable with one hand and proven on
the assembled unit, and a pressure sensor measuring the chamber both
ways (vacuum and positive), wired into the limits. Until both exist
and are measured, treat every path below as an instrumented-bench
project, not a product.

All prices are **unverified US planning estimates** (see
[bom.csv](bom.csv); no seller, stock, or price was verified). They
exclude shipping, tax, engineering labor, professional assessment,
and rework. Effort estimates assume qualified parts and a settled
design, and exclude formal qualification.

## Path A: convert an identified donor

Choose A only if you already have the documented revision and can
independently identify every port. **Verify the donor before buying:
do not order a title match as a qualified donor.** The historical
listing title is in BUILD-GUIDE.md section 1; no current seller,
listing, stock, or price is verified. Before buying, get
revision-specific photos or manufacturer documentation, the supplied
adapter and connector polarity, pump and valve voltage/duty and port
map, chamber and material ratings, service access, and return terms.
If that is unavailable, decline for a repeatable kit. An unknown
chamber rating, a concealed single access neck, or undocumented valve
behavior can end this path even on a visually identical unit.

Reference fingerprints (reject or re-engineer on any mismatch):
SPF-1203 external 12 V DC 3 A adapter with known polarity; HQ-12V-23L-Z
brushed diaphragm pump (model digits are not a flow curve); white
manifold over separate red and yellow coils with a brass sleeve barb
and a plugged side barb (leave the plug alone); FEN121SUN 12 V fan;
ZX-017 NE555 pump PWM and YF-15 timer with a separate trigger module;
removable sleeve and a cleanable chamber with room for independently
connected vents and a sensor.

Arrival gates, no machine power: compare labels before opening and do
not alter a returnable mismatch; photograph and tag every wire at both
ends; check adapter output and polarity at its isolated low-voltage
plug only; with all sources removed, trace inlet, switched leg, fan,
pump leads, each coil pair, and chassis insulation by continuity
(never resistance on a live circuit); record cold coil resistance and
both diode-test directions, and stop on open, near-short, unexpected
common lead, leakage, or undefined polarity. Preserve the original
hose map, remove the stock controls as a harness, and if independent
ports would require drilling an unrated chamber, stop and replace it
with an engineered assembly. Red = suction and yellow = blow are
hypotheses on any new unit until your own bench checks confirm
polarity and function; never swap by color.

Planning estimate: common parts $320-1,127 plus donor $75-225, so
**$395-1,352**, plus shared tools $365-2,340 access allowance.
Estimated hands-on time 12-24 hours (identification and trace 2-4,
relief/pressure ports 3-6, protection and harness 3-6, unloaded
checks 1-2, supervised fixture checks 3-6). Intermediate electrical
assembly plus experienced pneumatic and test supervision; not a novice
solo project. No first-use clearance is implied.

## Path B: independent pneumatic design

A proposed engineering design for a controlled pilot once component
drawings, measured limits, and firmware exist; none of it is built or
tested here. It keeps the shield pin map and two selection signals but
changes the load path, stop system, and power architecture, and
assumes no donor internals. In outline: a continuous-duty diaphragm
pump with separate suction and discharge ports; two spring-return
direct-acting 3/2 valves rated for the actual differentials at zero
differential (reject pilot-operated types); a manual 3/2
isolation/dump at the chamber that latches, blocks the process line,
and vents the chamber directly with no power; separate chamber ports
for a spring-open dump, positive relief, vacuum breaker, and a dry
measurement tap, none sharing tubing or check valves with the process
line. Hold then requires an energized dump held shut, all-coils-off
vents the chamber, and the manual dump is a second independent path.
That establishes connectivity on paper only: no vent rate, leak rate,
single-fault tolerance, or valve dynamics are claimed until measured.
Both vents obstructed remains hazardous, and this stop system needs
new firmware semantics that do not exist in this repo.

Select parts by operating curves, not labels: chamber volume and
compliance, fixture-only pressure endpoints, leakage, rated
differentials both ways, vendor vacuum/discharge curves at the lowest
measured motor voltage, starting and locked current, PWM compatibility,
and relief capacity above worst credible flow. No numerical vacuum
target is justified here, and missing curves mean no approved
substitute. Electrically, work the full worksheet before quoting:
pump start/stall envelope, coil cold bound, simultaneous switched-12 V
sum, logic branch, adapter derating, and bridge heat (the L298P 2 A
per channel / 4 A aggregate figures are ceilings, not working
targets, and the reference pump stall current was never measured).
Fit DC-rated fusing near the inlet, coordinated by clearing curves,
never selected by the 3 A label alone.

Planning estimate: common $320-1,127 plus Path B $177-653, so
**$497-1,780**, excluding shared tools. Estimated skilled assembly
20-40 hours after design qualification. B trades more design work for
traceable replacement lots; A has less fabrication but hidden variant
risk. Buy no production quantity until a second, independently
assembled sample passes every gate.

## Qualification gates (both paths)

1. Identified parts with drawings, ratings, and curves on file; donor
   verified before buying on Path A.
2. Manual relief and pressure sensor fitted (the required upgrades
   above), relief proven by hand with no power.
3. Electrical worksheet measured, not assumed: currents, drops, heat,
   fuse coordination, minimum reliable pump start and valve pickup.
4. Pneumatics measured on a guarded, nonhuman fixture: pressure both
   ways, vent and leak rates, STOP dose, power-loss behavior.
5. Firmware limits driven by measured pressure, host tests green,
   and the exact image identified (build, hash) before any use.
6. A second independently assembled sample passing the same gates
   before anyone calls it a kit.

Nothing in this repo has passed gates 2-6. That is the honest status,
and this document must not be cited as evidence otherwise.
