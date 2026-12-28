# Status

Last updated 28 December 2026.

| Part | Version | Tested how | Not yet tested |
|---|---|---|---|
| Board | Rev A | Design rules, every pad against the schematic, ISA and Pi pinouts against separate tables | Never built. KiCad's electrical rules check was not run |
| Bracket | 1 | Fit against the board model | Never printed or fitted |
| Firmware | 0.2 | PIO code against a modelled ISA bus; buffer and Pi handshake | Real bus timing |
| Pi renderer | 0.2 | 17,902 pixel checks on a software GPU; the link with lost clocks and wrong bits | A real Pi: GPU speed, link speed, HDMI |
| DOS driver | 0.2 | 254,762 checks against a pretend card; the real OVL on an emulated 386 sends the same bytes as the PC build; the GTA demo and an independent 3dfx demo run on it in DOSBox | Any real PC. Other games |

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
- **Remember screen writes on the Pi.** Send unchanged text as a short reference, not pixels. Biggest win for GTA.
- Windows 95/98 driver (`glide2x.dll`). `driver/dos/src` is mostly portable: a new `hw_*.c` is the main work.
- Custom Quake: the Pi holds the maps and textures, the PC sends only positions. A few KB a frame.
- Rev B: use all three 5 V contacts.
- A PCI version could keep the command stream and the Pi renderer unchanged.
