# What has been run

Everything here ran with the real driver files, on DOS (DOSBox 0.74-3) or on Windows (Wine 9 set to act as Windows 98), with a **virtual card**.
Nothing has run on real hardware yet. 29 December 2026, driver 0.15, renderer 0.11, firmware 0.3. Programs in this table not named under 0.11 to 0.15 below were last looked at with an earlier driver.

| Program | DOS | Windows | Compared with a software Voodoo |
|---|---|---|---|
| 3dfx's own test programs, from the [Glide source](https://github.com/sezero/glide) | 33 of 35 | all 35 | 22 of 33 match; the other 11 are explained below |
| [Random triangle and texture stress tests](https://github.com/dsheffie/voodoo-capture) | yes | yes | yes: 0 to 4% of pixels, at mipmap edges. One frame uses a clip window, and outside it Glidulator shows other leftovers, as it keeps one picture where a Voodoo keeps two |
| [Triangle, cube, textured cube, texture viewer](https://github.com/nand2mario/3dfx_voodoo_demos) | yes | yes | yes, match |
| [Teapot](https://github.com/nand2mario/3dfx_voodoo_demos) | not tried | yes | yes, match |
| [Probable Worlds](https://github.com/jarnoh/probableworlds_glide), a 1997 screen saver by Complex | Windows only | yes | yes: 0.6% at most |
| [Nostalgic Glide demo](https://github.com/efliks/nostalgic-glide-demo) | yes | DOS only | not compared |
| Grand Theft Auto, official 3dfx demo | yes, unmodified | not tried | not compared |
| Extreme Assault demo | yes, unmodified | | not compared |
| Blood, 3dfx alpha 1.20 | yes: menus, its demos and the first level | | not compared; looks right since renderer 0.25 |
| Redguard demo | yes, unmodified. World, characters, fog, water, text | | not compared; looks right, menu included |
| Burnout: Championship Drag Racing demo | yes, unmodified. A race, the garage and a drive | | not compared; looks right |
| Archimedean Dynasty demo, 3dfx patch | yes, unmodified: one mission | | not compared; looks right |
| Tomb Raider, Voodoo Rush patch (1 June 1997) | yes: exploring, shooting, inventory | | not compared; looks right, inventory included |
| Outlaws demo | | yes, unmodified. [cnc-ddraw](https://github.com/FunkyFr3sh/cnc-ddraw) for its 2D menus, as Wine's DirectDraw crashed on them | by eye: matches. The in-game menu's background was not compared again since it was fixed |
| Turok demo | | yes, unmodified | by eye: matches |
| Need for Speed II SE demo | | yes, unmodified: a drive, about 101 KB a frame, 46 with the newest driver | by eye: matches |
| POD demo, through `glide.dll` (Glide 2.1) | | yes, unmodified: menus and a race, 18 KB a frame (21) | no: the software Voodoo draws no menu. Looks right; how bright the car menu should be is a guess |
| Carmageddon 2 demo | | yes, unmodified: a race, 56 KB a frame (90). A busier one with crashes, 31 December: 80 KB, of which triangles 60, textures 9 (half of them sent before), the dashboard and map 7, settings 3. The same race with the driver after 0.21: 62 KB | not compared; looks right |
| Quake II test release, with 3dfx's `3dfxgl.dll` | | yes: a recorded demo, 35 KB a frame (busiest tenth 70) | console screen matches by eye; the levels look right but were not compared at the same spot |
| Half-Life: Uplink demo | | yes, unmodified: the first rooms, with 3dfx's own `3dfxgl.dll` (about 60 KB a frame) and with our `opengl32.dll` (about 53) | not with a software Voodoo. The two drivers give the same picture of the first room: 92 of 307,200 pixels are off by more than 6% |
| Heretic II demo, with its own `3dfxGL_Ht2.dll` | | menus only, 45 KB a frame. Starting a level says "Unauthorized access not permitted!", and the untouched demo says the same without our driver or card. It has to be tried on a real Windows 95 or 98 PC | no |
| Unreal Gold (GOG) | | yes: the castle fly-by, 1,387 frames, and a minute in each of Vortex Rikers and Nyleve's Falls. Sound off | not compared; looks right |
| Unreal Tournament, full game | | yes: the city fly-by, 2,230 frames, one full circuit. Sound off | not compared; looks right |
| Unreal Tournament demo | | yes: a bot match, 20 KB a frame (43) | not compared; looks right |
| Die by the Sword demo | | yes, unmodified: the tutorial | not compared; looks right |
| Formula 1 demo | | menu only | by eye: menu matches |
| Quake: [our DOS build](../games/quake/README.md) | yes | | not compared |
| Quake: id's Windows GLQuake, through our `opengl32.dll` | | yes, windowed and full-screen | yes: 0.2% at most, apart from moving sky and water. With two texture units Glidulator draws light maps on the sky: it does not notice when a texture differs only in its format |
| [Chocolate GLQuake](https://github.com/quakecodex/chocolate-glquake), through SDL 1.2 and our `opengl32.dll` | | yes, 320x240 to 1024x768 | not compared |

Apart from the game demos these were built from source for the test, with small changes to run without a keyboard. The Quake versions used [LibreQuake](https://github.com/lavenderdotpet/LibreQuake) levels.

![A software Voodoo on the left, Glide ISA on the right](reference-comparison.jpg)

## DOS and Windows give the same picture
For the 33 3dfx tests and both stress tests, the DOS and Windows programs were built from the same source, and what each driver sent to the card was compared.
**32 of 35 were identical, byte for byte.** The other three (tests 05, 14 and 29) differ in numbers but draw identical pictures.

## The eleven that differ from the software Voodoo
The reference is [Glidulator](https://github.com/ElTentakel/Glidulator) with two texture units. A test counts as matching when no frame has more than 0.2% of pixels off.
Where the two disagreed, 3dfx's own source and the test's description decided.

| Test | Why |
|---|---|
| 24, 25, h3dtst02 | Glidulator does not draw smoothed lines and triangles. We draw them, without the smoothing |
| 12 | Glidulator ignores a request to draw upside down |
| 17 | Glidulator leaves out the white highlight the test is about |
| 20 | It shows a band of noise where the mipmap changes |
| 21 | **Ours lacks this.** Detail textures: close up, a second texture should take over. We go on showing the first |
| 22 | It loses the light map when blending with the colour before fog |
| 11, 26 | The tests read the picture back, which our driver could not do then. Not run again since |
| 28 | **Ours is slightly off.** `grDrawPlanarPolygon` with corner colours that do not lie in one plane. Shapes in games do |

## What this testing fixed
- Drawing straight to the visible picture (`grRenderBuffer`).
- Textures with separately placed levels (`grTexMultibase`).
- The point where a smaller mipmap takes over: we changed half a level too early, so distant textures were a little blurred.
- A light map over a fogged wall (`GR_BLEND_PREFOG_COLOR`).
- 0.4: a polygon that filled a packet half-way through damaged everything after it. Found when GLQuake's third demo stopped.
- 0.6: Turok gives fog and textures different distances. We used the texture's for both, and everything vanished in fog.
- 0.6: Outlaws' in-game menu needs more than a screen of kept pieces, so all of it was sent again every frame: 665 KB, then about 8. With its real background (0.11) it is about 120.

- 0.7: Redguard's menu sends the same 256 KB of textures every frame. The driver now skips a large texture the card already has: about 9 KB a frame.

- 0.8: Archimedean Dynasty marks its cockpit in the depth buffer, then draws the sea only where there is no mark. The driver dropped writes to the depth buffer,
  and the "compare to bias" depth modes stored the fixed value in place of the real distance. The world was missing.

- 0.9: Formula 1 asks whether the card is busy until the answer is no. The driver said yes for commands it had not sent itself, so the game waited for ever.

Need for Speed II SE often stops while loading under Wine, with any driver whose timing is unlucky: it ends threads that are still leaving, which locks Wine up.
The test let each thread finish first. Whether real Windows 95 minds is not known.

- 0.10: POD loads its textures, then opens the display again and expects to find them. The Pi renderer cleared them on every opening.
- 0.10: POD's car menu is written half see-through over the car. Direct writes "through the pixel pipeline" now blend, and obey the depth buffer, masks and clip window. Fog is still left out.

- 0.11: the picture can be read back ([how](status.md#reading-the-picture-back)). That fixed Tomb Raider's inventory, Redguard's menu, Outlaws' in-game menu, and the see-through box behind Archimedean Dynasty's mission text,
  which had passed for a black one.
- 0.11: Outlaws holds a lock for writing and one for reading at once, and reads through the first. Both now lead to the same memory, as on a Voodoo. Before that its menu came out purple: the colour our driver marks untouched pixels with.
- 0.11 was also run with GTA, Extreme Assault, Burnout, Quake II, Unreal Tournament, POD, Carmageddon 2, Die by the Sword and Need for Speed II SE, only to count reads: none while playing. Need for Speed got no further than its first frames that time, and Turok and Formula 1 were left out.

- 0.12: Half-Life's textures each have a palette, and it switches between fifty of them up to 65 times a frame. Every switch sent 1 KB, a third of all its data. The Pi now keeps 128 palettes and the driver only names them.
  The Pi also made each texture again whenever a palette changed; now it knows a palette that comes back.
- 0.12: with our `opengl32.dll` Half-Life was a third too dark. It sets a grey drawing colour that 3dfx's MiniGL leaves out when it combines two textures. Ours now does the same, and says "3Dfx" in its vendor name, where Half-Life looks for it.
- 0.15: the triangle code was rewritten for speed. Quake (DOS), Quake II, Carmageddon 2 (both versions), Incoming, Tomb Raider II and Shadows of the Empire were run again and look the same; some 18,000 random triangles are exactly the same as from 0.14.
- 0.13: `grGlideGetVersion` gave "Glide Version 2.43 (...)". The original gives only the number. Heretic II could not read ours and fell back to software. Windows now says 2.56, as every function of that generation is there; DOS still says 2.43.
  POD, Carmageddon 2, Half-Life and Quake II were started again with it.

### How Half-Life was run
Its launcher's choice of driver is `EngineType` 2 (OpenGL) and `EngineGLDriver` in the registry under `HKCU\Software\Valve\HLDemo\Settings`. The mode is `EngineMode`: 3 is 640x480. Mode 0, 400x300, comes out in a corner of a 640x480 picture.
Since 1 January 2027 also with `test-direct`'s DLLs on a PC emulated on a Mac. Wine then needs `renderer` = `gdi` under `HKCU\Software\Wine\Direct3D`, and our `opengl32.dll` has to be in the game's folder and in its `gldrv` folder.

### How Quake II was run
The 3.14 demo with our own `opengl32.dll` in its folder: `+set vid_ref gl +set gl_driver opengl32 +set timedemo 1 +demomap q2demo1.dm2`.

Not run: NHL 98 (will not start without its installer), Ultimate Race Pro (its 3D was not reached) and the Esoteria prequel (black screen, cause not looked into).

### How Tomb Raider was run
The patch is for the full game, and only the free demo's data was at hand. The demo keeps its palette before the cameras in the level files, the full game after the light map, so the two
levels were converted. The logo picture and the films, which the demo lacks, were replaced with blank ones. The patch itself was not changed. The full game still has to be tried.
[`tools/dosbox/tomb.py`](../tools/dosbox/tomb.py) does all of this.

## Will not run
Demos tried: Carmageddon Splat Pack has Glide 2.11 built in. The Tomb Raider 3dfx demo has no separate Glide file either.
The December 1996 Screamer 2 demo shows no sign of 3dfx support.

Programs that drive the Voodoo's registers themselves, such as the Blob Dylan intro, and anything for Glide 3.

## Doing it again
`tools/compare/` has the frame saver and the comparison. Build a test program with it, run it once on a driver that can read back and once on ours, then run `compare.py`.
`streams.c` shows where a recording's bytes go, and whether two recordings hold the same triangles. It cannot compare those sent without their 1/z (`GS_K_FROMW`); compare pictures instead.

## Direct3D
`ddraw.dll` turns DirectDraw and Direct3D, up to DirectX 5, into Glide calls. All of this is under Wine with the virtual card.

| Program | Result | KB a frame, median (busiest tenth) |
|---|---|---|
| Incoming demo | Credits, menu, briefing and the first mission. Looks as it does on Wine's own Direct3D, by eye | 28 (47) |
| Carmageddon 2 demo, `Carma2_D3D.exe` | A race, looks right. With the driver of 1 January 2027 it sends about as much as the 3dfx version ([both raced again](status.md#carmageddon-2-through-direct3d)); the processor has more to do, so the 3dfx version is still the better choice | 42 (66), was 91 (103) |
| Tomb Raider II demos: Great Wall and Venice | Both levels and the inventory. As dark as on Wine's own Direct3D, by eye. Its set-up window lists the card as "Glide ISA" | 16 (28) |
| Jedi Knight demo | The film and menus in 256 colours, then the first level with its dashboard. No reference to compare with: on Wine's own DirectDraw it crashed on the way to the menu | 7 (7) |
| Motocross Madness Trial | Its video memory test, the menus and a National race. No reference to compare with: it finds no 3D card on Wine's own Direct3D. A few dots where the rider's shadow lies in the ground: both are at the same depth, and the Pi keeps more digits than cards of the time did | 40 (60) |
| Shadows of the Empire demo | Set-up screen, opening text, briefing, pause menu and flying over Hoth. Looks as it does on Wine's own Direct3D, by eye. Started directly, not from its launcher: the virtual card only reaches the first program | 8 (13) |
| Moto Racer demo | The menus, with a 3D rider on the bike screen. Its races use the game's own software drawing, at 320x240, on Wine's own Direct3D as well. Forced with `-D3D`, a race has no road or bikes, again on both | 150 |
| Ultim@te Race Pro demo | The film and the menus. The menu did not react to our test clicks, so no race | – |
| Forsaken, self-playing demo of October 1997 | Starts, takes the card and loads its textures, then stops before its first triangle at an instruction that the emulated processor here does not know. Needs a real PC. Until 1 January 2027 it said "No D3D hardware driver found": it takes only the third 3D device or a later one. We now list two software renderers first, as Windows does; the card draws whichever a game takes | – |
| Half-Life: Uplink, Direct3D mode | Stops: it asks for DirectX 6. Use OpenGL | – |

`driver/windows/tests/d3dcompare.sh` draws eight pictures on Wine's Direct3D and on ours: texture blending, blend factors, depth, fog, filters, colour keys and 2D copies, matrices with a light and clipping, and execute buffers.

| Picture | Pixels off by more than 16 of 255 | Why |
|---|---|---|
| Depth, every comparison | 0.0% | |
| Execute buffer, lines, shapes far off the screen | 0.1% | |
| Fog; blend factors | 0.7%; 0.9% | Edges of texels |
| 2D copies and colour keys | 3.0% | A stretched copy rounds differently |
| Texture blending | 3.5% | Edges of texels |
| Matrices, light, clipping | 4.6% | Edges of texels on a sloping floor |
| Filters and mipmaps | 7.2% | On purpose: a Voodoo, and so our renderer, changes to a smaller mipmap half a level later |

What games showed up:
- Incoming gives the texture on the card an empty palette and expects `Load` to copy the colours too.
- Carmageddon 2 locks the screen to draw its dashboard over the 3D. Such a lock goes straight to the Glide driver, which sends only what changed.

- Jedi Knight asks once how long a screen row is and remembers it, so our screens now always have the 2048 bytes that Glide's have.
- Its 256-colour film was sent line by line, 300 pieces of work for the Pi per picture. Now it goes as one.

- Carmageddon 2 gives its meshes as loose triangles, two to six at a time, and takes another texture 200 to 300 times a frame. `ddraw.dll` now makes a repeated corner ready once, and passes on only the texture when nothing else changed.
- Textures narrower than 8 to 1 (16x256) are stretched to fit a Voodoo. Until 1 January 2027 they read past the end of each row instead. Found by a test; no game has shown it.

- Many menus use Windows' own mouse pointer, which is only on the PC's screen. `ddraw.dll` now copies it onto the card's picture and keeps it inside the game's window. Over 3D there is none; games draw their own there.
- Moto Racer draws one shape at the start and looks whether it arrived, so until something has been shown, a lock really reads from the card.
- It also draws 3D into a hidden picture and copies that to the screen. The card's back buffer now stands in for the hidden picture, and the copy happens inside the Pi (`GS_COPY`).
- It goes on writing after it has unlocked a picture. So such writes are collected as late as possible, just before the next drawing.
- Motocross Madness' menus copy a full background, a dozen sprites and then text, for every frame: 1,200 to 2,900 KB. 2D drawing now waits in the PC until the picture is done, and what is the same as last time is not sent again: 0.6 KB while nothing changes.
- The film in Carmageddon 2's demo has a few black blocks. The 3dfx version shows the same ones.

Left out: added highlights (specular colour), table fog is worked out at the corners only, and blend factors a Voodoo does not have become one or zero. When fog and see-through shapes meet, the whole shape gets its first corner's transparency.
Not tried much: `Lock` for reading.
