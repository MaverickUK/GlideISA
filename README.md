# Glide ISA

A home-made 3dfx-style 3D card for retro PCs with ISA slots. An RP2354B catches what the PC sends,
and a Raspberry Pi Zero 2 W on the card draws it and sends it out over its own HDMI.
Glide games see our driver in place of 3dfx's.

![The card](hardware/images/GlideISA_board.png)

> **Status: nothing here has run on real hardware yet.** Rev A boards are being ordered (December 2026).
> Everything has been tested in simulation; [docs/status.md](docs/status.md) says exactly what that covers.

## Quake, without and with the card

![Three Quake scenes: software at 320x200 on the left, our Glide driver at 640x480 on the right](docs/quake-comparison.jpg)

Left: id's software renderer on plain VGA. Right: the same scenes through our Glide driver and Pi renderer.
Both are DOS programs [built from id's source](games/quake/README.md), running in DOSBox, the right one with a virtual card.
Some monsters differ because Quake moves them partly at random.
Levels and artwork: [LibreQuake](https://github.com/lavenderdotpet/LibreQuake) contributors, [BSD-3-Clause](LICENSES/LibreQuake-BSD-3-Clause.txt).

## Games tested

"Simulation" is the real driver file on a PC emulator with a virtual card, and the real Pi renderer drawing the result. It shows whether a game works and looks right, not how fast it is.

| Game | Version | System | Simulation | Real hardware |
|---|---|---|---|---|
| Archimedean Dynasty | Demo, 3dfx patch | DOS | ✅ Plays, looks right | Not yet |
| Burnout: Championship Drag Racing | Demo | DOS | ✅ Plays, looks right | Not yet |
| Die by the Sword | Demo | Windows | ✅ Tutorial plays, looks right | Not yet |
| Extreme Assault | Demo | DOS | ✅ Plays, looks right | Not yet |
| Formula 1 (1997) | 3dfx demo | Windows | 🟡 Starts and draws its menu; no race tried, as my key presses did not reach it | Not yet |
| Grand Theft Auto | 3dfx demo | DOS | ✅ Plays, looks right | Not yet |
| Need for Speed II SE | 3dfx demo | Windows | ✅ Plays, looks right | Not yet |
| Outlaws | Demo | Windows | 🟡 Plays; wrong background in the in-game menu | Not yet |
| Quake | [Our build](games/quake/README.md), LibreQuake levels | DOS | ✅ Demos run, look right. No sound or mouse | Not yet |
| Quake (GLQuake) | id's source, LibreQuake levels | Windows | ✅ Demos run, match a software Voodoo | Not yet |
| Quake II | Test release, with 3dfx's own mini OpenGL | Windows | ✅ Recorded demo runs, looks right | Not yet |
| Redguard | 3dfx demo | DOS | 🟡 Plays; black squares in the menu | Not yet |
| Tomb Raider | Voodoo Rush patch, with the demo's level | DOS | 🟡 Plays; black behind the inventory | Not yet |
| Turok: Dinosaur Hunter | Demo | Windows | ✅ Plays, looks right | Not yet |
| Unreal Tournament | Demo | Windows | ✅ Bot match runs, looks right. Needs a faster PC than most ISA ones | Not yet |
| Carmageddon Splat Pack | Demo | DOS | ❌ Glide is built in, so our driver cannot take over | Will not work |
| Tomb Raider | 3dfx demo as it comes | DOS | ❌ Glide is built in. Use the Voodoo Rush patch instead | Will not work |

The demos ran unmodified (Tomb Raider's level files had to be converted for the patch), for minutes rather than hours, and without checking sound. Outlaws, Redguard and Tomb Raider read the picture back, which this card cannot do.
More detail, and test programs: [docs/compatibility.md](docs/compatibility.md). Games that should work but are untested: [docs/games.md](docs/games.md).

## How it fits together

| Step | Part | Folder |
|---|---|---|
| 1 | A DOS or Windows 95/98 game calls Glide. Our driver turns the calls into a compact command stream. | [`driver/dos`](driver/dos), [`driver/windows`](driver/windows) |
| 2 | 16-bit writes over ISA, 3-4 MB/s at best. | |
| 3 | The RP2354B buffers 256 KB and passes it on over an 8-bit link. | [`firmware`](firmware) |
| 4 | The Pi's GPU draws it and shows it on HDMI. | [`pi`](pi) |

The board, the JLCPCB order files and the printed bracket are in [`hardware`](hardware/kicad/README.md).

## Where to start
- **Built a card?** [docs/bring-up.md](docs/bring-up.md), in order.
- **What has been run on it?** [docs/compatibility.md](docs/compatibility.md): DOS and Windows, compared with a software Voodoo
- **Which games?** [docs/games.md](docs/games.md)
- **Want to run the Quake test?** [games/quake](games/quake/README.md)
- **Why is it like this?** [docs/decisions.md](docs/decisions.md) for the short version, [docs/thinking.md](docs/thinking.md) for how we got here
- **Working on it, with or without Claude?** [CLAUDE.md](CLAUDE.md) has the rules and the test commands.

## Ready-made files
`prebuilt/` has the card firmware (`glide_isa.uf2`), the DOS driver (`GLIDE2X.OVL`), the Windows drivers (`glide2x.dll`, `opengl32.dll`) and the bus test (`ISATEST.COM`).

The logos and back-of-board jokes, including the ones not used, are in [`art`](art/README.md).

## Licence
MIT for the code, CERN-OHL-P-2.0 for the hardware and artwork, GPL-2.0-or-later for the DOSBox and Quake add-ons. [Details](LICENSES/README.md).

Not affiliated with 3dfx or NVIDIA. Glide, 3dfx and Voodoo are their owners' trademarks.
