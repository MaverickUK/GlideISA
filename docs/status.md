# Status

Last updated 1 January 2027.

| Part | Version | Tested how | Not yet tested |
|---|---|---|---|
| Board | Rev A | Electrical rules ([run after ordering, no faults](../hardware/checks/README.md)), design rules, every pad against the schematic, ISA and Pi pinouts against separate tables | Never built |
| Bracket | 1 | Fit against the board model | Never printed or fitted |
| [Pi cover](../hardware/pi-cover/README.md) | 1 | Fit against models of the Pi and the rev B card | Never printed or fitted. How warm the Pi gets under it |
| Firmware | 0.3.1 | **On a real chip, the BB48R's: [the whole ISA side](#the-isa-side-on-a-real-chip)**, with the chip playing the PC as well. PIO code against a modelled ISA bus; buffer and Pi handshake, both ways; the whole firmware in an emulated chip, with the [Pico 2 test programs](../firmware/bench/README.md) | Real bus timing |
| Pico 2 test programs | 1 | In an emulated chip (rp2350js, with corrections): all checks pass, three firmwares broken on purpose are caught, each link wire cut in turn gives a message naming it. `bb48r_link` and `bb48r_self_test` have run on a real BB48R ([link](#the-link-on-real-wires), [ISA side](#the-isa-side-on-a-real-chip)) | A real Pico 2 |
| Pi renderer | 0.40 | 105,694 pixel checks on a software GPU, 31 of the recordings and the frame log, 116 of the [start-up animation](#the-start-up-animation), 135 of the [raised speed](#overclocking-the-pi), the older ones repeated with 2x, T-buffer and four samples; pictures of 0.12 compared with a software Voodoo; the link with lost clocks and wrong bits. **On a real [Pi Zero 2 W](#first-run-on-the-cards-own-pi-a-zero-2-w) and a [Zero W](#first-run-on-a-real-pi-a-zero-w)**: the checks of 0.13, and Quake recordings, and on its HDMI with [Quake and GTA](#dos-games-on-this-desk-drawn-by-the-real-pi) | The real card on any Pi |
| DOS driver | 0.21 in `prebuilt`; the newest code needs renderer 0.36 | 278,654 checks against a pretend card; its own code, and [whole demos of Quake with a pretend card](#the-night-to-1-january-2027-what-the-pi-remembers), timed on a real Pentium; Quake with 0.21 in DOSBox, the others with earlier ones; the real OVL on an emulated 386 sends the same bytes as the PC build; the GTA, Extreme Assault, Redguard, Burnout and Archimedean Dynasty demos, Tomb Raider, Quake, 3dfx's tests and other programs run on it in DOSBox ([table](compatibility.md)) | Any real PC. Other games |
| Windows driver | 0.21 | The real DLLs under Wine (0.17 to 0.21 only compiled; the code after 0.21 in the same start, sharing, Direct3D and answer tests, 21 of them, with a [test build](../driver/windows/README.md) that calls the virtual card), acting as Windows 98: the Outlaws, Turok, Need for Speed II SE, Quake II, Unreal Tournament, Die by the Sword, POD, Carmageddon 2 and Half-Life: Uplink demos and several programs ([table](compatibility.md)), and start, crash and sharing cases. The DLLs load on [real Windows 95](#first-run-on-a-real-old-pc-a-packard-bell) and find no card, as they should | A game on real Windows, any full game |
| Direct3D (`ddraw.dll`) | 0.4 | **On real Windows 95, with a pretend card: [the eight test scenes](#windows-95-for-the-first-time)**. Under Wine: the Incoming, Carmageddon 2, Tomb Raider II, Jedi Knight, Motocross Madness and Shadows of the Empire demos play; eight test pictures compared with Wine's own Direct3D ([details](compatibility.md#direct3d)) | A real game on real Windows, the card. DirectX 6 and later are not covered |
| Settings programs | 0.1 | 150,084 checks that the drivers read what the programs write; `GLIDMIND.EXE` in DOSBox in four colour depths, repeated on 30 December after a fix to its save question; `GLIDESET.EXE` and `GLIDEISA.CPL` under Wine as Windows 98. All of it was repeated on 30 December with the overclocking sliders: both programs' 12 checks pass, and again on 31 December with four drawing resolutions and on 2 January with the VGA, EGA and CGA styles. Both programs run on a [real PC](#first-run-on-a-real-old-pc-a-packard-bell) | On a real PC: the mouse in DOS, `/16`, `/8` and `/4`, large fonts, `GLIDEISA.CPL` |
| Experiments (`--lab`, `--web`) | – | 758 frames unchanged with all off; 72,028 checks of the sums; frame generation against real frames ([results](experiments.md)); the web page in Chrome. All of it [on a Pi Zero W](#first-run-on-a-real-pi-a-zero-w), the page over Wi-Fi; the effects on a Zero 2 W too. The page's game name and screenshot button on the Zero 2 W, with Quake and GTA played through the wires, in Chrome. [Night in GTA](mods/README.md) on the Zero 2 W, from a recording and in play | Wi-Fi while reading a real card |

## Open questions, most important first
1. **Can the Pi read its pins fast enough?** On wires, yes: [6.8 MB/s with the Pi's SMI hardware](#smi-the-pis-hardware-reads-the-pins), with everything running. ISA needs up to 4. Not yet tried with the card itself.
2. **How fast are real games on a real PC?** DOSBox does not imitate ISA speed. GTA's byte counts below are encouraging.

## First run on a real old PC: a Packard Bell
30 December 2026. No card yet. Started from a floppy image in an FDD Synth Duo, as drive A:.

| | |
|---|---|
| Processor, memory | Pentium MMX (Intel, family 5 model 4 step 3), 200 MHz by its owner's account, 72 MB |
| 3D card | A Voodoo 2, to compare ours with later. GLQuake on it: `timedemo demo1` **42.3 frames a second** at 640x480 in 16 bits. Quake's own software drawing: about 36, probably at 320x240, from memory |
| System | Windows 95 OSR2 (4.00.1111 B), desktop 800x600 in 16 bits |
| Addresses for the card | All four are free: 300h, 320h, 340h, 240h. The card can keep its first choice |
| A read from an empty ISA port | 1.26 microseconds, 8-bit, with a memory manager running. It says little about the card's 16-bit writes: those need the card |
| `WINCHECK.EXE` | Windows loads our `glide2x.dll`, `glide.dll`, `opengl32.dll` and `ddraw.dll` (driver 0.18), not its own, and all of them notice that there is no card |
| `GLIDMIND.EXE`, `GLIDESET.EXE` | Both run. `GLIDMIND` started the first time with no switches, and its preview takes a few seconds to change, the T-buffer the longest. No lettering is cut off in Windows. Not tried: the mouse in DOS (no driver loaded) |

**`PCCHECK.COM` 1 hung** at the processor test, where it waited for the PC's clock without a limit. Version 2 limits those waits, shows each step, and does not read the time stamp under a memory manager. It ran to the end, with the clock running. So the time stamp is the likely cause, not proven: version 1 may have run in a DOS window. The speed was not measured then; it was on 31 December, [below](#what-it-costs-the-processor).

## First run on the card's own Pi: a Zero 2 W
30 December 2026. A bare Pi Zero 2 W Rev 1.0, no monitor, with the Zero W's SD card moved over (32-bit system, Linux 6.18, Mesa 26.2.8), renderer 0.13.

| Check | Result |
|---|---|
| `test_render` on the GPU | 91,086 checks, 0 failed |
| `test_lab`, `test_link` (a model of the card) | 72,028 checks, 0 failed; pass |
| Heat and power after the report | 46 °C, not throttled |
| **Reading the card's pins** | **5.2 MB/s with nothing else running, about 4.3 while Quake is drawn** |

**Read one at a time, the pins are the tightest part.** ISA brings 3 to 4 MB/s, and blocks also need checking and answering, so little is left over. [SMI](#smi-the-pis-hardware-reads-the-pins) has since solved this.
One pin read takes 61 ns, and each byte needs two: one to fetch it, one to give the card its 40 ns to change it. The processor's clock governor makes no difference.

| Quake, frames a second | Temple | Demo 1 | Demo 2 |
|---|---|---|---|
| **Nothing added** | **107.6** | **62.1** | **221.2** |
| `BUMP=2` | 90.4 | 55.3 | 102.6 |
| `DETAIL=2` | 97.9 | 58.2 | 157.6 |
| `AO=2` | 59.5 | 44.0 | 67.0 |
| All three | 51.2 | 36.3 | 51.0 |
| `BETWEEN=1` (the game's own frames are counted) | 17.8 | 11.6 | 38.6 |

About three times the Zero W. Demo 1 needs 80 KB a frame, so at 3 MB/s ISA allows about 37: with nothing added, **the Pi is faster than the bus**. Frame generation is still too slow in the heavier scenes.
Picture settings on the simple demo scene, ms a picture: nothing 5.2, bloom 8.7, FXAA 9.7, cel shading 11.5, 4 samples 11.6, `AUTHENTIC=1` 13.0, depth of field 15.0, `SCALE=2` 16.0, T-buffer 20.4. Only the T-buffer misses 60 a second.
Not tried: HDMI, the real card, the 64-bit system.

### On a monitor
30 December 2026, over the Pi's own HDMI, at 640x480 and 60 Hz. The Pi found the monitor when the cable went in, without a restart. Peter saw the scenes play. By the Pi's own count:

| Held to the monitor's 60 a second | Frames a second |
|---|---|
| Quake: temple, `demo1`, `demo2` | 49.8, 44.8, 59.6 |
| Start-up animation | 47 |

### The ISA side on a real chip
31 December 2026, `bb48r_self_test.uf2` on the BB48R, which has the card's own chip. One core runs the card's firmware, the other plays the PC on the same pins, on an 8.33 MHz bus. Three runs, the same each time:

| | Measured | Needed |
|---|---|---|
| IOCHRDY low after IOR# falls | 40 ns | 80 at the most |
| Data ready after IOR# falls | 146 ns | IOCHRDY holds the PC until then |
| Data lines let go after IOR# rises | 73 ns | under 400, the test's own limit |
| Shortest IOW# pulse that still works | 26 ns | ISA gives 180 |
| 3,000 registers written and read, 3.9 MB of data, other cards' addresses, the reset button | all right | |

**Not shown:** the bus buffers, the board, and a real PC. Both sides run on one chip and one clock, so signals arrive cleaner and more in step than they will in a slot.

### The link on real wires
30 December 2026. An Olimex BB48R (RP2350B, the card's type of chip) ran the card's own link firmware on the card's own pins, with 16 jumper wires to the Zero 2 W. [How](../firmware/bench/README.md). No ISA side, no monitor.
**It worked the first time**: textures, a scene at 53 to 55 frames a second with the tests in between, and every picture sent back was right. No block had to be sent again.

| How the Pi waits between bytes | MB/s, checks and answers included | Blocks sent again |
|---|---|---|
| A second read of the pins (as in 0.13, and still there with `--link-pins`) | 3.8 to 4.2 | 0 |
| "Next byte" signal written 8 times | 4.1 to 4.6 | 0, in 29 s |
| 7 times | 3.9 to 4.6 | 0, in 29 s |
| 6 times | 5.0 to 5.1 | 0, in 8 s only |
| 4 times | 0.5 | 347 |
| A delay in the processor | 0.4 at best | 323 and more: the signal leaves the processor late |

So this way is right on ISA's limit. Repeating the signal gains about 10%, but its pause gets shorter when the chip is busy, while a second read always waits long enough: **keep the second read**.

**Tried and dropped: a new byte at both edges of the signal**, so that every read counts. It needs a changed pin program on the card.
- Reading the byte from *before* the edge takes about 100 ns a byte instead of 187. But now and then the chip holds a read up, and then it catches the next byte. While Quake was drawn, 5 to 35% of blocks came whole, and holding each byte 13 to 73 ns longer on the card did not help.
- Reading the byte from *after* the edge needs a pause again. The shortest that was safe while drawing gave 4.9 MB/s with little to spare, or 4.2 to 4.4 with some.

So software that reads the pins one at a time ends at about 5 MB/s.

### SMI: the Pi's hardware reads the pins
30 December 2026, on the same wires. SMI is a parallel port inside the Pi's chip, and the card already has its pins wired. The card's firmware is unchanged.

| | One pin read at a time | SMI, 80 ns a byte |
|---|---|---|
| Speed with a scene drawn, checks and answers included | 3.8 to 4.2 MB/s | **6.7 to 6.8 MB/s** |
| `--link-speed`, nothing else running | 4.7 to 5.2 MB/s | 9.6 to 9.8 MB/s |

In a run of 2.5 minutes, for one of them with all four cores kept busy, 27 of 27 pictures came back right and 6 blocks were sent again. 50 °C, not throttled.
Single blocks also came whole at 48 ns a byte, and not at 40. 80 leaves room for the card.

What it took, for whoever changes `pi/src/gpio.c`:
- **SMI drives the data lines low whenever it is idle or full.** That is against the card's outputs, and the noise made the card skip or repeat whole blocks, which the check of a block cannot see. So SMI has the lines only during a transfer.
- **Linux can stop a program in the middle of that**, so the Pi's DMA does the whole block by itself.
- While the GPU draws, even the DMA is sometimes late. The card then misses the first pulse, and the bytes are one place too far on: they are moved back, and checked again.
- Changing SMI's speed too soon after the start lost a byte in about 1 block of 1,300. Eight reads of a register before it cured that.

Refusing 284 good blocks on purpose, without SMI, brought back the same block each time: the sending again itself is sound.
SMI needs root, which the service has: it came up with SMI by itself after a restart of the Pi. Without it, or if four blocks in a row are damaged at both speeds, the Pi reads the pins one at a time and says so. That was tried with SMI set too fast.
Not tried: SMI on a Zero W or on a 64-bit system, and the real card. The lines were not looked at with an oscilloscope.

## First run on a real Pi: a Zero W
29 and 30 December 2026. A Pi Zero W Rev 1.1, bare, no monitor, Raspberry Pi OS Lite 32-bit (trixie), Mesa 26.2.8, renderer 0.13.
**This is not the card's Pi.** The Zero 2 W has the same type of GPU, but a much faster processor with four cores.

| Check | Result |
|---|---|
| `setup.sh`, `test_setup.sh`, `test_flash.sh` | Pass |
| `test_lab` | 72,028 checks, 0 failed |
| `test_link` (a model of the card, not a real one) | Pass |
| `test_render` on the real GPU | 91,086 checks, 0 failed, with 2x, T-buffer and four samples too |
| `--link-speed` | 6.2 MB/s, with nothing else running. The Zero 2 W is slower at this: 5.2 |
| Web page over Wi-Fi, every setting, while a scene plays | Works |
| Texture packs, `DUMP`, `ENLARGE` | Work |
| `setup.sh --card`, then a restart | `glide_pi` starts by itself, ready about 2 minutes after power on this slow Pi. With no card it now uses 7% of the processor (34% before) |
| `setup.sh --undo` | Puts the start-up files back exactly as they were |
| Heat and power after the benchmarks | 51 to 55 °C, not throttled |

The address sanitizer does not work on this Pi, not even on an empty program, so the tests ran on it without. With it, they ran on a PC (a Mac, in a 64-bit Linux), together with 300 damaged recordings of Quake: no crash and no memory error.
Not tried: HDMI, the real link, the statistics overlay by eye. The comparison with a software Voodoo has not been repeated since 0.12.

### Quake
Three scenes of 80 to 100 frames, recorded from our DOS Quake with LibreQuake's levels in DOSBox, and played as fast as the Pi can. Frames a second:

| | Temple | Demo 1 | Demo 2 |
|---|---|---|---|
| Before the speed-ups of 30 December | 23.4 | 14.7 | 48 |
| **Nothing added** | **34.5** | **21.9** | **75.8** |
| `BUMP=2` | 30.3 | 20.2 | 68.7 |
| `DETAIL=2` | 30.6 | 20.3 | 68.4 |
| `AO=2` | 26.2 | 18.3 | 46.1 |
| All three | 24.3 | 17.2 | 42.2 |
| `BETWEEN=1` (frame generation; the game's own frames are counted) | 6.7 | 4.2 | 15.4 |

These are the faster of two runs. They still vary by about 10%.
In the temple, FXAA, 4 samples, bloom, depth of field, cel shading, `AUTHENTIC=1` and `SCALE=2` each give 25 to 31, and the T-buffer 12.
**The processor is the limit here, not the GPU**: in demo 1, about 39% of its time goes to the GPU driver, 20% to `glide_pi`, 14% to Linux, 10% to copying memory.
The speed-ups: `glide_pi` tells the GPU driver only what has changed, works out a corner that several triangles share once, and turns 16-bit textures into 32 bits with a table. **The pictures did not change**: 819 pictures from the three scenes, with ten sets of options, and 732 from random command streams are the same as before, bit for bit, on a software GPU. The one change is meant: relief from bump mapping now fades out far away.
Demo 1 sends 80 KB a frame, so ISA would allow about 37. The Zero 2 W is fast enough for that.

### Without a game
| 640x480 | ms a picture. 60 a second needs 16.7 |
|---|---|
| 500 triangles, a busy ISA frame | 6.4 (3.4 of them processor) |
| 3,000 triangles | 15.5 (12.3 processor) |
| 10,000 triangles | 42.3 (34.9 processor) |
| One 256x256 texture changed each frame | 10.1 (7.0 processor, 8.6 before) |
| Demo scene, nothing added | 5.9 |
| `COLOR=16`, dithered, no filter | 9.2 |
| FXAA, bloom | 10.4, 10.1 |
| Cel shading | 12.3 |
| `STYLE=VGA`, `CGA` (renderer 0.40; cel shading took 11.1 in the same run, nothing added 5.0) | 11.3, 10.3 |
| 4 samples (`AA=MSAA`) | 12.5 |
| `AUTHENTIC=1` | 13.6 |
| Depth of field | 15.9 |
| `SCALE=2` | 16.9: just too slow |
| T-buffer: too slow | 21.3 |

### What it showed, and a software GPU did not
- The Pi's driver does not have `GL_OES_standard_derivatives` in OpenGL ES. It has the same thing in desktop OpenGL, so `glide_pi` changes to that for bump mapping, detail textures and ambient occlusion.
- Its GPU has few registers. A shader that needs more is accepted, and then **what it should draw is missing**. The first bump mapping did this, and bumps together with detail textures, which only Quake showed. Both are smaller now.
- With `AA=MSAA`, cut-outs (fences, leaves) near the limit came out partly see-through. Fixed.
- The 16-bit look had a few colours one step off. Fixed.
- Frame generation is still far too slow here: 6.7 frames a second in the temple. The sums take a third of the time they did (demo 1: 462 to 140 ms a frame), and the frames are as good, to within 0.02 dB.

## Reading the picture back
Some games copy the picture back into the PC (`grLfbLock` for reading, `grLfbReadRegion`). It works in simulation since firmware 0.3, renderer 0.9 and driver 0.11, all three together.
**The link turning round has only been simulated.** It uses the Pi's write strobe (`PI_SWE#`), which nothing used before. Watch it on the first board.

1. The driver sends `GS_READ` with a rectangle. The Pi reads it from the GPU as 565.
2. The Pi pulls `SWE#` low. The card answers with a block that has no data, lets go of the eight data lines, and lowers DREQ. Only then does the Pi drive them.
3. The Pi sends 4 KB pieces, each with a check. A damaged one is sent again.
4. The card gives the pixels out at the stream port, and says in a register how many are ready. An empty port gives zeros: it never holds the PC's bus.

A 640x480 picture is 614 KB: an estimated 0.2 to 0.3 seconds at 2 to 3 MB/s. So the driver keeps a copy of both pictures, follows what the game writes directly, and fetches only when triangles or a clear have changed one.

| | Full pictures fetched |
|---|---|
| Tomb Raider, opening the inventory | 1 (the game asks 6 times) |
| Redguard, opening the menu | 3 |
| Outlaws, for as long as the menu is open | 2 (the game asks twice a frame) |
| Archimedean Dynasty, opening the mission text | 1, and two single rows (the game asks for 280 rows) |

None of the other games tried read the picture while playing. One that did so every frame would be slow: `READBACK=0` in `GLIDEISA.CFG` turns it off, and reads are black again.
The depth buffer cannot be read, and gives black.

## Grand Theft Auto runs in DOSBox
The official 3dfx demo, unchanged, with our `GLIDE2X.OVL` in its folder. Its own DOS/4GW Professional loaded our driver, and the Pi renderer
drew the city, traffic and text correctly, by eye, over 526 frames. No damaged commands. 512x384.

| KB a frame, median (busiest tenth) | 0.4 | 0.5 |
|---|---|---|
| Triangles, state and textures | 3.7 (6.6) | 3.0 (4.5) |
| Text and score, drawn straight to the screen | 6 (79) | 0.1 (2) |
| Total | 15 (81) | 3 (11) |

The two columns are separate drives through the same start of the game, so small differences mean nothing. The big one does: GTA draws the same text again
every frame, and since 0.5 the Pi keeps it, so the PC only names what has not changed. At 3 MB/s the bus is no longer the limit here; the processor is.
Not checked: sound, a long session, leaving the game cleanly, or a pixel comparison with a real Voodoo. No log was written in this run, as DOSBox was stopped from outside.

## Quake runs in DOSBox, with and without the card
Our own DOS build of id's source ([games/quake](../games/quake/README.md)), with free LibreQuake levels. The Glide version draws through the real
`GLIDE2X.OVL`; the software one uses VGA. The scenes match by eye. Monsters and the gun look a little darker in Glide.

![Software on the left, Glide on the right](quake-comparison.jpg)

What each frame needs at 640x480, and the most the bus could carry at 3 MB/s, before and after driver 0.4:

| Scene | 0.3, KB a frame | 0.4, KB a frame | Bus limit 0.3 | Bus limit 0.4 |
|---|---|---|---|---|
| Demo 1, a very detailed level full of monsters | 158 | 78 | 19 fps | 37 fps |
| Demo 2 | 41 (busiest tenth 67) | 31 (40) | 58 fps | 80 fps |
| Demo 3 | 29 (60) | 19 (35) | 82 fps | 122 fps |

Busiest tenth of a walk through each LibreQuake level, KB a frame:

| Level | m1 | m2 | m3 | m4 | m5 | m6 | m7 | m8 |
|---|---|---|---|---|---|---|---|---|
| 0.3 | 50 | 78 | 48 | 54 | 60 | 93 | 82 | 79 |
| 0.4 | 29 | 36 | 26 | 34 | 33 | 55 | 43 | 43 |

**These are limits of the bus, not frame rates** ([what the processor has to do](#what-it-costs-the-processor)). The processor may well be slower. LibreQuake's levels are not id's, so these are a guide only.

Two changes did it:
- **A second texture unit.** A wall and its light map go in one pass. This alone saved 9 to 13% in the demos.
- **Packed triangles.** Corners are sent as differences from the last one, and corners already sent are reused. This works for every game. Checked by packing
  six older Quake recordings again and unpacking them with a separate decoder: all 10.9 million triangles came back exactly the same.

## What it costs the processor
Every speed-up in one table: [the performance record](performance.md).

A Pentium waits while it writes to an ISA port, so bus time is processor time too. The driver's own work comes on top. Driver 0.15 was written to keep that small:
corners that triangles share are worked out once, and slow instructions (float compares, float to integer, multiplications) are avoided.

Clocks for each triangle, counted on the real files in an emulator with a simple model of a Pentium (`tools/speed`, `driver/dos/tests/count.py`):

| | 0.14 | 0.15 |
|---|---|---|
| Glide, triangles that share corners | 1,231 | 571 |
| Glide, loose triangles | 1,569 | 1,088 |
| Direct3D, sharing corners, with `ddraw.dll` | 2,328 | 823 |
| Direct3D, sharing corners, moved into place by `ddraw.dll` | 3,351 | 993 |
| Direct3D, loose triangles, half of them facing away | 1,539 | 1,159 |
| OpenGL walls, one texture, with `opengl32.dll` | 1,665 | 1,100 |
| OpenGL models, with `opengl32.dll` | 2,778 | 1,198 |

**Driver 0.21, 31 December 2026: less work for the Packard Bell.** Measured on the PC itself (Pentium MMX, 199 MHz, MS-DOS mode) with `tools/speed/pc`: the driver's own source,
with a pretend card that only counts. So waiting for the bus is not in these times, and no game or real card has been timed yet. The table is of the versions during the work; the finished 0.21 differs from the last by its number only.

| Clocks, measured | 0.20 | Now | |
|---|---|---|---|
| A triangle that shares corners | 805 | 614 | -24% |
| A loose triangle | 1,931 | 1,143 | -41% |
| A wall of five corners, with its texture | 3,381 | 2,748 | -19% |
| The same with a light map | 3,729 | 3,203 | -14% |
| A wall whose texture is moved, see below | 3,576 | 3,696 | +3%, for 31% fewer bytes |
| A column one pixel wide, as in Blood | 3,185 | 1,642 | -48% |
| Going back to a palette the Pi knows | 6,680 | 897 | -87% |
| Recognising a 64x64 texture that has not changed | 26,494 | 13,618 | -49% |

- **This PC seems to have no second-level cache.** Reading a line that is not in the processor takes 28 clocks, from 128 KB to 4 MB alike, and writing it 66 to 73. So the driver's tables were made small.
  Triangles that share corners take 12.1 bytes instead of 11.8 for it. On PCs with such a cache this should do no harm; that has not been measured.
- **With 16 KB of a game's own data read between two walls** the new driver is 7% slower (8,868 and 9,530 clocks): the tables then come from memory each time. With 8 KB it is 8% quicker.
- **Lines are read before they are written**, by an instruction of its own: Watcom drops a read whose value is not used, `volatile` or not. Writes that miss the cache went from 57 a wall to 1.
- **The code for a corner lies together** in `draw.c`. Spread out, 5.6 reads of code a wall missed the cache, which cost about 200 clocks.
- **Fewer bytes for repeated textures.** Quake counts a wall's texture from the middle of the level, which often does not fit the short form. The driver now moves such a shape by whole repeats, which looks the same.
  The same frames drawn again with `tools/speed/redrive.c`: Quake `demo2` 9.93 to 6.91 MB (-30%), a walk 12.16 to 11.00 (-10%), `demo1` 16.86 to 16.49 (-2%); Tomb Raider, GTA and Blood within 0.4%.
  Of 330 pictures 276 are identical, and in the worst one 0.008% of the values are more than 16 of 255 apart. On the PC, 106 bytes a wall instead of 154.
- **1/w in steps** (`GS_K_STEPS`): sent to 1 part in 8,192, twice as fine as a Voodoo's depth buffer. **The Pi needs renderer 0.26 before a driver with this is used; an earlier one draws none of the packed triangles.**
  With the line above, against 0.20: Quake `demo2` -33%, the walk -13%, `demo1` -10%; two Tomb Raider recordings -7% and -8%, GTA -2%, Blood -0.2%. Every triangle of Tomb Raider and GTA is the same but for that rounding.
  Pictures of the start of seven recordings and of play in Tomb Raider, GTA and Blood: at most 0.041% of a picture's values are more than 16 of 255 apart, scattered single pixels. The PC's time did not change measurably.
  On the Zero 2 W, renderer 0.26 draws streams of both drivers alike, 57 frames a second in Quake's busiest scene and 200 in Tomb Raider. Not yet tried through the wires or the card.
- **Estimates for this PC with the card**, at 3.5 MB/s, which is not measured: our driver and the bus together take about 35 ms a frame in Quake's busiest scene (42 with 0.20), 8 to 10 in ordinary ones, 8 to 11 in Tomb Raider,
  1.5 in GTA and 48 in Blood (67). The game's own work comes on top: GLQuake with the Voodoo 2 took 24 ms a frame for everything.
- **The bus's gap setting is not worth using.** Intel's bridges of that time (82371, data sheet 290550, page 33) force a gap of 3.5 bus clocks after a port write, and this PC adds one.
  Without the added one, an 8-bit write to an empty port took 1.131 instead of 1.189 microseconds, and 4 bytes 3.425 instead of 3.474.

**After 0.21, 31 December 2026: the busiest code in assembly.** `driver/dos/src/corner.h` works out and sends a corner, for the layouts Quake and most games use. Not yet in `prebuilt`. Measured on the same PC in the same way:

| Clocks, measured | 0.21 | Now | |
|---|---|---|---|
| A triangle that shares corners | 616 | 530 | -14% |
| A loose triangle | 1,136 | 933 | -18% |
| A wall of five corners, with its texture | 2,737 | 2,291 | -16% |
| The same with a light map | 3,124 | 2,543 | -19% |
| The same, with 8 KB of a game's own data between | 4,917 | 4,141 | -16% |
| The same, with 16 KB | 9,880 | 8,728 | -12% |
| A wall whose texture is moved | 3,778 | 2,819 | -25% |
| A column one pixel wide | 1,640 | 1,413 | -14% |

- **It sends exactly what 0.21 did**: seven recorded games give the same bytes. `test-ovl` compares it with the C code, and its new scenes run every instruction of it.
- **What a corner needs of each table now fits one cache line of 32 bytes**, so with 16 KB of a game's data between two walls the driver is no longer slower than 0.20 (8,868).
- **The C code for the less usual layouts must stay away from it.** In between, it pushed the busy code out of the cache: 15 to 23 reads a wall, 400 to 540 clocks, which ate the whole gain.
- **Remembering 128 corners instead of 32** saves 3% of the bytes in Quake's `demo1`, but costs 20 to 44% more clocks a triangle on this PC. It stays at 32.
- **Not tested:** the Windows driver with this (it only compiled), the wires, the card, and any game timed on the PC.
- **GLQuake on Windows also goes through `opengl32.dll`**, which now costs more than the Glide driver under it: 521 to 618 clocks a triangle against 393 to 520, in the emulator's model.

Whole games, in DOSBox at a fixed number of instructions a second, without waiting for the bus:

| Our DOS Quake, `timedemo` | 0.14 | 0.15 |
|---|---|---|
| Demo 2 | 20.3 fps | 31.1 fps |
| Demo 3 | 36.3 fps | 54.7 fps |

Estimates for a 200 MHz Pentium at 3 MB/s, taking 1,000 clocks a triangle, `ddraw.dll` included. The game's own work is not in there:

| A frame of | Triangles | KB | Our code | Waiting for the bus | Together |
|---|---|---|---|---|---|
| Shadows of the Empire | 444 | 8 | 2 ms | 3 ms | 5 ms |
| Motocross Madness | 1,218 | 35 | 6 ms | 11 ms | 17 ms |
| Incoming | 1,444 | 29 | 7 ms | 10 ms | 17 ms |

The model assumes that everything is in the cache, so a real PC is slower: 1.2 to 1.3 times in most of the measurements above. The speed of the bus with our card has not been measured.

- Packing saves 15 to 50 bytes a triangle, 5 to 17 microseconds of waiting, for one or two microseconds of work.
- Finding out that a 640x480 picture has not changed takes 3 ms, and longer for reading it from memory. Sending it takes 200 ms.

**Shapes the Pi remembers, 31 December 2026, an experiment: `SHAPES=ON` in `GLIDEISA.CFG`, off by default.** For Quake's monsters, weapons and items. The PC sends a strip of a model's corners once, and after that only its number,
where the model stands and how light each corner is; the Pi (renderer 0.28) does the rest and makes ordinary triangles of it (`GS_SHAPE` in `glide_stream.h`). `opengl32.dll` knows a strip again by a checksum of its corners. Not in `prebuilt`. Walls, water, sky and particles [came later](#the-night-to-1-january-2027-what-the-pi-remembers).

| Measured on the Packard Bell, `tools/speed/pc` GLSPEED, our OpenGL layer and driver together | Off | On |
|---|---|---|
| A model's corner, 4% of them new | 939 clocks | 188 clocks |
| A wall | 3,662 clocks | 3,655 clocks |

- **Bytes a frame**, two levels of LibreQuake played by an automatic player: 33.2 to 24.4 KB and 36.1 to 24.9 KB (-26 and -31%), textures included.
- **The list holds 65,535 shapes**, and then starts again. With half of that it filled up within a level: new corners fell from 6.9 to 4.7% and from 5.6 to 3.5% in those two levels. It takes 1.25 MB of the PC's memory, only with `SHAPES=ON`.
- **Estimate**: with 4,000 such corners in view, about 15 ms a frame of the processor's time and 3 ms of the bus's. The test's models are made up; real Quake is timed below.
- **Pictures**: of 80 frames from both ways of playing, 76 are alike but for at most 130 pixels on edges; three more differ in when a message was shown, and in the last the two games had drifted apart. The renderer's test compares shapes in view with the PC's own triangles exactly.
- **Peter's second game**, played by hand in DOSBox with LibreQuake: 21.1 to 12.8 KB a frame without textures, 33.5 to 18.7 in busy frames. Of 12 pairs of pictures none differs by more than 3 pixels.
- **Real Quake on a real PC, with a card that is not there** (Pentium MMX 200, `timedemo`, no sound; the driver waits as long as a bus of 3.5 MB/s would, which is an estimate, and the Pi is taken to keep up): demo1 40.7 to **49.0** frames a second, demo2 45.0 to **52.1**, demo3 36.7 to **42.6**. Without the wait demo1 goes from 50.1 to 60.9.
- **It needs memory, and Quake used to take too much.** Our Quake asked for 24 MB, which that PC does not have free (it has 72, but a DOS program gets far less there), so it did not start. With `-mem 20` or `16` it ran, but some textures, and at 20 the shapes too, no longer fitted, and nothing said so. Figures from such runs are too good: things were missing.
  Now Quake tries how much it can have and leaves 8 MB for textures and shapes: 13 MB for itself on that PC, with all textures and shapes there. The figures above are from that. If something does not fit, `GLIDEISA.LOG` says so (with `LOG=1`).
- **The Zero 2 W** needs 1.5 to 2.3 ms a frame more: 62 and 134 frames a second in the two recordings, was 73 and 167.
- **Peter's own game**, two minutes in DOSBox through the BB48R and the wires, recorded as a demo and replayed both ways: 17.1 to 9.9 KB a frame without textures (-42%), 30.8 to 16.9 KB in busy scenes. 98.8% of the corners had been sent before, about 96.6% if only every third frame had been drawn.
- Not yet: the card, Windows (Wine crashes where the tests ran), or any game other than Quake.

**After 0.21, 31 December 2026: less to send for games with a z-buffer.** In any ordinary view 1/z follows from 1/w along a straight line. The driver finds that line by itself, sends it once (`GS_DEPTHLINE`), and then leaves out every 1/z that is on it, a second 1/w that is the same as the first, and the place of a corner that comes again with another texture position or shade (`GS_K_FROMW` in `glide_stream.h`). Not yet in `prebuilt`.
**The Pi needs renderer 0.31 before such a driver is used; an earlier one draws none of these triangles.** All of this is simulated or counted, except where the Zero 2 W is named. The Packard Bell timed it later: a triangle with depth from 1/w takes 505 to 1,008 clocks, with a z-buffer 544 to 938, with fog as well 862 to 1,424.

- **Carmageddon 2**, 1,570 frames of a race drawn again: triangles 58.8 to 42.3 KB a frame, everything 78.7 to 62.3 KB (-21%).
- **Clocks a triangle**, counted on an emulated Pentium with the bus at 57 clocks a byte (3.5 MB/s, an estimate). `tools/speed/dos.py`, and `direct3d.py` after a few frames of warming up:

| | Before | Now | |
|---|---|---|---|
| Z-buffer and a fog value of its own (Carmageddon 2): smooth mesh, shaded mesh, small pieces | 1,400 / 1,648 / 2,358 | 1,225 / 1,399 / 1,835 | -13%, -15%, -22% |
| Z-buffer: the same three | 993 / 1,273 / 1,655 | 919 / 1,080 / 1,428 | -7%, -15%, -14% |
| Through Direct3D: grid, loose, fans of five | 1,279 / 2,041 / 2,268 | 1,149 / 1,852 / 2,017 | -10%, -9%, -11% |
| Depth from 1/w (Quake, GTA, Tomb Raider, Blood): bytes unchanged | 849 / 1,133 / 1,637 | 851 / 1,137 / 1,644 | +0.2 to +0.4% |

- **No gain without perspective.** Where every corner has the same 1/w nothing is on a line, and it costs 16% until the driver gives up. It looks again after 32 frames, then 64, up to 256.
- A corner counts as on the line within half a step of a Voodoo's depth buffer, so shadows and marks that a game puts 3 steps nearer keep their own 1/z. Very near the camera, where rounding could be more than 2 steps, 1/z is always sent.
- Pictures: 48 made-up scenes the same with and without it; in six frames of the race at most 139 of 307,200 pixels differ, single ones along edges where two surfaces meet. The real DLL on an emulated 386 sends the same as the PC build in 60 more scenes.
- On the Zero 2 W both recordings of 300 frames play in the same time, 15 times each, and the last picture differs in 15 pixels.
- No Direct3D game has been recorded with it: the demos used before are no longer here. The Windows DLLs were built, not run in a game.

### The night to 1 January 2027: what the Pi remembers
All of this is in the source and not in `prebuilt`. It **needs renderer 0.34 or later** ([0.36 since the next morning](#need-for-speed-ii-se-a-third-fewer-bytes)); an earlier one leaves things out of the picture. The card has still not been in a PC: "pretend card" means that the driver waits as long as a bus of 3.5 MB/s would, an estimate.

**Real Quake on the Packard Bell** (Pentium MMX 200, `timedemo`, 640x480, no sound, pretend card, the Pi taken to keep up), frames a second. GLQuake on that PC's Voodoo 2 gave 42.3 for demo1.

| | demo1 | demo2 | demo3 |
|---|---|---|---|
| `SHAPES=OFF`, now | 41.1 | 45.9 | 38.6 |
| `SHAPES=ON`, the evening before | 49.0 | 52.0 | 42.5 |
| **`SHAPES=ON`, now** | **116.6** | **131.2** | **110.1** |
| Bytes a frame: off, on | 17,500, 6,988 | -, 6,420 | -, 6,920 |

What is left in demo1 is mostly Quake itself: of 1.7 million clocks a frame, 0.7 go on reading the demo file, which play does not do. What the Pi now remembers or works out, only with `SHAPES=ON` (`glide_stream.h` has each command):
- **Walls** (`GS_WALL`): a wall's corners go once, then 2 bytes a frame, whichever way the game looks at it. Water's wobble and the two moving skies are worked out on the Pi from one or four numbers a frame. Particles go as a place and a size.
- **Monsters' light** (`GS_LIGHTS`): Quake lights a model from a table of 162 directions. The table goes once, and then one number for each strip.
- **Letters and other still things**: 2 bytes each while they do not move, in all OpenGL games.

And for every game, with or without that:
- **Settings by number** (`GS_SET`): going back to a texture or a blending costs 2 bytes, and the triangles before and after stay in one command.
- **Only the changed part of a texture** is sent again, such as the light of a flickering lamp.
- **Blood's columns and rows**, one pixel wide, go as what changed since the last one: 3 to 5 bytes instead of 20. Its recording went from 99.8 to 29.7 MB, 27.6 KB a frame standing still instead of 97, with 40 pictures identical. On the Packard Bell a column takes 515 clocks instead of 1,008. Driver and bus together: about 20 ms a frame instead of about 50, worked out.
  Blood itself, playing its own demo through the BB48R and the wires: 22 to 59 frames a second, where it was 7. The other games' recordings give the same bytes as without this.

| KB a frame, simulated | Before | Now |
|---|---|---|
| LibreQuake demo1, demo2, demo3, `SHAPES=ON` | 15.6, 13.1, 9.1 | 8.3, 5.6, 5.3 |
| Tomb Raider, two recordings drawn again, all of it | 25.2, 36.0 MB | 21.3, 30.6 MB |
| GTA, the same | 3.37 MB | 2.94 MB |
| Quake II demo, `SHAPES=ON` | 25.4 | 24.5 |

**Mistakes found and mended.** The first three were there before tonight:
- **A lost "frame done", which could stop the 3D** (renderer 0.35). When a block arrives damaged, the Pi drops its READY line for 12 ms to get it again. A frame finished in those 12 ms was never counted by the card, but the driver waits for every one: closing a game could take minutes and end in "The card did not finish", and after three the 3D would have stopped. The real card would have done the same. Seen once in Quake and once in Blood. With one block in 100 damaged on purpose, over the real wires: 2 of 8,379 lost before, 0 of 32,207 now, with 496 blocks sent again. The card's firmware needs no change.
- **The driver could lose patience during the start-up animation**, when the Pi takes about 6 seconds over a game's first picture. It counted 6 million port reads, which on a quick bus may be only 2 or 3 seconds (worked out), and then the 3D stopped for good. Now it goes by the PC's clock: 15 seconds.
- A wall that the edge of the view cut so that it began with a long sliver could vanish: the driver judged which way it faced from the sliver alone.
- Two walls in the same place pushed each other out of the list for ever, so they were never remembered and could flicker against their light map (Half-Life, Quake II).
- Forsaken refused our Direct3D: [it expects Windows' two software renderers in the list before the card](compatibility.md). Now they are there. Carmageddon 2's Direct3D version sends the same bytes as before, as far as it runs in the emulation; the other Direct3D games have not been tried again with this.
- After 16,383 walls, two or three levels, every wall went to the wrong place.
- A block lost on the way to the Pi took everything after it in the command along. Now it costs only what was in it.
- Two checks were wrong themselves: a Windows test still expected an older `PISPEED=FAST`, and the DOSBox link gave up waiting much sooner than a real PC would.

**The Zero 2 W** draws recordings at 80, 234 and 224 frames a second (LibreQuake demos 1 to 3), 79 (Carmageddon 2), 160 (Half-Life), 266 (GTA) and 44 (the busiest part of Blood, 41 before). The bus brings less than that in all of them.

**How it was tested**: 259,622 driver checks; the real OVL on an emulated 386 sends the same bytes as the PC build in 171 scenes; 105,667 renderer checks; 2,358 checks of `opengl32.dll`'s code, driver and renderer together against the same scene sent the long way (`cd driver/opengl && make test`), and thousands more random scenes; Windows, 21 of 21 tests with the test build. Mistakes planted on purpose were caught. New: real recordings with damage put in at random, over 6,000 plays, never made the renderer take a wrong step (`pi/tests/damage.c`); and the link's test now counts the "frame done" signals.
**On real wires**: LibreQuake's three demos with `SHAPES=ON`, 963 frames each at 30 to 46 a second, and Blood, all with the newest driver. With the renderer restarted in the middle of a game, the game waits 15 seconds, goes on without a picture and ends by itself; the next game is normal. The pictures are right by eye.
**Not tested**: the card, Windows on a real PC, and `SHAPES=ON` in a game other than Quake, Quake II and Half-Life: Uplink (those two under Wine). It stays off until it has run with the card.

### Need for Speed II SE: a third fewer bytes
1 January 2027, in the source and not in `prebuilt`. **The Pi needs renderer 0.36 before this driver is used**; an earlier one misreads the triangles. Nothing here has run with the card.

The game covers almost every pair of triangles with one whole texture. Such a corner's place in the texture is always 0 or 255, and now costs no bytes (bit 5 of byte 2, under `GS_PACKED` in `glide_stream.h`).

| | Before | Now |
|---|---|---|
| KB a frame, a recording drawn again, standing still | 65.0 | 44.2 |
| KB a frame, driving, under Wine | - | 45.7 typical, 49.6 in busy frames |
| Clocks a triangle, whole-texture pairs, emulated Pentium, bus at 3.5 MB/s | 1,775 | 1,364 |

- An older driver sent about 101 KB. The work of the days before had already brought that to 65.
- **Only this game gains.** Tomb Raider's recording shrinks by 0.1%; GTA's and Quake's do not change. Other kinds of triangle cost at most 0.3% more clocks.
- Pictures: two frames compared, old and new, identical.
- **The Pi was then the limit, not the bus**, until [renderer 0.38](#many-textures-on-one-sheet). The Zero 2 W drew this game's recording at 31 to 32 frames a second, before and after: one processor core was fully busy with about 1,350 drawing calls a frame, nearly one for every two triangles. 46 KB would take the bus about 13 ms, the Pi took 31.
  Two ideas were tried and do not help: Mesa's second thread (32.3 frames a second with and without), and drawing triangles with the same texture together where that cannot change the picture (1,346 calls would become 1,198, as the game draws from back to front).
- Tests: 259,772 driver checks; the real OVL sends the same as the PC build in 201 scenes; 105,679 renderer checks; 2,358 OpenGL checks; 21 Windows tests; a mistake planted in the renderer was caught; damaged recordings for 140 seconds without a fault.

### Windows 95 for the first time
1 January 2027, on the Packard Bell (Windows 95 OSR2, Pentium MMX), from a floppy image sent over USB. Our `glide2x.dll` and `ddraw.dll`, the test build that calls a pretend card, so no card and no port was used.

- The Glide test and all eight Direct3D scenes ran to the end, one after the other, and the log shows nothing wrong.
- What they sent, 207 KB, is the same byte for byte as under Wine, apart from the program's name: Windows 95 gives it in capitals. So Wine has been a fair stand-in for these.
- Not shown by this: the real port driver under Windows, speed, and any real game. Those need the card, or a game on that PC.

### Many textures on one sheet
1 January 2027, renderer 0.38. Another texture means another drawing call, and that costs the Zero 2 W's processor about 13 microseconds: 1,400 calls of two triangles take 18.8 ms, the same triangles in one call 2.2. So small textures that stay the same are copied to one sheet of 1024x1024, and triangles with different ones go together (`render.c`, "many textures on one sheet").

Need for Speed II SE on the Zero 2 W, as fast as it can, nothing shown:

| | Before | Now |
|---|---|---|
| A recording, standing still | 31 frames a second | 82 |
| A recorded drive of 1,545 frames | 32 | 88 |
| Typical frame in that drive | 32.1 ms | 10.6 ms |
| Frames slower than 33 ms | 27% | 0.3% |
| Drawing calls a frame | 1,371 | 145 |

- **The renderer decides by itself.** A game must change texture 100 times a frame, its triangles must stay inside their textures, and at least 70% of the changes must be saved. Blood passes the first two but its light keeps making new textures: after a trial it is drawn as before, which costs it 2% over 1,800 frames. GTA, Tomb Raider, Forsaken and Half-Life: the same speed as before, within 1 to 2%.
- **Pictures**: three frames on the real Pi differ by at most 2 of 255 in 0.4% of the values. 204 random pictures in the tests, with textures that change, repeat, overlap or do not fit, differ by at most 1.
- Not with mipmaps, 4 samples or the experiments, where every texture goes by itself as before. So Need for Speed with 4x multisampling is as slow as it was.
- Seen so far only with recordings. Over the real wires: Quake, which does not use it, as before.

### Carmageddon 2 through Direct3D
1 January 2027, driver code only, no change to the stream. Both versions of the demo were raced under Wine, then six frames of the Direct3D race, recorded call by call, were played into the old and the new `ddraw.dll` on the emulated Pentium. The game itself has not run on real Windows; the driver has, [with the test scenes](#windows-95-for-the-first-time).

- **The bytes had already gone.** With today's Glide driver the Direct3D version sends 42 KB in a typical racing frame and 66 in the busiest tenth; the 3dfx version 36 and 70. They were two different drives, so this is about level. The older figures were 91 and 62.
- **The processor is now the larger half.** The game gives its meshes as loose triangles, two to six at a time. Four corners in ten are copies of one just before, a texture is set 200 to 300 times a frame, and half the triangles are flat shaded, which took the long way meant for clipping.
- **Now** `ddraw.dll` reads the game's corners where they are, makes a repeated one ready once, keeps flat triangles on the quick way, and passes on only the texture when nothing else changed.

| Frame | Triangles | Processor before | Now | Bus, unchanged | Together, before and now |
|---|---|---|---|---|---|
| 200 | 2,824 | 19.6 ms | 16.7 | 13.1 | 32.7, 29.8 ms |
| 400, the busiest | 2,598 | 23.7 | 17.7 | 15.6 | 39.3, 33.3 |
| 600 | 1,980 | 19.5 | 14.9 | 13.0 | 32.5, 27.9 |
| 800 | 1,220 | 12.4 | 9.1 | 6.7 | 19.1, 15.8 |
| 1000 | 1,093 | 10.8 | 8.0 | 6.1 | 16.9, 14.1 |
| 1200 | 1,110 | 10.9 | 8.0 | 6.2 | 17.1, 14.2 |

Both drivers together at 200 MHz, by a simple model that leaves out waiting for memory, and the bus at 57 clocks a byte. **The game's own work comes on top and is not known.** 30 frames a second leave 33 ms for everything, so the busiest frames will not reach it.

- Checks: the six frames and the eight test scenes send the same bytes as before. So do 29,000 random triangles without flat shading or without fog. With both, a triangle facing away now sets its transparency before it is thrown away; four pictures drawn from such streams are identical. The 21 Windows tests pass. `d3dcompare.sh` was not run again, as the scenes' streams are the same.
- `tools/speed/direct3d.py` has a shape like it, "meshes in pieces": 2,300 to 1,891 clocks. Shared corners 729 to 684, loose triangles 994 to 942, fans unchanged (processor only).
- Textures narrower than 8 to 1 were read past the end of their rows. They are stretched now; three sizes checked pixel by pixel.

### Triangles too small to see
1 January 2027, driver code only, no change to the stream. **All of it from recordings and the emulated Pentium: no game has run with it on a real PC.**

The Pi colours a pixel if its middle lies in the triangle. A triangle that lies between the middles shows nothing, and distant models have many: 11 to 18% of the triangles in Carmageddon 2's busy frames. The Glide driver now leaves out most of them, for every game, DOS or Windows.

| Recording | Bytes |
|---|---|
| Need for Speed II SE, two recordings | -13.3%, -0.1% |
| Quake: demo 1, a walk, demo 2 | -10.6%, -4.0%, -0.5% |
| Half-Life: Uplink | -7.3% |
| Carmageddon 2, Direct3D and 3dfx | -4.2%, -2.9% |
| Blood | -1.0% |
| Tomb Raider, Tomb Raider II, Forsaken | 0 |

| Carmageddon 2, Direct3D, frame | Processor, before and now | Bus | Together |
|---|---|---|---|
| 400 | 17.7, 16.8 ms | 15.6, 14.1 | 33.3, 30.9 ms |
| 600 | 14.9, 14.9 | 13.0, 12.7 | 27.9, 27.6 |
| 1000 | 8.0, 7.8 | 6.1, 5.8 | 14.1, 13.6 |
| 2400 | 17.3, 16.4 | 13.1, 11.6 | 30.4, 28.0 |
| 3000 | 20.2, 19.4 | 15.4, 14.2 | 35.6, 33.6 |

- **The look at a small triangle costs time too**, so a game that gains nothing (Tomb Raider's corners are on whole pixels) stops looking after 64 of them, until its next frame. Ordinary triangles take 3 to 4 clocks more, about 0.5%.
- It is off with `AA=MSAA` or `TBUFFER` and with any `SCALE` but 1, where the Pi draws finer and such a triangle can show.
- Tried and left out: the same look earlier, in `ddraw.dll`. It gained nothing in busy frames and cost up to 0.4 ms in the others.
- Checks: 15,262 random triangles that touch no middle, 10,093 of them left out, and not one that does touch one, worked out a second way in the test. 20 frames of nine recordings drawn from the old and the new bytes: 18 identical, and in two of Need for Speed 176 of 921,600 values are off by 1 of 255. The eight Direct3D test scenes send the same bytes as before, so `d3dcompare.sh` was not needed again. The DOS, OVL, OpenGL and Windows tests pass.

**Triangles hidden behind others** were tried next, and left: [finding them costs more than sending them](hidden-triangles.md).

### Recording a game, and a log of its frames
1 January 2027, renderer 0.37: [what it does](../pi/README.md#finding-out-what-a-game-did). On the real Zero 2 W: Quake in DOSBox, through the BB48R and the wires, recorded from the page, downloaded (7 MB, 963 frames) and played again whole. 46 MB of Need for Speed recorded and downloaded at 2.7 MB a second, the same byte for byte. Tried: a full disk, an SD card that cannot keep up, a game that breaks off in the middle of a command, and names that lead out of the folder.
Not yet: the PC's own figures, such as how long the driver waited for the bus, and a graph on the page.

## Three more commercial demos
Extreme Assault (DOS), Outlaws and Turok (Windows) run with the virtual card. [Details](games.md), and [what they showed up](compatibility.md).

## Drawing larger than the game asks
31 December 2026, renderer 0.30. `SCALE=800`, `1024` or `2` in `GLIDEISA.CFG`, or "Resolution" on the web page. The PC sends nothing more; the Pi draws the same corners on a larger picture, and the HDMI output changes to match. By default it is the size the game asks for, and the output now follows that too: before, a game at 800x600 was shown shrunk to 640x480.

Zero 2 W, a recording of Quake at 640x480, as fast as it can, nothing shown, frames a second:

| Drawn at | Plain | 4 samples | Bloom and vibrance |
|---|---|---|---|
| The game's 640x480 | 206 | 90 | 109 |
| 800x600 | 141 | 59 | 71 |
| 1024x768 | 93 | 37 | 46 |
| 1280x960, shown at 1024x768 | 67 | 25 | 34 |

On its HDMI, with a monitor that has these sizes, the output changed each way while the recording played, 60 frames a second at every size. A recording changed to say 800x600 got that size by itself. Not tried: a game that really runs at 800x600, or changes size as it plays. Text and menus are enlarged, not redrawn.

### The Pi's firmware stops answering
31 December 2026 and 1 January 2027, on the Zero 2 W. Now and then the Pi's own firmware answered nothing any more. HDMI output then cannot start, the card's data is read the slow way, and Mesa's drawing times out, until a restart. **One cause is found, and mended in renderer 0.39.**

**The cause:** each time the renderer started for the card, it asked the firmware for 4 KB of memory that stays in one place, for the DMA. About ten minutes after the last such request, asking again stops the firmware about every other time. Why is not known: the firmware is closed, and its own log (`vclog`) says nothing about it.

**The cure:** the renderer asks once after the Pi starts, notes the address in `/run/glide-smi`, and uses the same 4 KB at every later start. They are never given back.

How it was shown, with the kernel noting every request to the firmware:

| Done | Times | Firmware stopped |
|---|---|---|
| Ten minutes of a renderer that plays a recording, then the old request by itself, no renderer starting | 1 | 1 |
| The same ten minutes, then renderer 0.39 started | 6 | **0** |
| Right after each of those six, the old request by hand | 6 | 3 |
| Whole starts of 0.38, one after the other | 1,073 | 0 |
| The old request without a pause, also while the graphics go off and on | 143,000 | 0 |
| The old request once, 0 to 40 ms after the graphics went off | 1,400 | 0 |
| Five minutes of a recording, then the old request | 2 | 0 |
| Ten minutes with no renderer running, then the old request | 2 | 0 |

The last two rows are too few to say anything.

**What is left:**
- The one request after the Pi starts. It normally comes within seconds, and no hang has been seen there. If the first start for the card came much later, the old risk would be there that once.
- All three hangs seen on 1 January before the search (between 09:47 and 09:51, at 12:11 and at 12:38) had this request as the first without an answer. **Three on 31 December may be something else.** Two came just after Linux had asked for another processor speed, so `glide_pi.service` keeps the processor at full speed, as the quick start does. In the third, at 22:15, the whole Pi went away during the second of two recordings and came back by itself; thirty more plays did not repeat it.
- Days of use without a hang.

With the firmware stopped, an ordinary restart waits for ever. `sync`, then `echo b | sudo tee /proc/sysrq-trigger`, works.

## Windows: 3dfx's test programs and GLQuake
Run under Wine set to Windows 98, with the real DLLs and a virtual card. No damaged commands in any of them.

3dfx's 35 test programs, stress tests, a 1997 screen saver, id's Windows GLQuake and Chocolate GLQuake. [Full table, with pixel comparisons against a software Voodoo](compatibility.md).

![Windows GLQuake on Glide ISA](quake-windows.jpg)

Not checked: real Windows, sound, or a comparison with a real Voodoo.

## The DOSBox test
[nostalgic-glide-demo](https://github.com/efliks/nostalgic-glide-demo), built against 3dfx's headers, drawn by our driver and Pi renderer:
482 frames, 44,000 triangles, about 4.9 KB a frame, no errors. That is a very light scene, not a guide to games.

![Cube and torus](dosbox-demo.png)

## Known limits
- With `AA` or a larger drawing size chosen on the Pi's web page and not in `GLIDEISA.CFG`, the PC does not know that the Pi draws finer, and leaves out [triangles too small to see](#triangles-too-small-to-see) at the game's own size. Specks of distant models can then be missing.
- The PC cannot read the depth buffer back. Reads give black.
- `grAlphaControlsITRGBLighting`, detail textures, smoothed edges and split even/odd mipmaps are accepted but do nothing.
- All 5 V comes through one ISA contact (B3). B29 and D16 are spare: add a wire if the Pi reports low voltage.

## Starting quickly, and losing power safely
30 December 2026, on the Zero 2 W. Now in [`setup.sh --fast`](../pi/README.md#the-quick-start). Tried as a one-time start (`--try-fast`) and as the start for good (`--fast`). It runs `glide_pi` with nothing else: no systemd, no network, one short script as the first program, and the SD card opened read-only.

| | Linux starting to `glide_pi` ready |
|---|---|
| Raspberry Pi OS Lite, as `setup.sh --card` leaves it | 18.2 s |
| Only `glide_pi`, no initramfs | 6.6 s |
| And without the USB driver | 5.7 s |
| And with our own Mesa 26.2.8, for this GPU only | 3.3 s |
| And with [our own kernel](../pi/install/kernel.sh) | **1.3 s** |

- The firmware takes 2.9 s before that, so **the card is ready 4.3 s after a reset**. Raspberry Pi OS as it is: 4.6 s, and about 23 s in all. It was 3.4 s before the smaller firmware (`start_cd.elf`) and kernel.
- **Nothing was written to the SD card** while it ran (the kernel's own count: 0). So a power cut should have nothing to damage.
- Raspberry Pi OS's Mesa brings LLVM, 117 MB that this GPU does not need, and loading part of it took over 2 s. Ours is 14 to 16 MB and as fast in Quake.
- 90 seconds of it with the BB48R sending: 17 of 17 pictures right at 6.8 MB/s. **The first long trial restarted after 60 s**: the firmware's watchdog was on and nothing fed it. Now `glide-init` does. That it restarts a frozen quick start has not been tried.
- **Ten real power cuts**, by pulling the Pi's plug, six while it ran and four while it started: it came back afterwards, and drew 9 of 9 pictures right after the last one. The SD card was unharmed: neither file system needed a repair, and of 61,183 system files only `config.txt` differed, which was edited to bring the normal system back.
  Not shown: pictures after each single cut. The BB48R did not notice that the Pi had lost power, because READY still read as high, so it began no new test until it was restarted. **Found and fixed in firmware 0.3.1:** early RP2350 chips read an undriven pin as high, whatever their pull-down does (erratum E9).
  Shown on the BB48R by freezing `glide_pi` and letting go of its pins: READY stayed high for 6 s with the old program, and fell at once with the new one, which then began a new test by itself. The Pico 2 programs have not been run since.
- Before that it ran for 40 minutes as the start for good: 451 of 451 pictures right, 6.8 MB/s.
- If the Pi restarts in the middle of a game, the game must be started again: the PC driver looks for the Pi only when a game opens the card.
- Our kernel is Raspberry Pi's 6.18.65 with only this Pi's drivers, all built in: 5.1 MB, not 8.2. Most of the gain is the tracing left out, which took 1.36 s. It has no network and no USB, and the normal system keeps its own kernel.
- **The kernel and small firmware are tried only as one-time starts**, the longest 90 seconds: 17 of 17 pictures right at 6.8 MB/s, nothing written to the SD card. The power cuts above were with the system's kernel.
- The screen driver did not start when both `i2c_bcm2835` and `snd_soc_hdmi_codec` were left out.
- There is no network, so the way in is the SD card in any PC: delete the last lines of `config.txt` for the normal system.
- Not tried: the 64-bit system, HDMI with a monitor, the real card.

**Found on the way:** `test_render` can fail 8 of its 91,086 checks on the Pi, with either Mesa: the first picture of a session has pixels that are nearly all one shade out. Not visible. **It comes from below our code**: Mesa, Linux or the GPU.
- `test_render` showed it now and then, on about 2,000 pixels. With the demo scene, the T-buffer and bloom, some 20 values one shade out come in every run.
- The same program, sending the GPU the same recorded commands, gave one version of a picture in one run and the other in the next. It has never been seen on a software GPU.
- So there is nothing to repair here. If `test_render` fails just those 8 checks on a Pi, run it again.

## The start-up animation
30 December 2026. [What it does and how to turn it off](../settings/README.md#the-start-up-animation). The logo is the board's own, as a solid with bevels: bump mapped, reflecting a made-up room, mirrored in a circuit board, with bloom and four samples a pixel.

![The logo over a circuit board, with a glint crossing it](startup-animation.jpg)

| On the Pi Zero 2 W | |
|---|---|
| Speed, drawn off-screen | 50 frames a second |
| Asked for by the BB48R over the real wires | The first picture came 3.3 s later: 3 for the animation, 0.3 to get ready. Then 6.7 MB/s, and 4 of 4 pictures right |

- The game's pictures are the same with it as without, in six picture settings: 102 checks, on a software GPU and on the Pi's, with frames of the animation drawn between the pieces of the game's own data.
- Driver 0.21 gives up on a card that does nothing for about 4 seconds or more, so the animation must not get longer. The newest source waits 15.
- **The Windows driver 0.17 has only been compiled.** Its tests need Wine on a real x86 processor: on the Mac's emulated one the driver's port instructions stop it, 0.16 as well. The file it shares with the DOS driver, which sends the command, is tested there.
- Not tried: a real card, a real game with the animation on.

## Overclocking the Pi
30 December 2026, on the Zero 2 W, bare on the desk. While a game is open, [`PISPEED` and `PIGRAPHICS`](../settings/README.md#overclocking-the-pi) raise the processor from 1000 MHz to as much as 1300, and the graphics from 300 to as much as 400, in steps of 25.

| Quake, frames a second | 1000 MHz | 1100 | 1200 |
|---|---|---|---|
| `demo1`, busy | 60.3 | 62.2 (64.8 in an earlier run, from 59.9) | 66.9 |
| Temple | 99.0 | 108.2 | 114.7 |
| `demo2`, light | 215 to 220 | 221 | 222 |

Drawn off-screen, as fast as it can go, with the graphics at 300. The card link gains 1%. Graphics at 350 give about 6% with several effects on (35.5 to 37.9 frames a second).

**How far this one Pi goes**, with all cores and the GPU busy for 45 s:

| Processor / graphics, MHz | Result |
|---|---|
| 1200 / 350 | Right: 165 memory checks, every picture the same, 50 °C |
| 1000 / 400 | Right, 55 °C |
| **1300 / 300** and **1300 / 400** | **The Pi froze.** Its watchdog restarted it at normal speed, by itself |

A short climb with lighter work had passed all the way to 1300/400. So a short test proves little, and the red part of the slider means what it says. 1225 to 1275 were not tried under full load. Other Pis will differ.

**How it stays safe.** The start-up files are not changed at all, so every start is at normal speed. `glide_pi` asks the Pi's firmware for the exact speed while it runs, and takes it back afterwards. Nothing is written to the SD card, and no restart is needed.
- A higher limit in the start-up file was tried first. The Pi then *started* at that limit, and with 1300 it did not start at all, three times out of three. That is why it is not used.
- `force_turbo` and extra voltage are not used: together they [mark the Pi for good](https://www.raspberrypi.com/documentation/computers/config_txt.html#overclocking-options).

**From end to end**, with the BB48R asking for 1150/325 over the real wires: raised within the game, held for 40 s at 43 °C, 8 of 8 pictures right, 56.7 frames a second, then back to 1000/300.

**Frozen on purpose, at 1100 MHz**, in a one-time quick start with the BB48R as the card. This was with the earlier version, which used the start-up file; it has not been repeated since:
- `glide_pi` stopped dead: ended after 15 s, started again 1 s later at 1000 MHz, and stayed there although the raised speed had been asked for.
- Linux crashed and left dead: the Pi's watchdog restarted it about 10 s later. The BB48R had right pictures again 33 s after its last good report.
- An attempt to block all four cores only slowed the Pi to a crawl, as Linux keeps 5% for normal programs. Such a crawl does not set the watchdog off.

**Open:** once, seconds after a start of the normal system at normal speed, the link counted two blocks out of order. The renderer lost its place in the stream (7 bad commands) and the picture stuttered before it recovered. It did not come back in six runs of 50 s, three each with renderer 0.15 and 0.16. The cause is not known.

Not tried:
- **A real power-on.** The raised speed is only allowed after one, and the tests had to skip that rule. If the Pi reports it differently, the card stays at its normal speed.
- A new game after `glide_pi` froze: the BB48R does not start again by itself.
- A real PC, its 5 V, and the heat in a closed case. Faster memory.
- The Windows driver 0.19 has only been compiled.

## DOS games on this desk, drawn by the real Pi
30 December 2026. [DOSBox on a Mac](../tools/dosbox/README.md#on-a-mac-live) runs the game with our DOS driver, and shows the Pi's pictures in its own window.
**Over the network, without the wires:** Quake's `demo1` plays at 14.6 frames a second, loading included, with 63 KB a frame. GTA was not tried in a level this way: its menu is ordinary DOS graphics and never reaches the card.
**Through the BB48R and the wires**, with the card's own firmware, the picture on a monitor and in DOSBox's window at once:
- Quake's `demo1` plays at about 10 frames a second. USB is the limit: 0.85 MB/s at best.
- The GTA demo, in a level: right by eye, 22 frames a second, with sound. Its menu is the PC's own graphics, so the Pi's monitor keeps the last picture until the level starts.
- All 21 picture settings were switched on in turn while each game ran. Quake went through them at 7 to 14 frames a second, GTA at about 23. GTA has nothing for depth of field, bump mapping, detail or sharper textures to work on.
- With DOSBox's `cycles=max` it slowed to 3 frames a second, and Quake once stood still: DOSBox takes waiting for the card for overload. A fixed speed cured the slowing, and it has not stood still since.
- Tomb Raider, two levels made from its demos: the menu, a level and the inventory, 30 frames a second, 100 to 760 KB/s. The inventory reads the picture back from the Pi through the wires.
- Quake was played for a moment with the keyboard.
- [Blood](games.md#blood), its 3dfx alpha: 7 frames a second through the wires, 19 over the network, both in the first room. It showed two faults, mended in renderer 0.25: strips one pixel wide went missing, and a texture was made again for every change of palette (its recording went from 4 or 5 frames a second to 61).
- [A torch for Lara](mods/README.md) in Tomb Raider, with and without bump mapping: 30 frames a second in small rooms, about 20 in a big cave, where it is no faster without.
- [Night in GTA](mods/README.md): 23 frames a second in play, by day and by night.
- The yellow points that burst into a grid of dots after a crash are GTA's own effect, not a fault.
- Games one after the other started without touching the board or the Pi. A Quake recording sent without DOSBox arrived whole, 100 of 100 frames.
- Once, before the last changes, Quake ran but DOSBox's window kept showing DOS. The cause is not known; it has not come back since.

**The night to 1 January 2027**, with the newest driver and renderer 0.35:
- Blood played its own demos four times, 45,663 frames in about 20 minutes of play, at 35 to 36 frames a second, 21 KB each. Every time it closed the 3D cleanly. An earlier run that night ended in the lost "frame done" [described above](#the-night-to-1-january-2027-what-the-pi-remembers). The Pi was at 39 degrees.
- GTA (23 frames a second, its own pace) and Tomb Raider (21 to 30): the pictures are right by eye.
- Quake with LibreQuake's levels played its demo loop for 7,065 frames and closed cleanly. In a longer try, one demo and then 14 minutes of Quake's still console, about 50,000 frames came through.
- Not tried: one game for hours.

**1 January 2027, played live on a CRT**, 640x480 at 60 Hz, renderer 0.38, the Pi's HDMI through a VGA adapter. The adapter tells the Pi nothing about the monitor, and the picture came up all the same:
- Quake through the wires, played with the keyboard: about 45 to 59 frames a second. The newest driver also ran its demos for 5,000 frames without a fault. The output was changed to 1024x768 and back from the web page while it ran.
- Tomb Raider through the wires, played: 26 to 30 frames a second, 23 KB a frame in a level. It closed itself once, with nothing wrong in the driver's log. The cause is not known.
- Carmageddon 2's demo, its 3dfx version in Wine on the Mac, sent over the network and not through the wires: 7 to 11 frames a second. The Mac imitating the PC is the limit there.

DOSBox does not imitate ISA's speed, and USB brings about 1 MB/s, so this shows whether games work, not how fast they will be.

## Ideas for next
- **[One lighting system for many games](mods/plan.md)**: torches, gunfire and glowing things that light the scene, with a short profile for each game. Quake first.
- Detail textures (3dfx's test 21, and some games' close-up walls).
- Glide 3 (`glide3x.dll`) for Windows, for later games such as Diablo II.
- **DirectX 6** in `ddraw.dll`, after DirectX 5 games have run on real Windows with the card. Now such games are told "not available" and stop, for example Half-Life: Uplink in its Direct3D mode.
  It is a new set of interfaces, two textures in one pass (the Pi can already draw those), more freely laid out corners and compressed textures. DirectX 7 only if a game makes it worth it; not 8 or later.
- Custom Quake: the Pi holds the maps and textures, the PC sends only positions. A few KB a frame.
- **Doom and Wolfenstein 3D for a 386**, drawn by the Pi with lights and shadows. The game would run on the PC; the Pi would hold the level and the pictures, and the PC would send only what moved.
  - A [Doom mock-up](../games/doom) runs on the Mac: the real engine plays its four built-in demos, and the same moments are drawn again with lamps, fireballs and gunfire that light the room. It would send about 300 to 400 bytes in a typical frame and 5 KB at most (an estimate; no such stream exists yet). It also runs by itself on the Pi Zero 2 W, on the CRT, in real time: speeds are in its README. Nothing has been timed on a 386.
  - It needs a small driver of its own, as a 386 usually has no maths coprocessor and our Glide driver needs one. The card needs a 16-bit slot.
  - Doom's source is GPL. Wolfenstein 3D's came with id's own limited licence; the version we use says the GPL may be chosen instead. Check before sharing a build. Players supply their own game data.
  - A [Wolfenstein mock-up](../games/wolfenstein) does the same with that game's demos, on the Mac and live on the Pi Zero 2 W and the CRT. Speeds are in its README.
- **A low-resolution mode**: the Pi draws at 320x240 and enlarges it to the game's size, for games where the Pi is the limit. `SCALE` already draws larger; this would be its opposite, as a setting for each game.
  - It would help only the Pi: the PC and the ISA bus do the same work as before. Quake at four times the pixels (1280x960 instead of 640x480) runs at a third of the speed, so a quarter of the pixels could give up to about three times, and less where a game sends many small triangles (an estimate).
  - First find a game that needs it: the recorded games mostly run above 50 frames a second at 640x480. The slow stretch in Unreal Tournament (18 to 28) is the one to try.
  - Only the costly effects at half size, with the walls and text still sharp, may look better: the Doom mock-up does this with its lights.
- **A benchmark that finds what limits a PC** (processor, ISA bus or Pi) and chooses the driver's settings from it, such as skipping hidden triangles or sending only the parts of a texture that changed.
  - Save the result on the card, so that it covers every game in DOS and Windows; `GLIDEISA.CFG` covers only one game's folder. Save which processor and speed it was measured on, and measure again if they differ.
  - The limit changes from game to game, so the result is a starting point. The driver could then adjust from how long it waits for the bus or the Pi.
- **Rev B must use all three 5 V contacts (B3, B29, D16), and share the load between them.** The design on the `rev-b` branch joins all three, but B29 and D16 reach the Pi through 70 and 118 mm of 0.6 mm track, against 47 mm of 1.5 mm for B3. So B3 would still carry more than half (an estimate from the copper, for a bare board with nothing measured).
  Before ordering: widen those two to 1.5 mm or more, or give 5 V an area of copper, and add a check to `verify.py` that fails if a 5 V contact is not joined.

### Far in the future
Only once this ISA card has been taken as far as it can go.
- **A PCI version**, as a new design. The command stream, the Pi renderer, the settings programs and most of the driver could stay. What would have to change:
  - A much faster way into the Pi. The most measured so far is 6.8 MB/s, against up to 133 MB/s on PCI in theory.
  - Something that can keep up with PCI's 33 MHz, probably an FPGA or a ready-made PCI chip, not the Pico 2's.
  - It would suit Pentium IIs and faster best: on a slower PC the processor is probably the limit in most games (an estimate).
