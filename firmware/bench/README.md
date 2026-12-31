# Test programs for a Raspberry Pi Pico 2 and a BB48R

They run the card's own firmware (`../src`) on a Pico 2, which has the same chip in a smaller case.
**The Pico 2 programs have so far run only in an emulator of the chip**, with the Pi played by a model. The BB48R ones have run for real.

| Program | Needs | Shows |
|---|---|---|
| `pico2_self_test.uf2` | A Pico 2, nothing else | The firmware works on a real chip, and how fast it answers |
| `bb48r_self_test.uf2` | An Olimex RP2350-PICO2-BB48R. The wires to the Pi may stay on | The same for the ISA side only. [What it showed](../../docs/status.md#the-isa-side-on-a-real-chip) |
| `pico2_link.uf2` | Pico 2, Pi Zero 2 W, 16 wires, a monitor | The Pi takes the card's data fast enough, draws it, and sends pictures back |
| `bb48r_link.uf2` | The same with an Olimex RP2350-PICO2-BB48R in place of the Pico 2 | The same, on the card's own pins (GPIO29 to 42) |

All are in [`prebuilt/`](../../prebuilt). It must be a Pico **2**. A first-generation Pico will not run them.

## 1. Self-test
1. Take the Pico 2 out of any breadboard. **Nothing may be connected to its pins.**
2. Hold BOOTSEL while you plug it into a PC with USB. A drive appears. Copy `pico2_self_test.uf2` to it.
3. The LED flickers for two seconds, then the test runs for about eight. LED on = all good. Blinking = something failed.
4. For the figures, open the Pico's serial port and press a key: Thonny, PuTTY, or `screen /dev/ttyACM0`. The speed setting does not matter.

One half of the chip runs the card's firmware. The other half plays the PC on the same pins, and then the Pi, with the Pi's own code (`pi/src/link.c`).

What it cannot show: the bus buffers, the board, and a real PC's or Pi's timing.

`bb48r_self_test.uf2` uses GPIO0 to 28 of the BB48R, so nothing but the Pi's wires may be connected. Load `bb48r_usb.uf2` again afterwards to play games.

## 2. Link test
Both boards need header pins. Keep the wires short, 10 cm if you can, and connect everything with the power off.

| Signal | Pico 2 | Pin | Pi Zero 2 W | Pin |
|---|---|---|---|---|
| D0 | GP0 | 1 | GPIO8 | 24 |
| D1 | GP1 | 2 | GPIO9 | 21 |
| **Ground** | GND | 3 | GND | 25 |
| D2 | GP2 | 4 | GPIO10 | 19 |
| D3 | GP3 | 5 | GPIO11 | 23 |
| D4 | GP4 | 6 | GPIO12 | 32 |
| D5 | GP5 | 7 | GPIO13 | 33 |
| **Ground** | GND | 8 | GND | 9 |
| D6 | GP6 | 9 | GPIO14 | 8 |
| D7 | GP7 | 10 | GPIO15 | 10 |
| SOE# | GP8 | 11 | GPIO6 | 31 |
| SWE# | GP9 | 12 | GPIO7 | 26 |
| DACK | GP10 | 14 | GPIO25 | 22 |
| DREQ | GP11 | 15 | GPIO24 | 18 |
| READY | GP12 | 16 | GPIO17 | 11 |
| SYNC | GP13 | 17 | GPIO27 | 13 |

With a **BB48R** the wires go elsewhere: [picture and list](wiring-bb48r.svg). Do not run the Pico 2 programs on it: they use pins that its extra memory and pull-ups are on. [Run on a real one](../../docs/status.md#the-link-on-real-wires).

Each board has its own USB power. **Do not connect 5 V or 3.3 V between them.** The second ground wire is worth having.

1. On the Pi, once: `./install/setup.sh --card`, then restart it (`sudo reboot`). This frees the pins for the link and starts `glide_pi`.
2. Copy `pico2_link.uf2` to the Pico 2, as above, and open its serial port.
3. A floor with crates and coloured lights appears on the monitor. Every few seconds there is a line like this:

       ok       6.8 MB/s (ISA needs 4)   picture back: 3 of 3 right   blocks sent again: 0   60.0 frames/s

`LOOK` instead of `ok` means one of the four figures is not right. If nothing gets through, it says which wires to check.
A block sent again now and then is only a sign of long wires: damaged data is noticed and never drawn.
Below 4 MB/s, see whether `glide_pi` says `card link: SMI` when it starts (`journalctl -u glide_pi`). If not, it is reading the pins one at a time.

`./install/setup.sh --undo` puts the Pi back.

## 3. DOS games through the wires
`bb48r_usb.uf2`, for the BB48R only, takes a game's stream from [DOSBox on a Mac](../../tools/dosbox/README.md#on-a-mac-live) over USB and passes it to the Pi with the card's own firmware. Same wires as above.
Hold BOOTSEL while you plug the board in, and copy the file to the drive. If the Mac shows no drive, `picotool load -x bb48r_usb.uf2` does the same.

## Building
As for the card ([firmware/README.md](../README.md)), with `-S bench`. `-DQUICK=1` makes the tests short, for an emulator.

`card.h` includes the card's `main.c` whole. The only differences are the pins, and what stands in for the ISA side (`bench_pins.h`).
