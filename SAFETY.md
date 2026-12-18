# Safety

Adults only. MILKER-UNO is experimental, home-built hardware that
controls a vacuum/pressure pump. It is **not a medical device**, makes
no medical, therapeutic, or performance claims, and has had no
regulatory review, certification, or independent safety testing. You
build and use it entirely at your own risk. If that is not acceptable,
do not build it.

## Residual risks, plainly

- **No pressure measurement in the reference build.** The optional
  XGZP sensor is not fitted. Firmware limits are time and duty limits,
  not pressure limits, and cannot know what your pneumatics produce.
- **No fitted manual relief.** Coils-off is hold, not release. With no
  power the firmware can release nothing, and boot deliberately does
  not blow: a power loss during trapped vacuum has no manual release
  until the relief is fitted. The manual dump/relief valve is a
  required part of the build, specified in the build guide's parts
  list and fitting section, and it is **required before worn use** —
  fitted, leak-checked, and proven by hand with the power off. It is
  the top open item in [TODO.md](TODO.md) until then.
- **STOP is an active blow, and blow grips.** STOP, dead-man expiry,
  and disconnect run a 2 second blow at 100% pump when vacuum may be
  trapped. That clears trapped vacuum on the reference unit, but the
  dose versus sleeve grip has not been bench-measured; it may briefly
  increase grip before everything turns off. The power rocker and
  breaking the seal are your unconditional stops.
- **BLE is unauthenticated.** Any client in radio range can command a
  powered device. Interlocks still apply; access control does not.
  Switch it off when not in use.
- **Limits are backstops, not safe doses.** 20 s continuous suction,
  10 s blow, 180 s pump, 750 ms dead-man. Nothing here says running
  up to a limit is safe for a person. Start far below, short sessions,
  and stop at pain, numbness, coldness, discoloration, swelling, or
  anything that feels wrong. Vacuum and pressure can injure tissue
  and blood vessels. Never use while asleep, intoxicated, restrained
  without an instant release, or unattended. Do not use on broken
  skin, and talk to a clinician first if you have circulation,
  clotting, neuropathy, or relevant medication concerns.
- **Electrical.** The machine side is 12 V DC; the adapter plugs into
  mains. Use an intact, correctly rated adapter, keep liquids away
  from all electronics, unplug before wiring, never switch a ground
  leg, and check for heat. The L298P ceiling is 2 A per channel and
  the reference pump stall current was never measured.
- **Hygiene and materials.** Clean anything body-contacting per its
  maker, do not share porous parts, and check sleeve and hose
  materials for your own sensitivities.
- **OTA can brick a boot, not a board.** Power loss during copy-down
  can require USB recovery. Default builds refuse updates. Keep power
  connected through any apply, and never update while the device is
  in use; firmware refuses an active or trapped machine, and you
  should not test that.

## Before first use

Complete build guide section 6 in order, on the bench, including the
timed release and dead-man. A result proven on the reference unit is
not a result proven on yours.
