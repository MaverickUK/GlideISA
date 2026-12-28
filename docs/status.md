# Status

Last updated 28 December 2026.

| Part | Version | Tested how | Not yet tested |
|---|---|---|---|
| Board | Rev A | Design rules, every pad against the schematic, ISA and Pi pinouts against separate tables | Never built. KiCad's electrical rules check was not run |
| Bracket | 1 | Fit against the board model | Never printed or fitted |
| Firmware | 0.2 | PIO code against a modelled ISA bus; buffer and Pi handshake | Real bus timing |
| Pi renderer | 0.2 | 17,902 pixel checks on a software GPU; the link with lost clocks and wrong bits | A real Pi: GPU speed, link speed, HDMI |
| DOS driver | 0.2 | 254,762 checks against a pretend card; the real OVL on an emulated 386 sends the same bytes as the PC build; an independent 3dfx demo ran on it under real DOS/4GW in DOSBox | Any real game, any real PC, an extender loading the file itself |

## Open questions, most important first
1. **Can the Pi read its pins fast enough?** `./glide_pi --link-speed` on a bare Pi Zero 2 W answers it. ISA needs up to 4 MB/s.
   If it is too slow, use the Pi's SMI hardware: the board already has its two strobe pins wired.
2. **Does a game's own DOS/4GW load the OVL?** The copy that comes with Open Watcom refuses all DLLs, 3dfx's own included, so the DOSBox test uses a small loader
   of ours (`driver/dos/tests/dosbox`). Our file has the same format, module name, flags and 152 exports as 3dfx's. Trying a real game in DOSBox would settle it.
3. **How fast are real games?** Estimates only: 300-700 triangles a frame at 30 fps.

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
- Windows 95/98 driver (`glide2x.dll`). `driver/dos/src` is mostly portable: a new `hw_*.c` is the main work.
- Custom Quake: the Pi holds the maps and textures, the PC sends only positions. A few KB a frame.
- Rev B: use all three 5 V contacts.
- A PCI version could keep the command stream and the Pi renderer unchanged.
