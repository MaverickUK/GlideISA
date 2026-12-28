# Glide ISA card, rev A

Untested prototype. 16-bit ISA card: RP2354B bus interface, Raspberry Pi Zero 2 W renderer, HDMI from the Pi.
KiCad 7 project; newer versions will offer to convert it.

## JLCPCB order settings
- 2 layers, 157.2 x 80.4 mm, 1.6 mm, green, ENIG. Bevel the edge by hand with fine wet paper.
- Leave the "Gold fingers" option off: Economic PCBA does not support it. Plain ENIG is fine for a prototype, but wears faster than hard gold.
- Keep ENIG: the gold parts of the logo are bare copper, and come out silver with HASL.
- For the order number, choose "Specify a location". The marker (JLCJLCJLCJLC) is on the back.
- Economic PCBA, top side only. Upload the Gerber zip, BOM and CPL.
- In the placement preview, check pin 1 on U1-U6, the direction of D1, and the polarity dot on L1. U1 pin 1 is at the bottom left (the corner without a full silkscreen bracket), and the dot on L1 is at the bottom, towards +1V1. The CPL rotations of U1 and L1 were corrected after the first JLCPCB preview.
- L1 (C42411119) must be this polarised part, or an exact equivalent. If it is out of stock, leave it off and hand-fit it.

## You solder
- J2: 2x20 2.54 mm header. Use a Pi Zero 2 W without a header. The Pi's component side faces outward, HDMI towards the bracket.
  A Zero 2 WH, with its header on top, will not fit: the pinout would be mirrored.
- J3 (SWD), J4 (USB), J5 (BOOT) are optional.
- Bracket: print GlideISA_bracket.3mf in PETG. Its two ears sit between the card and the Pi and replace spacers there. Fix them with two M2.5 x 8 screws and nuts through the Pi's right-hand holes. The Pi's header strip needs a 2.5 mm plastic spacer; a tall socket will not fit.

## GPIO map (RP2354B)
| GPIO | Signal | GPIO | Signal |
|---|---|---|---|
| 0-7 | ISA D8-D15 | 24 | SEL# (card addressed) |
| 8-15 | ISA D0-D7 | 25 | WAIT (high pulls IOCHRDY low) |
| 16-20 | SA0-SA4 | 29 | PI_DREQ, Pi GPIO24 |
| 21 | IOR# | 30 | PI_SYNC, Pi GPIO27 |
| 22 | IOW# | 31 | PI_READY, Pi GPIO17 |
| 23 | RESET (active high) | 32-39 | PI_D0-D7, Pi GPIO8-15 |
| 40 | PI_SOE#, Pi GPIO6 | 41 | PI_SWE#, Pi GPIO7 |
| 42 | PI_DACK, Pi GPIO25 | 46 | LED |

The data bytes are swapped at the pins: use DMA BSWAP or REV16.
Pi GPIO22 = SWCLK, GPIO23 = SWDIO, GPIO4 = RUN, so the Pi can program the RP2354B.

## Firmware rules
- Keep D0-D15 as inputs unless SEL# and IOR# are both low.
- Do not drive the Pi pins until PI_READY is high.
- Turn off the Pi's serial console: GPIO14 and 15 carry PI_D6 and PI_D7.
- Do not hold WAIT for more than a few microseconds, because it can delay memory refresh.
- Y1 is a low-cost crystal. Set PICO_XOSC_STARTUP_DELAY_MULTIPLIER=64.
- Every access must be 16-bit. IOCS16# is asserted in hardware for all 32 ports.

## Address
0x300-0x31F by default (JP1). JP2 0x320, JP3 0x340, JP4 0x240. Cut JP1 before closing another.
Only SA5-SA9 and AEN are decoded, so the block repeats every 0x400.

## First power-up
1. Before fitting the Pi, check for shorts from 5 V and 3.3 V to GND.
2. Power the bare card from a bench supply at 5 V with a current limit. Expect 3.3 V and about 1.1 V at C10.
3. Load firmware over SWD or USB, then test in a PC you can afford to lose, without the Pi.
4. Fit the Pi last. Never power it from its own USB socket while it is on the card.

The MCU core layout follows Raspberry Pi's RP2350B minimal reference design.
