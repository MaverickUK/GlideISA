<h1 align="center">
<picture>
<source media="(prefers-color-scheme: dark)" srcset="docs/logo-dark.svg">
<img src="docs/logo-light.svg" alt="Glide ISA" width="620">
</picture>
</h1>

A home-made 3dfx-style 3D card for retro PCs with ISA slots. An RP2354B catches what the PC sends,
and a Raspberry Pi Zero 2 W on the card draws it and sends it out over its own HDMI.
Glide games see our driver in place of 3dfx's. Many OpenGL and Direct3D games of the time work too, through DLLs that turn their calls into Glide.

![The rev B card: a black ISA board with a faceted yellow cover over the Raspberry Pi Zero 2 W along the top edge, and two blue VGA sockets at the right](docs/card-rev-b.jpg)

*A 3D render of [rev B](https://github.com/MaverickUK/GlideISA/tree/rev-b/hardware/rev-b), which adds VGA in and out, in black with a clip-on 3D-printed cover over the Pi. The board and the cover are designed, not made. The boards on order are [rev A](hardware/images/GlideISA_board.png), with the picture on the Pi's own HDMI.*

> **Status: no card exists yet.** Rev A boards have been ordered and are being made (December 2026).
> The parts have started to run on real hardware: the drawing on a bare Pi Zero 2 W, the card's firmware on a similar chip wired to that Pi, and the settings programs on a Pentium with Windows 95.
> Games with our driver have only run on emulated PCs. [docs/status.md](docs/status.md) says exactly what has been tested and how. [docs/performance.md](docs/performance.md) lists every speed-up.

## The box

![Two views of the planned Glide ISA box: the front with the black card, its yellow Pi cover and a 3D landscape behind it, and the back with how it works, screenshots and a feature list](docs/box.jpg)

The ambition is to ship Glide ISA in a printed box, as if it were a real 3D card released back in the day.
These are 3D renders of the design so far; no box has been printed yet. The card shown is [rev B](https://github.com/MaverickUK/GlideISA/tree/rev-b/hardware/rev-b), which adds a VGA pass-through, in black with a yellow 3D-printed cover over the Pi; both are designed but not made. The screenshots on the back are from [LibreQuake](https://github.com/lavenderdotpet/LibreQuake).

## Games rendered by Glide ISA

These are actual frames, not mock-ups: the real games ran with our driver, and our Pi renderer drew what they sent. They are shown at one size and with each game's own brightness. The label is the 3D system the game used: Glide, OpenGL or Direct3D. **For now that is in simulation.** Photos of a real card will follow once the boards arrive.

<table>
<tr>
<td width="25%" align="center"><img src="docs/games/tomb-raider.jpg" alt="Tomb Raider drawn by Glide ISA"><br>Tomb Raider<br><code>Glide</code></td>
<td width="25%" align="center"><img src="docs/games/tomb-raider-2.jpg" alt="Tomb Raider II drawn by Glide ISA"><br>Tomb Raider II<br><code>Direct3D</code></td>
<td width="25%" align="center"><img src="docs/games/jedi-knight.jpg" alt="Jedi Knight drawn by Glide ISA"><br>Jedi Knight<br><code>Direct3D</code></td>
<td width="25%" align="center"><img src="docs/games/need-for-speed-2-se.jpg" alt="Need for Speed II SE drawn by Glide ISA"><br>Need for Speed II SE<br><code>Glide</code></td>
</tr>
<tr>
<td width="25%" align="center"><img src="docs/games/half-life-uplink.jpg" alt="Half-Life: Uplink drawn by Glide ISA"><br>Half-Life: Uplink<br><code>OpenGL</code></td>
<td width="25%" align="center"><img src="docs/games/incoming.jpg" alt="Incoming drawn by Glide ISA"><br>Incoming<br><code>Direct3D</code></td>
<td width="25%" align="center"><img src="docs/games/turok.jpg" alt="Turok: Dinosaur Hunter drawn by Glide ISA"><br>Turok: Dinosaur Hunter<br><code>Glide</code></td>
<td width="25%" align="center"><img src="docs/games/quake-2.jpg" alt="Quake II drawn by Glide ISA"><br>Quake II<br><code>OpenGL</code></td>
</tr>
<tr>
<td width="25%" align="center"><img src="docs/games/unreal-tournament.jpg" alt="Unreal Tournament drawn by Glide ISA"><br>Unreal Tournament<br><code>Glide</code></td>
<td width="25%" align="center"><img src="docs/games/grand-theft-auto.jpg" alt="Grand Theft Auto drawn by Glide ISA"><br>Grand Theft Auto<br><code>Glide</code></td>
<td width="25%" align="center"><img src="docs/games/outlaws.jpg" alt="Outlaws drawn by Glide ISA"><br>Outlaws<br><code>Glide</code></td>
<td width="25%" align="center"><img src="docs/games/die-by-the-sword.jpg" alt="Die by the Sword drawn by Glide ISA"><br>Die by the Sword<br><code>Glide</code></td>
</tr>
<tr>
<td width="25%" align="center"><img src="docs/games/archimedean-dynasty.jpg" alt="Archimedean Dynasty drawn by Glide ISA"><br>Archimedean Dynasty<br><code>Glide</code></td>
<td width="25%" align="center"><img src="docs/games/carmageddon-2.jpg" alt="Carmageddon 2 drawn by Glide ISA"><br>Carmageddon 2<br><code>Glide</code></td>
<td width="25%" align="center"><img src="docs/games/pod.jpg" alt="POD drawn by Glide ISA"><br>POD<br><code>Glide</code></td>
<td width="25%" align="center"><img src="docs/games/extreme-assault.jpg" alt="Extreme Assault drawn by Glide ISA"><br>Extreme Assault<br><code>Glide</code></td>
</tr>
<tr>
<td width="25%" align="center"><img src="docs/games/burnout.jpg" alt="Burnout: Championship Drag Racing drawn by Glide ISA"><br>Burnout: Championship Drag Racing<br><code>Glide</code></td>
<td width="25%" align="center"><img src="docs/games/redguard.jpg" alt="Redguard drawn by Glide ISA"><br>Redguard<br><code>Glide</code></td>
<td width="25%" align="center"><img src="docs/games/motocross-madness.jpg" alt="Motocross Madness drawn by Glide ISA"><br>Motocross Madness<br><code>Direct3D</code></td>
<td width="25%" align="center"><img src="docs/games/shadows-of-the-empire.jpg" alt="Shadows of the Empire drawn by Glide ISA"><br>Shadows of the Empire<br><code>Direct3D</code></td>
</tr>
</table>

From the games' free demos. The pictures belong to the games' publishers and are here only to show what works; they are not covered by this project's licences.

## Quake, without and with the card

![Three Quake scenes: software at 320x200 on the left, our Glide driver at 640x480 on the right](docs/quake-comparison.jpg)

Left: id's software renderer on plain VGA. Right: the same scenes through our Glide driver and Pi renderer.
Both are DOS programs [built from id's source](games/quake/README.md), running in DOSBox, the right one with a virtual card.
Some monsters differ because Quake moves them partly at random.
Levels and artwork: [LibreQuake](https://github.com/lavenderdotpet/LibreQuake) contributors, [BSD-3-Clause](LICENSES/LibreQuake-BSD-3-Clause.txt).

## Experimental features

The Pi's graphics chip is far newer than the games, and it gets every triangle and texture, not just a finished picture. So it can do things no card of the 1990s did, without any extra work for the PC or the ISA bus.

<table>
<tr>
<td width="50%" valign="top"><a href="docs/experiments.md#bumps"><img src="docs/experiments/readme/bump-mapping.jpg" alt="A rock wall, flat on the left and with relief on the right"></a><br><b>Bump mapping</b><br>Gives rock and stone real relief, lit from the level's own lamps. For Quake and similar games</td>
<td width="50%" valign="top"><a href="docs/experiments.md#textures"><img src="docs/experiments/readme/detail-textures.jpg" alt="A rock wall seen close up, blurred on the left and with fine grain on the right"></a><br><b>Detail textures</b><br>A fine grain fades in close up, where the game's texture turns to blur. Best on rock</td>
</tr>
<tr>
<td width="50%" valign="top"><a href="docs/experiments.md#textures"><img src="docs/experiments/readme/texture-pack.jpg" alt="A carved door, blurred on the left and sharp on the right"></a><br><b>Better textures</b><br>Sharper versions of the game's own, from a pack on the SD card or enlarged by the Pi</td>
<td width="50%" valign="top"><a href="docs/experiments.md#ambient-occlusion"><img src="docs/experiments/readme/ambient-occlusion.jpg" alt="A stone pillar, evenly lit on the left and with soft shade beside it on the right"></a><br><b>Ambient occlusion</b><br>Soft shade in corners and along the ground</td>
</tr>
<tr>
<td width="50%" valign="top"><a href="docs/experiments.md#frame-generation"><img src="docs/experiments/readme/frame-generation.jpg" alt="A temple: the left half is a real frame, the right half a made-up one, and they join up"></a><br><b>Frame generation</b><br>Works out the frame between two real ones, to go from 30 to 60 a second. The right half here was never drawn by the game</td>
<td width="50%" valign="top"><a href="docs/experiments.md#the-web-page"><img src="docs/experiments/readme/web-page.jpg" alt="Quake in amber, with the settings page on a phone beside it"></a><br><b>A web page on the Pi</b><br>Changes the picture from a phone while a game runs. Here, an amber monitor</td>
</tr>
</table>

The pictures with a line show one moment of a game, without the feature on the left and with it on the right. Both sides are brightened equally.

**[How each one works, with videos, screenshots and test results](docs/experiments.md)**

They are all off to begin with, and unfinished. They have run on a PC and on a bare Pi Zero 2 W, the card's Pi, with recordings of Quake: [the speeds](docs/status.md#first-run-on-the-cards-own-pi-a-zero-2-w). Frame generation is still too slow there.
Levels and artwork: [LibreQuake](https://github.com/lavenderdotpet/LibreQuake) contributors, [BSD-3-Clause](LICENSES/LibreQuake-BSD-3-Clause.txt).

## Games tested

"Simulation" is the real driver file on a PC emulator with a virtual card, and the real Pi renderer drawing the result. It shows whether a game works and looks right, not how fast it is.
"KB a frame" is the median of what the PC sends over ISA while playing. The bus carries about 3 MB/s, so 30 KB allows at most 100 frames a second and 100 KB at most 30; the PC's processor may be slower.

| Game | Version | System | Simulation | Real hardware | KB a frame |
|---|---|---|---|---|---|
| Archimedean Dynasty | Demo, 3dfx patch | DOS | ✅ Plays, looks right | Not yet | 28 |
| Blood | Full game, with the 3dfx alpha program (see [games](docs/games.md#blood)) | DOS | ✅ Plays the first level, looks right | Not yet | 21 to 60 with the newest driver, before that 97 to 158 |
| Burnout: Championship Drag Racing | Demo | DOS | ✅ Plays, looks right | Not yet | 24 |
| Carmageddon 2 | 3dfx demo | Windows | ✅ Plays, looks right | Not yet | 56-80, 62 for the 80 with the newest driver |
| Carmageddon 2 | The same demo's Direct3D version | Windows | ✅ Plays, looks right | Not yet | 91 before; 42 in a typical racing frame with the newest driver, 66 in the busiest tenth |
| Die by the Sword | Demo | Windows | ✅ Tutorial plays, looks right | Not yet | 17 |
| Extreme Assault | Demo | DOS | ✅ Plays, looks right | Not yet | 43 |
| Formula 1 (1997) | 3dfx demo | Windows | 🟡 Menu draws; no race tried yet | Not yet | – |
| Grand Theft Auto | 3dfx demo | DOS | ✅ Plays, looks right | Not yet | 3 |
| Half-Life: Uplink | Demo, with 3dfx's mini OpenGL or ours | Windows | ✅ Plays, looks right. Needs a faster PC to be smooth | Not yet | 55 |
| Heretic II | Demo | Windows | 🟡 Menus draw in 3D. No level tried: the demo refuses to load one in our simulation, with or without our card | Not yet | – |
| Incoming | Demo, Direct3D | Windows | ✅ First mission plays, looks right | Not yet | 28 |
| Jedi Knight | Demo, Direct3D | Windows | ✅ First level plays, looks right. Turn on 3D acceleration in its Display setup | Not yet | 7 |
| Moto Racer | Demo, Direct3D | Windows | 🟡 Menus right. Races use its own software drawing, about 150 KB a frame. Forced onto Direct3D the road is missing, on Wine's own Direct3D too | Not yet | 150 |
| Motocross Madness | Trial version, Direct3D | Windows | ✅ A race plays, looks right but for a few dots in a shadow | Not yet | 40–60 |
| Need for Speed II SE | 3dfx demo | Windows | ✅ Plays, looks right | Not yet | 101; 46 with the newest driver |
| Outlaws | Demo | Windows | ✅ Plays, looks right | Not yet | 30 |
| POD | 3dfx demo, uses the older `glide.dll` | Windows | ✅ Menus and a race, look right | Not yet | 18 |
| Quake | [Our build](games/quake/README.md), LibreQuake levels | DOS | ✅ Plays, looks right. No sound | Not yet | 19-78; 5-8 with `SHAPES=ON` and the newest driver |
| Quake (GLQuake) | id's source, LibreQuake levels | Windows | ✅ Demos run, match a software Voodoo | Not yet | – |
| Quake II | Test release, with 3dfx's own mini OpenGL; 3.14 demo, with ours | Windows | ✅ Recorded demos run, look right | Not yet | 35; 25 |
| Redguard | 3dfx demo | DOS | ✅ Plays, looks right | Not yet | 52 |
| Shadows of the Empire | Demo, Direct3D | Windows | ✅ The Battle of Hoth plays, looks right | Not yet | 8 |
| Tomb Raider | With the Voodoo Rush patch (see below) | DOS | ✅ Plays, looks right | Not yet | 27 |
| Tomb Raider II | Demos (Great Wall, Venice), Direct3D | Windows | ✅ Plays, looks right | Not yet | 16 |
| Turok: Dinosaur Hunter | Demo | Windows | ✅ Plays, looks right | Not yet | 26 |
| Ultim@te Race Pro | Demo, Direct3D | Windows | 🟡 Film and menus draw; no race tried yet | Not yet | – |
| Unreal | Full game (Unreal Gold from GOG), its own Glide mode | Windows | ✅ The castle fly-by and the first two levels draw and look right, for a minute or so each. Needs a faster PC to be smooth | Not yet | 29 in the fly-by, 148 in its busiest tenth; 24 to 32 in the levels |
| Unreal Tournament | Demo; full game, its own Glide mode | Windows | ✅ The demo's bot match and the full game's city fly-by run and look right. Needs a faster PC | Not yet | 20 in the bot match; 37 in the fly-by, about 126 in its busiest tenth |
| Carmageddon Splat Pack | Demo | DOS | ❌ Glide is built in, so our driver cannot take over | Will not work | – |

**Tomb Raider needs the later "Voodoo Rush" 3dfx patch.** The first 3dfx version, which is also the 3dfx demo, has Glide built in and cannot use our driver. We ran the patch with the demo's level, converted for it.

The demos ran unmodified (apart from that conversion), for minutes rather than hours, and without checking sound. Outlaws, Redguard, Tomb Raider and Archimedean Dynasty copy the picture back into the PC for their menus. That works since driver 0.11, with an estimated pause of 0.2 to 0.3 seconds for each full picture.
More detail, and test programs: [docs/compatibility.md](docs/compatibility.md). Games that should work but are untested: [docs/games.md](docs/games.md).

## How it works

![How a triangle gets from the game to the screen: the game works out the corners, our driver packs them, the RP2354B on the card buffers them, and the Pi's graphics chip draws them and sends the picture out over HDMI](docs/how-it-works.svg)

The 3D is drawn by the Pi's own graphics chip, through OpenGL ES 2. The PC only says what to draw, as it did with a Voodoo.

| Step | Part | Folder |
|---|---|---|
| 1 | A DOS or Windows 95/98 game calls Glide. Our driver turns the calls into a compact command stream. OpenGL and Direct3D games go through one more DLL, which calls Glide for them. | [`driver/dos`](driver/dos), [`driver/windows`](driver/windows), [`driver/opengl`](driver/opengl), [`driver/direct3d`](driver/direct3d) |
| 2 | 16-bit writes over ISA, 3-4 MB/s at best. | |
| 3 | The RP2354B buffers 256 KB and passes it on over an 8-bit link. | [`firmware`](firmware) |
| 4 | The Pi's GPU draws it and shows it on HDMI. | [`pi`](pi) |

The board, the JLCPCB order files and the printed bracket are in [`hardware`](hardware/kicad/README.md). The clip-on Pi cover, for rev B, is in [`hardware/pi-cover`](hardware/pi-cover/README.md).

## Where to start
- **Waiting for the card?** [docs/before-the-card.md](docs/before-the-card.md): checks and the settings programs for the old PC, and a first run for the Pi
- **Changing the picture?** [settings](settings/README.md): antialiasing, a real Voodoo's 16-bit look and more, from DOS or Windows. Also the [start-up animation](settings/README.md#the-start-up-animation) and [overclocking the Pi](settings/README.md#overclocking-the-pi)
- **Built a card?** [docs/bring-up.md](docs/bring-up.md), in order.
- **What has been run on it?** [docs/compatibility.md](docs/compatibility.md): DOS and Windows, compared with a software Voodoo
- **Which games?** [docs/games.md](docs/games.md)
- **Want to run the Quake test?** [games/quake](games/quake/README.md)
- **Why is it like this?** [docs/decisions.md](docs/decisions.md) for the short version, [docs/thinking.md](docs/thinking.md) for how we got here
- **What else could the Pi do?** [docs/experiments.md](docs/experiments.md): bump mapping, texture packs, frame generation, and a web page to change it all from a phone
- **Working on it, with or without Claude?** [CLAUDE.md](CLAUDE.md) has the rules and the test commands.

## Ready-made files
`prebuilt/` has the card firmware (`glide_isa.uf2`), the DOS driver (`GLIDE2X.OVL`), the Windows drivers (`glide2x.dll`, `glide.dll`, `opengl32.dll`, `ddraw.dll`), the settings programs (`GLIDMIND.EXE` for DOS; `GLIDESET.EXE` and `GLIDEISA.CPL` for Windows, [how](settings/README.md)), the bus test (`ISATEST.COM`), two checks for a PC without the card (`PCCHECK.COM`, `WINCHECK.EXE`), and two for a Raspberry Pi Pico 2 (`pico2_self_test.uf2`, `pico2_link.uf2`, [how](firmware/bench/README.md)).

The logos and back-of-board jokes, including the ones not used, are in [`art`](art/README.md).

## Licence
MIT for the code, CERN-OHL-P-2.0 for the hardware and artwork, GPL-2.0-or-later for the DOSBox and Quake add-ons. [Details](LICENSES/README.md).

Not affiliated with 3dfx or NVIDIA. Glide, 3dfx and Voodoo are their owners' trademarks.
