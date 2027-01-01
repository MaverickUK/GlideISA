# DOS Glide driver 0.21

`GLIDE2X.OVL` replaces 3dfx's file of the same name for DOS games. It needs firmware 0.2 and `glide_pi` 0.11 or later, 0.12 for the picture settings, or 0.14 for the start-up animation; to read the picture back, firmware 0.3.
**Not yet run with a real card.** The Grand Theft Auto 3dfx demo runs on it in DOSBox. [What has been tested](../../docs/status.md).

## Using it
1. In the game's folder, rename the original `GLIDE2X.OVL`, then copy ours in. Some games look along the PATH instead.
2. The card is found by itself at 300, 320, 340 or 240.
3. Optional: a `GLIDEISA.CFG` in the same folder, one setting a line. [GlideMinder](../../settings/README.md) writes it for you, and has the picture settings too: antialiasing, 16-bit colour and more.

| Setting | Meaning |
|---|---|
| `PORT=320` | Look only at this address (hex) |
| `BOARD=rush` | Say it is a Voodoo Rush, for a program that insists on one. Tomb Raider's Rush patch does not |
| `GAMMA=1.3` | Use this brightness, whatever the game asks for |
| `TMUS=1` | Say there is one texture unit, like a Voodoo 1. Normally two, like a Voodoo 2. For games that misbehave with two |
| `WAIT=20` | Seconds to wait for the Pi to start |
| `READBACK=0` | Never read the picture back: reads are black. For a game that does it all the time and becomes slow |
| `SHAPES=ON` | For Quake and other OpenGL games, off by default until it has run with the card: the Pi remembers walls, monsters and weapons, and works out water, sky and light. On a Pentium 200 that takes Quake from about 41 to 116 frames a second, [measured without the card](../../docs/status.md#the-night-to-1-january-2027-what-the-pi-remembers). Needs renderer 0.34: earlier ones leave things out |
| `INTRO=OFF` or `FIRST` | No [start-up animation](../../settings/README.md#the-start-up-animation), or only for the first game since the PC was switched on. Normally for every game |
| `PISPEED=1150` | Run the Pi's processor at this many MHz while this game is open, up to 1300 in steps of 25 ([overclocking](../../settings/README.md#overclocking-the-pi)). Normally `NORMAL`, 1000 |
| `PIGRAPHICS=325` | The same for its graphics, up to 400. Normally `NORMAL`, 300 |
| `LOG=1` | Write speed figures to `GLIDEISA.LOG` when the game closes. Errors are always written |

## How it works
| File | Job |
|---|---|
| `api.c` | Finding the card, opening and closing, frames, status answers |
| `draw.c` | State and triangles. Sends only what changed; drops hidden and off-screen triangles; packs corners into as few bytes as it can |
| `tex.c` | Texture memory, palettes |
| `lfb.c` | Direct drawing: the game draws into PC memory, and only the parts it touched are sent. Parts that are the same as last time are only named |
| `gu.c` | Glide's helper calls: texture manager, .3DF files, fog tables |
| `stream.c` | Buffering, never overfilling the card, never more than two frames ahead |
| `setup.c`, `ports.h` | The settings file, finding the card, sending to it |
| `hw_dos.c` | Clock, files and memory under DOS. The only DOS-specific file: [Windows](../windows/README.md) has its own |

## Building and testing
Needs [Open Watcom 2](https://github.com/open-watcom/open-watcom-v2/releases) for Linux (`ow-snapshot.tar.xz`).

    make WATCOM=/path/to/watcom             # build/GLIDE2X.OVL
    make test                               # the same code on a PC, pretend card, real Pi renderer, pixel checks
    make WATCOM=/path/to/watcom test-ovl    # the OVL itself on an emulated 386 (pip install unicorn)

`tests/dosbox/run_demo.sh` runs a real 3dfx program under DOS/4GW, in DOSBox with a [virtual card](../../tools/dosbox/README.md).

New in 0.21: 14 to 48% less work for the processor, measured on a Pentium MMX, and 2 to 33% fewer bytes in Quake, Tomb Raider and GTA. **Update `glide_pi` to 0.26 first**: an older one draws none of this driver's triangles.

New in 0.20: tells the Pi the program's file name, such as `DEMOFX.EXE`, for its web page. An older `glide_pi` ignores it.
New in 0.19: `PISPEED` takes a speed in MHz, and `PIGRAPHICS`. The old `PISPEED=FAST` still means 1100.
New in 0.18: `PISPEED=FAST` asks the Pi for its faster speed. An older `glide_pi` ignores it.
New in 0.17: asks the Pi for its start-up animation. An older `glide_pi` shows nothing, and nothing waits.
New in 0.16: [picture settings](../../settings/README.md#the-picture-settings), sent to the Pi when a game starts. With none chosen, nothing changes.
New in 0.15: takes 20 to 55% less processor time for each triangle ([figures](../../docs/status.md#what-it-costs-the-processor)). The picture is the same.
New in 0.14: copies between the two pictures inside the Pi, for `ddraw.dll`.
New in 0.13: `grGlideGetVersion` gives only the number, as the original does (Heretic II).
New in 0.12: palettes the Pi already has are only named (Half-Life).
New in 0.11: games can read the picture back ([how](../../docs/status.md#reading-the-picture-back)).
New in 0.10: direct writes through the pixel pipeline blend, and obey depth and the clip window (POD).
New in 0.9: games that wait until the card is not busy no longer wait for ever (Formula 1).
New in 0.8: writing to the depth buffer directly (Archimedean Dynasty's cockpit).
New in 0.7: a large texture the card already has is not sent again (Redguard).
New in 0.6: separate distances for fog and textures (Turok), and room for a screen and a half of kept pieces.
New in 0.5: the Pi keeps text and panels drawn straight to the screen, so unchanged ones cost almost nothing.
New in 0.4: a second texture unit with its own 4 MB, and packed triangles, about half the bytes. Neither changes the picture.
New in 0.3: games can draw straight to the visible picture (`grRenderBuffer`), as some do for loading screens. Separately placed texture levels (`grTexMultibase`).
Changed in 0.2: timing uses the battery-backed clock, because games speed up the BIOS one.

`make test` also needs the Pi renderer's packages, listed in [pi/README.md](../../pi/README.md).
