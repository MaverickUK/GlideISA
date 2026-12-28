# Status

Last updated 28 December 2026.

| Part | Version | Tested how | Not yet tested |
|---|---|---|---|
| Board | Rev A | Design rules, every pad against the schematic, ISA and Pi pinouts against separate tables | Never built. KiCad's electrical rules check was not run |
| Bracket | 1 | Fit against the board model | Never printed or fitted |
| Firmware | 0.2 | PIO code against a modelled ISA bus; buffer and Pi handshake | Real bus timing |
| Pi renderer | 0.3 | 17,908 pixel checks on a software GPU; pictures compared with a software Voodoo; the link with lost clocks and wrong bits | A real Pi: GPU speed, link speed, HDMI |
| DOS driver | 0.3 | 254,767 checks against a pretend card; the real OVL on an emulated 386 sends the same bytes as the PC build; the GTA demo, Quake, 3dfx's tests and other programs run on it in DOSBox ([table](compatibility.md)) | Any real PC. Other games |
| Windows driver | 0.3 | The real DLLs under Wine, acting as Windows 98: several programs ([table](compatibility.md)), and start, crash and sharing cases | Real Windows, any real PC, any shop-bought game |

## Open questions, most important first
1. **Can the Pi read its pins fast enough?** `./glide_pi --link-speed` on a bare Pi Zero 2 W answers it. ISA needs up to 4 MB/s.
   If it is too slow, use the Pi's SMI hardware: the board already has its two strobe pins wired.
2. **How fast are real games on a real PC?** DOSBox does not imitate ISA speed. GTA's byte counts below are encouraging.

## Grand Theft Auto runs in DOSBox
The official 3dfx demo, unchanged, with our `GLIDE2X.OVL` in its folder. Its own DOS/4GW Professional loaded our driver, and the Pi renderer
drew the city, traffic and text correctly, by eye, over 526 frames. No damaged commands. 512x384.

| Bytes a frame | Median | Busiest tenth |
|---|---|---|
| Triangles and state | 5.5 KB | 6.5 KB |
| Textures | 0 | 0.5 KB |
| Text and score, drawn straight to the screen | 6 KB | 79 KB |
| Total | 13 KB | 83 KB |

At 3 MB/s the bus alone would allow over 200 frames a second usually, and about 35 while a long message is on screen.
The processor will be the limit most of the time. GTA redraws the same text every frame, so remembering unchanged pieces on the Pi would remove most of that peak.
Not checked: sound, a long session, leaving the game cleanly, or a pixel comparison with a real Voodoo. No log was written in this run, as DOSBox was stopped from outside.

## Quake runs in DOSBox, with and without the card
Our own DOS build of id's source ([games/quake](../games/quake/README.md)), with free LibreQuake levels. The Glide version draws through the real
`GLIDE2X.OVL`; the software one uses VGA. The scenes match by eye. Monsters and the gun look a little darker in Glide.

![Software on the left, Glide on the right](quake-comparison.jpg)

What each frame needs at 640x480, and the most the bus could carry at 3 MB/s. **The processor may well be slower than this.**
The demo was measured from the DOS program; the level walks from a PC build of the same code.

| Scene | KB a frame, median | Busiest tenth | Bus limit, average | Bus limit, busiest tenth |
|---|---|---|---|---|
| Demo 1, a very detailed level | 158 | 167 | 18 fps | 18 fps |
| `lq_e0m1` walk, facing walls much of the time | 4 | 23 | 301 | 128 |
| `lq_e0m3` walk, the same | 10 | 41 | 183 | 72 |
| `lq_e0m2` walk | 13 | 81 | 101 | 36 |
| `lq_e0m4` walk | 23 | 70 | 98 | 42 |
| `lq_e0m5` walk | 25 | 76 | 89 | 38 |
| `lq_e0m6` walk, outdoors | 69 | 168 | 39 | 18 |
| `lq_e0m7` walk | 65 | 105 | 46 | 28 |
| `lq_e0m8` walk | 45 | 148 | 42 | 20 |

LibreQuake's levels are not id's, so these are a guide only. Nearly all the data is triangles, and every wall is sent twice: texture, then light map.
Sending each wall once with both would roughly halve that part.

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
- One texture unit, so games that want two draw twice.
- The PC cannot read the picture back. Reads give black.
- `grAlphaControlsITRGBLighting`, detail textures, smoothed edges and split even/odd mipmaps are accepted but do nothing.
- All 5 V comes through one ISA contact (B3). B29 and D16 are spare: add a wire if the Pi reports low voltage.

## Ideas for next
- **Send Quake's walls once**, with texture and light map together. Needs a new command and Pi shader.
- **Remember screen writes on the Pi.** Send unchanged text as a short reference, not pixels. Biggest win for GTA.
- Glide 3 (`glide3x.dll`) for Windows, for later games such as Diablo II.
- Custom Quake: the Pi holds the maps and textures, the PC sends only positions. A few KB a frame.
- Rev B: use all three 5 V contacts.
- A PCI version could keep the command stream and the Pi renderer unchanged.
