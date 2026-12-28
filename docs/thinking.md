# How we got here

The reasoning from the design conversation, December 2026. Figures marked ~ are estimates, not measurements.

## The path
1. **"Could a Pico 2 be a 3dfx card?"** Not alone: a Voodoo fills tens of millions of textured pixels a second. An ESP32 falls short too.
2. **Aim for Voodoo 2 speed.** That needs a real GPU or a large FPGA. The Pi Zero 2 W has a GPU, HDMI and memory for about the price of a small FPGA.
3. **PCI or ISA?** PCI is where the speed is, but it needs an FPGA to answer the bus in time. ISA suits an RP2354B, so ISA came first.
4. **Let the Pi do HDMI** instead of sending pictures back to the card. That saved parts and a high-speed connection.

## ISA against PCI
| | This card (ISA) | A PCI version |
|---|---|---|
| Bus speed | ~3-4 MB/s | ~100 MB/s |
| Triangles a frame at 30 fps | ~300-700 | Limited by the Pi, not the bus |
| Bus chip | RP2354B | FPGA (an iCE40 was considered), with a microcontroller or the Pi behind it |
| Reused from this project | | Command stream, Pi renderer, most of the driver |

An 8-bit ISA version is possible at ~1 MB/s and ~75-200 triangles a frame. It would not open up any more PCs worth having, as 3D games need a Pentium-class
machine anyway. This card may even work in an 8-bit slot with a firmware change; nobody has tried.

## Quake
Through a normal driver Quake needs ~1,500-3,000 triangles a frame, so ~3-14 fps over ISA, and Quake II is worse.
The better idea is a custom build from id's released source. The Pi holds the maps, textures and models and draws the scene;
the PC runs the game and sends only the camera, objects, lights and text. A few KB a frame, so 30 fps or more looks realistic. It needs no board change.

## Buying
- Assembled by JLCPCB: everything except the 40-pin Pi header, J3-J5 and the bracket.
- Bought separately: Pi Zero 2 W **without** a header, a 2x20 header, M2.5 x 8 screws and nuts, a microSD card, a mini-HDMI lead.
- Quotes seen, before delivery: £46 for 5 boards with 2 assembled, £74 with all 5. Two was the advice for an untested design.
- UK VAT is collected by JLCPCB at checkout. Orders under £135 should have no import duty.

## Other projects worth knowing
- [Glidulator](https://github.com/ElTentakel/Glidulator): Glide in software for DOS and Windows 9x. Its notes on what games expect are excellent. GPL.
- [3dfx's released Glide source](https://github.com/sezero/glide): the reference for behaviour. Its own licence.
- [nostalgic-glide-demo](https://github.com/efliks/nostalgic-glide-demo): a small DOS Glide program, good for testing.
