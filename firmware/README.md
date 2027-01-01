# Glide ISA card firmware 0.3.1

For the rev A card (RP2354B). **Not yet run on real hardware.**

## What it does
- Takes 16-bit writes from the ISA bus into a 256 KB buffer, using PIO and DMA.
- Answers register reads with a fixed delay, stretching the cycle with IOCHRDY.
- Passes the data to the Pi over the 8-bit link in 512-byte blocks.
- Has a test mode that checks the bus without a Pi.

It does not understand Glide commands: that is the Pi renderer's job (`../pi`).

## Loading it
J4 has no power pin, so power the card from the 5 V bench supply (or the PC).
1. Connect J4 (D-, D+, GND) to a USB lead. Leave the lead's 5 V wire unconnected.
2. A blank RP2354B appears as a USB drive. Copy `glide_isa.uf2` to it.
3. To load again later, short J5 (BOOT) while you power up.
SWD on J3 works too. Later versions can be loaded by the Pi on the card: [pi/flash](../pi/flash/README.md).

LED: slow blink = running, no Pi. On = Pi ready. Fast blink = the PC sent too much and data was lost.

## First test in a PC, without the Pi
Run `ISATEST` from DOS (286 or later). For another address, use `ISATEST 320`, for example. It checks the ID,
every data line, and two seconds of streamed data with a checksum, then shows the speed.

## Ports (offset from the base, 16-bit only)
| Offset | Read | Write |
|---|---|---|
| 0x00-0x0E | The picture coming back, 16 bits at a time. 0 when there is none | Command stream, whole dwords |
| 0x10 | ID, 0x4733 | Control: 1 reset, 2 test mode, 4 clear error, 8 flush; token in bits 15-8 |
| 0x12 | Firmware version | - |
| 0x14 | Status: 1 Pi ready, 2 overflow, 4 empty, 8 test mode; last token in bits 15-8 | - |
| 0x16 | 16-byte units consumed, modulo 65536 | - |
| 0x18 | Buffer swaps done, modulo 65536 | - |
| 0x1A | Scratch | Scratch |
| 0x1C, 0x1E | Test mode: sum, low and high. Otherwise 0x1C = 16-bit words of the picture made ready since the reset, modulo 65536 | - |

Rules for the driver:
- Control writes finish when Status shows the same token. Use a new token each time, and wait for it before the next one.
- Count what you send. Never have more than 256 KB sent but not yet consumed: the card does not hold the bus to stop you.
- Never read more of the picture than 0x1C allows. After a reset, read the port eight times: up to four words of an earlier picture may be left in it.
- A reset tells the Pi to drop any half-received command, so start every session with one.

## Pi link
1. The Pi raises PI_READY (GPIO17).
2. When DREQ (GPIO24) goes high, it reads exactly 512 bytes from GPIO8-15. For each byte: SOE# (GPIO6) low, sample, SOE# high.
   Dword 0 is a header: check in bits 31-16, reset flag 15, sequence 14-8, number of data dwords (1-127) in 7-0.
   The check is the 32-bit sum of all 128 dwords, taken with a check of 0, with its two halves XORed. The data follows, then zeros.
   The reset flag marks the first block after the PC reset the card.
3. It raises DACK (GPIO25), waits for DREQ to go low, then lowers DACK.
4. It pulses PI_SYNC (GPIO27) once for each finished buffer swap, never while PI_READY is low: the card does not count those, and the driver waits for every one.
5. To send something back, the Pi holds SWE# (GPIO7) low while idle. The card answers with a block whose header says 0 data dwords. The Pi raises SWE#, then DACK, and waits for DREQ to go low:
   the data lines are now its own. It sends 1025 dwords, lowest byte first: byte on the lines, SWE# low, SWE# high. Dword 0 is a header: check in 31-16 (made as above), number 15-11, data dwords 10-0.
   It lets go of the lines and waits for DREQ to go high, which means the piece arrived whole. Then it lowers DACK and waits for DREQ to go low. If DREQ does not come, it drops PI_READY and starts again.

If PI_READY drops part-way through a block, its data is sent again. Hold PI_READY low for at least 10 ms on start-up. The Pi does the same to have a damaged block sent again, before it raises DACK.

Changed in 0.3.1: notices a Pi that has lost its power. Early RP2350 chips read an undriven pin as high (erratum E9), whatever their pull-down does.
Changed in 0.3: the way back.
Changed in 0.2: blocks have a header, so a pause in the middle of a command is safe, and each is sent by one DMA.

## Building
    git clone --depth 1 -b 2.1.1 https://github.com/raspberrypi/pico-sdk && git -C pico-sdk submodule update --init lib/tinyusb
    PICO_SDK_PATH=$PWD/pico-sdk cmake -S . -B build -G Ninja && ninja -C build

## Tests on a Raspberry Pi Pico 2
[bench/](bench/README.md): a self-test that needs nothing else, and a test of the link with a real Pi on wires.

## Tests (on a PC)
    python3 tests/sim_isa.py                                  # after building: PIO code against a modelled ISA bus
    gcc -o /tmp/ts tests/test_stream.c src/stream.c && /tmp/ts # buffer and Pi handshake
    python3 tests/test_dos.py                                 # ISATEST.COM on an emulated CPU (pip install unicorn)
    python3 tests/check_pins.py ../hardware/checks/net.xml                       # pin map against the KiCad netlist (kicadxml format)
The bus timing in `sim_isa.py` is a model, so check IOR#, IOW# and IOCHRDY with a scope or logic analyser on the first board.
