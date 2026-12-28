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
