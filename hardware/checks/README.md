# Board checks

## Before any order: all of these, no exceptions
Rev A was ordered before step 2 had been run. It turned out clean, but only by luck of timing.

1. `python3 verify.py`: every pad against the schematic, and the ISA and Pi pinouts against separate tables.
2. **Electrical rules**: open `kicad/GlideISA.kicad_sch`, Inspect, Electrical Rules Checker. KiCad 8 and later: `kicad-cli sch erc`. Explain every message in this file. A new one stops the order.
3. **Design rules**: `kicad-cli pcb drc`, or Inspect in the board editor.
4. `firmware`: `check_pins.py`, so that the firmware and the board agree.
5. Compare JLCPCB's preview with the board: pin 1 of every chip, and the rotations in `docs/decisions.md`.
6. Say plainly, before paying, which of these has not been done.

## Electrical rules, rev A
Run on 29 December 2026 with KiCad 7.0.11, after the order: [report](erc-rev-A.rpt). Six messages, none of them a fault.

| Message | Why it is all right |
|---|---|
| Output and tri-state joined: IOR#, IOW# and RESET at U4 (3 warnings) | U4 can work in either direction, so KiCad warns. Its direction pin is wired to 3.3 V, so it only listens to the ISA bus |
| `DVDD` not driven (error) | Fed by the RP2354B's own regulator through the coil L1. KiCad does not follow power through a coil |
| `VREG_AVDD` not driven (error) | Fed from 3.3 V through R3, with C9. KiCad does not follow power through a resistor |
| Two power outputs joined: U6 and FLG03 (error) | FLG03 is only a mark in the drawing that says "this is powered". The regulator U6 says so already. Remove it in rev B |

It cannot tell whether timing, currents or part values are right. Only the board can.
