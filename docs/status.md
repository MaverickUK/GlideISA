# Status

Last updated 29 December 2026.

| Part | Version | Tested how | Not yet tested |
|---|---|---|---|
| Board | Rev A | Electrical rules ([run after ordering, no faults](../hardware/checks/README.md)), design rules, every pad against the schematic, ISA and Pi pinouts against separate tables | Never built |
| Bracket | 1 | Fit against the board model | Never printed or fitted |
| Firmware | 0.3 | PIO code against a modelled ISA bus; buffer and Pi handshake, both ways; the whole firmware in an emulated chip, with the [Pico 2 test programs](../firmware/bench/README.md) | Real bus timing |
| Pico 2 test programs | 1 | In an emulated chip (rp2350js, with corrections): all checks pass, three firmwares broken on purpose are caught, each link wire cut in turn gives a message naming it | A real Pico 2 |
| Pi renderer | 0.12 | 90,810 pixel checks on a software GPU, the older ones repeated with 2x, T-buffer and four samples; pictures compared with a software Voodoo; the link with lost clocks and wrong bits | A real Pi: GPU speed, link speed, HDMI, the cost of the picture settings, and whether its driver has multisampling at all |
| DOS driver | 0.16 | 258,818 checks against a pretend card; the real OVL on an emulated 386 sends the same bytes as the PC build; the GTA, Extreme Assault, Redguard, Burnout and Archimedean Dynasty demos, Tomb Raider, Quake, 3dfx's tests and other programs run on it in DOSBox ([table](compatibility.md)) | Any real PC. Other games |
| Windows driver | 0.16 | The real DLLs under Wine, acting as Windows 98: the Outlaws, Turok, Need for Speed II SE, Quake II, Unreal Tournament, Die by the Sword, POD, Carmageddon 2 and Half-Life: Uplink demos and several programs ([table](compatibility.md)), and start, crash and sharing cases | Real Windows, any real PC, any full game |
| Direct3D (`ddraw.dll`) | 0.4 | Under Wine: the Incoming, Carmageddon 2, Tomb Raider II, Jedi Knight, Motocross Madness and Shadows of the Empire demos play; eight test pictures compared with Wine's own Direct3D ([details](compatibility.md#direct3d)) | Real Windows, any real PC. DirectX 6 and later are not covered |
| Settings programs | 0.1 | 110,012 checks that the drivers read what the programs write; `GLIDMIND.EXE` in DOSBox in four colour depths; `GLIDESET.EXE` and `GLIDEISA.CPL` under Wine as Windows 98 | Any real PC, real graphics card or real Windows |
| Experiments (`--lab`, `--web`) | – | 758 frames unchanged with all off; 70,611 checks of the sums; frame generation against real frames ([results](experiments.md)); the web page in Chrome | A real Pi, Wi-Fi. No game but Quake |

## Open questions, most important first
1. **Can the Pi read its pins fast enough?** `./glide_pi --link-speed` on a bare Pi Zero 2 W answers it, and a Pico 2 on wires shows it with everything running. ISA needs up to 4 MB/s.
   If it is too slow, use the Pi's SMI hardware: the board already has its two strobe pins wired.
2. **How fast are real games on a real PC?** DOSBox does not imitate ISA speed. GTA's byte counts below are encouraging.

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

The model assumes that everything is in the cache, so a real PC will be slower. Neither it nor the bus speed has been checked on one.

- Packing saves 15 to 50 bytes a triangle, 5 to 17 microseconds of waiting, for one or two microseconds of work.
- Finding out that a 640x480 picture has not changed takes 3 ms, and longer for reading it from memory. Sending it takes 200 ms.

## Three more commercial demos
Extreme Assault (DOS), Outlaws and Turok (Windows) run with the virtual card. [Details](games.md), and [what they showed up](compatibility.md).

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
- The PC cannot read the depth buffer back. Reads give black.
- `grAlphaControlsITRGBLighting`, detail textures, smoothed edges and split even/odd mipmaps are accepted but do nothing.
- All 5 V comes through one ISA contact (B3). B29 and D16 are spare: add a wire if the Pi reports low voltage.

## Ideas for next
- Detail textures (3dfx's test 21, and some games' close-up walls).
- Glide 3 (`glide3x.dll`) for Windows, for later games such as Diablo II.
- Custom Quake: the Pi holds the maps and textures, the PC sends only positions. A few KB a frame.
- Rev B: use all three 5 V contacts.
- A PCI version could keep the command stream and the Pi renderer unchanged.
