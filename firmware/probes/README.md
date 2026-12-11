# Probes — throwaway bring-up diagnostics

These three sketches are **not product firmware**. They are minimal
isolation tests written during bench bring-up of the Channel B
(solenoid) drive. Each one strips the build down further so a fault
can be assigned to the shield, the wiring, or the main firmware with
no ambiguity. Flash one, observe, flash the real firmware back
(`../milker_uno_r4/`). None of them has BLE, interlocks, or any
safety behavior — never leave one on the board for actual use.

All three hold Channel A fully off and park the pins exactly as the
old firmware did (spec 003 corrected this: the Renesas pinMode resets a prior latch, so product enables go low first and directions are written after pinMode), and all three
drive Channel B with plain digital writes — no PWM timer involved.

| Sketch | What it does | What it proves |
| ------ | ------------ | -------------- |
| `channel_b_probe` | Toggles D11 HIGH 5 s / LOW 5 s forever. Nothing else. | If the solenoid coils click every 5 s, the shield, wiring, and coils are good and any drive fault lives in the main firmware. If they stay silent, no firmware can fix it — the fault is in the shield's B stage or the coil wiring. |
| `sense_probe` | Same 5 s toggle as `channel_b_probe`, plus prints the shield's Channel B current-sense pin (A1) over serial at 1 Hz. | Whether the output stage actually delivers current to the coils, readable without listening for clicks. Comparing its A1 readings against the full firmware's isolates whether the full firmware environment kills the B output. (A1 is a shield-driven sense output; the product firmware never reads it — it is used here only as a diagnostic.) |
| `manual_probe` | Nothing cycles. Serial commands only: `1` = Channel B on, `0` = off, `a` = print the A1 sense reading now. After each `1`/`0` it waits 300 ms for coil current to settle and prints state + A1 on one line. | Manual, cause-and-effect-on-one-line bisection: the operator decides exactly when the channel changes state and sees the current evidence immediately. This is a historical bisection probe; manual suction/blow selection was proven 2026-12-11 and product release timing is the open item (see `../../TODO.md`). |

Serial for `sense_probe` and `manual_probe` is 115200 baud over USB.
