# Rev B: VGA in and VGA out

![The rev B card from the front, in black, with the Pi fitted](images/GlideISA_revB_front.jpg)

*A render in black. The colour is chosen when ordering. [With the clip-on cover over the Pi](images/GlideISA_revB_angle.jpg).*

**A design. Nothing here has been built, and it should not be ordered yet: see "Before ordering".**
Rev A's files in `../kicad` and `../jlcpcb` are untouched.

## What it does
The PC's VGA card plugs into VGA IN and the monitor into VGA OUT. Normally the picture goes straight through.
For a 3D game, switches connect the Pi's picture instead. With the firmware not running, the PC's picture is shown.

Pi HDMI > short ribbon > J6 (mini HDMI) > U7 MS9292 (HDMI to VGA) > U8 colour switch, U9 sync switch > VGA OUT.
The monitor's ID lines go straight across, so the PC sees the real monitor.

## New RP2354B pins
| GPIO | Use | | GPIO | Use |
|---|---|---|---|---|
| 26 | Monitor ID data (5 V) | | 44 | Converter data |
| 27 | Monitor ID clock (5 V) | | 45 | Converter clock |
| 28 | Converter's vertical sync, to switch between pictures | | 47 | Picture: low = PC, high = 3D |
| 43 | Converter reset (only ever pull low) | | | |

All of rev A's pins are the same, so rev A's firmware fits. It leaves the switch on the PC's picture. The firmware for the switch is not written.

## Jumpers
JP1 to JP4 set the I/O address: 2-pin headers now, not solder pads. Fit **one** jumper, never two (two join a pair of the decoder's outputs).
With none fitted, the new pull-up R22 keeps the card off the bus. The headers are soldered by hand, like J3 to J5.

| Jumper | I/O address |
|---|---|
| JP1 | 0x300 (normal use) |
| JP2 | 0x320 |
| JP3 | 0x340 |
| JP4 | 0x240 |

JP5 and JP6 invert the 3D picture's horizontal and vertical sync. JP7 (SDA) and JP8 (SCL) join the converter to the monitor's ID lines.
JP9 hands the converter to an outside controller. JP5 to JP9 are solder pads, all open. U11 and C56 are not fitted.

## Fitting the Pi
- The Pi Zero 2 W goes on with its components facing outward and its header on its underside.
- **Never power the Pi from its own USB socket while the card is in the PC.**

The board does not carry these notes or the address table. They must go in the printed instructions. Each jumper still has its address beside it.

## Other changes from rev A
All three 5 V contacts are used. The Pi lies along the top edge. J3, D1 and the RP2354B's parts have moved.
The Glide ISA logo is 8% smaller, which leaves 4.6 mm between it and a clip-on cover for the Pi.

## Checked, 29 December 2026 (KiCad 7.0.11)
| Check | Result |
|---|---|
| Board against schematic, every pad (`checks/verify.py`) | 642 pads, 0 differences |
| ISA contacts against a separate table | 39 used, 0 wrong |
| Firmware pins (`check_pins.py`) | 41, 0 wrong |
| Electrical rules ([report](checks/erc-rev-B.rpt)) | 2 errors and 3 warnings, all explained for rev A in `../checks/README.md`. 5 notes that the 74HC86 symbol differs from the library |
| Design rules ([report](checks/drc-rev-B.rpt)) | Nothing unconnected, no clearance faults. What is left is printing cut at pads and the board edge, and footprint libraries not loaded where it was run |

## Before ordering
- **Build and test the switch board first** (`../switch-board`). Not known: whether the MS9292 works at 640x480 at 60 Hz (25.175 MHz, against its 25 MHz minimum) and what it does with sync polarity.
- **Mini HDMI socket** (the switch board tests it): its pads come from the JLCEDA/EasyEDA Official Library (https://easyeda.com, https://lceda.cn), not the maker's drawing. Check against a real part.
- **Bracket:** needs a new one with two VGA cut-outs. The present one does not fit. Check both sockets fit an ISA slot opening.
- **Ribbon:** mini HDMI at both ends, over the top edge. Check its height in a closed case.
- **Parts list, placement file and gerbers** have not been made, and JLCPCB's preview has not been compared. Check stock: the MS9292 and TS5V330C were low.
- Most tracks were laid by an autorouter. The colour lines are short (12 to 31 mm) but not matched to 75 ohms. Have them looked over.

## How it was made
`scripts`: `make_sch.py` draws the sheet from rev A's; then `make_footprint.py`, `place.py`, `route.py` (Freerouting 1.9.0), `finish.py partial`, `mend.py`, `finish.py`, `touch_up.py`, `jumpers.py`, `mend.py` (signals, then ground).
They pass files through `/tmp`, and `autorouter.ses` is the routing used. **From here on, edit the board in KiCad:** running them again would overwrite it.
