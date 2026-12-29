# Switch test board

![The board](images/GlideSwitch_board.png)

Tries rev B's video part with real monitors before the whole card is ordered. 47 x 72.5 mm, 2 layers. **Not built yet.**

It is a copy of rev B's video corner: 50 parts in the same places, and the same HDMI, colour, sync and converter power tracks. So it also tests rev B's
layout, its mini HDMI socket and how far apart the VGA sockets are. New here: a 5 V input, a 3.3 V regulator and two headers.

## Use
1. Feed 5 V into **5V IN** (check + and GND: nothing protects against reversing them). Or fit a Pico on CONTROL and use its VBUS pin.
2. Pi or other HDMI source to **HDMI IN**: a mini HDMI lead. PC to **VGA IN**, monitor to **VGA OUT**.
3. **PICTURE** jumper: on = HDMI, off = PC. It works by hand, with no software.

| CONTROL | | | CONTROL |
|---|---|---|---|
| 1: 5 V | 2: GND | 3: SEL, high = HDMI | 4: VSYNC from the converter |
| 5: RESET, only ever pull low | 6: 3.3 V out | 7: converter data | 8: converter clock |
| 9: monitor ID data, **5 V** | 10: monitor ID clock, **5 V** | | |

Automatic switching: a Pico drives SEL (take the PICTURE jumper off), and changes it just after VSYNC.

## What to test, on every CRT and LCD to hand
- 640x480 at 60 Hz first: 25.175 MHz, against the converter's 25 MHz minimum. Then 800x600 at 60 Hz, and 640x480 at 75 Hz.
- PC picture with the board in between, against straight to the monitor: any blur or ghosts? Try the highest mode the PC uses.
- Going back and forth: how long does each monitor take?
- Picture shifted or no lock: try JP5 and JP6 (sync polarity).
- PC still sees the monitor's name (its ID lines go straight through).

## Checks, 29 December 2026
| Check | Result |
|---|---|
| Every pad against the schematic (`verify.py`) | 262 pads, 0 differences |
| Video corner against rev B (`verify.py`) | 50 parts, none moved; 0 video tracks changed |
| Electrical rules ([report](erc.rpt)) | 0 errors, 5 notes about the 74HC86 symbol |
| Design rules ([report](drc.rpt)) | Clean, apart from footprint libraries not loaded where it was run |

## Ordering (`jlcpcb`)
Upload the gerbers, then the BOM and CPL files. Top side only. J1, J2 and J3 are pin headers to solder by hand. U11 and C56 are left off.

**Not done, do before paying:**
- Compare JLCPCB's preview with the picture above: pin 1 of U7 (top right), U8, U9 and U10 (top left), U6's tab (right), J6, J7 and J8 facing outwards.
- Check stock of the MS9292 (C2874140) and TS5V330CDR (C2652482): both were low.

U7's and U8's rotations were checked against the JLCEDA/EasyEDA Official Library (https://easyeda.com, https://lceda.cn), which J6's pads also come from.

Made by `../rev-b/scripts`: `make_switch_board.py`, `make_switch_pcb.py`, `mend.py`, `sw_ground.py`, `mend.py ... ground`. From here on, edit it in KiCad.
