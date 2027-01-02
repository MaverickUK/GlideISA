# Games

Our driver replaces the file a game loads: `GLIDE2X.OVL` (DOS), or `glide2x.dll` or the older `glide.dll` (Windows 95/98). Games with Glide built in talk straight to a Voodoo's registers and cannot work.
**None of these has been tried with a real card yet.** With the virtual card, Quake and the demos of 16 commercial games run: the [README](../README.md#games-tested) has the list and [compatibility.md](compatibility.md) the details. The split comes from
[James Mackenzie's list](https://www.jamesfmackenzie.com/reference/dos-glide-games/),
[VOGONS](https://www.vogons.org/viewtopic.php?t=886) and [Glidulator's compatibility list](https://github.com/ElTentakel/Glidulator).

## DOS

| Should be possible | Notes |
|---|---|
| Grand Theft Auto | **The demo runs in DOSBox** ([details](status.md)). Uses the simple `guTex` texture manager and direct drawing |
| Tomb Raider | Only the later "Voodoo Rush" patch: `tumbrush.exe`, copied over `TOMB.EXE`. Tested with the demo's level: 27 KB a frame. `BOARD=rush` is not needed |
| Descent II | The D2_3DFX patch, not D2VOODOO |
| Extreme Assault | **The demo runs in DOSBox**: menus, briefing and flight. 43 KB a frame in flight (busiest tenth 72), much of it the cockpit's radar and scrolling text |
| Carmageddon Splat Pack | The full game only. Its demo has Glide 2.11 built in and cannot work |
| Archimedean Dynasty | Tested with its demo: a mission plays and looks right, about 28 KB a frame |
| Blood | **The 3dfx version runs in DOSBox**, into the first level. [Heavy, and how to set it up](#blood) |
| Screamer 2 | The December 1996 Screamer 2 demo has no 3dfx support |
| Redguard | Tested with its demo: plays and looks right, about 52 KB a frame. Needs driver 0.11 for the picture in its menu |

## Free demos to test with
Playable demos their publishers gave away, from the [DOS Games Archive](https://www.dosgamesarchive.com/related-games/3dfx).
Copy our `GLIDE2X.OVL` over the one in the demo's folder. Program names are from Glidulator's test scripts.

| Demo | Start | Why it is a good test |
|---|---|---|
| Grand Theft Auto, `gta3dfx.zip` | `DEMOFX.EXE` in `GTA3DFX\GTADOS` | First choice: 2D scenery, `guTex` textures, direct drawing |
| Archimedean Dynasty | `AD3DFX.EXE` in `ADDEMO` | **Works.** Marks its cockpit in the depth buffer |
| Burnout: Championship Drag Racing, `burndemo.zip` | `BURNOUT.EXE` in `BURNDEMO` | Tested: a race, the garage and a drive look right, about 24 KB a frame while driving. Nothing wrong seen with motion blur on |
| Extreme Assault, [`xa_demo.exe`](https://archive.org/details/ExtremeAssault_1020) | `XA_3DFX.EXE`, after installing | **Works.** Cockpit drawn directly, over 3D |

| Cannot work | |
|---|---|
| Glide built in | Tomb Raider's first 3dfx patch, EF2000, Whiplash / Fatal Racing, Battle Arena Toshinden, Actua Soccer 96, VR Soccer 96, Starfighter 3000 |

## Windows 95 and 98
Tried under Wine with the virtual card, where the notes say so. Names are from VOGONS' lists
([1](https://www.vogons.org/viewtopic.php?p=219191), [2](https://www.vogons.org/viewtopic.php?p=810322)), which do not always say which Glide a game uses.

| Candidates | Notes |
|---|---|
| Quake (GLQuake) | **id's Windows source runs under Wine** with our `opengl32.dll` ([details](status.md)) |
| Outlaws | **[The demo](https://archive.org/details/outdemo_v2) runs**: choose "3Dfx Glide 2.3" in `OLCFG.EXE`. Matches the software Voodoo by eye. Its in-game menu needs driver 0.11. About 30 KB a frame |
| Turok: Dinosaur Hunter | **[The 3dfx demo](https://archive.org/details/TUROK_201402) runs** into the first level. Matches the software Voodoo by eye. About 26 KB a frame (busiest tenth 42) |
| Need for Speed II SE | **The demo runs** and looks right. Was heavy at about 101 KB a frame; 46 with the newest driver. Renderer 0.38 draws a recorded drive at 88 frames a second |
| Carmageddon 2 | **The 3dfx demo runs**: a race, about 56 KB a frame |
| Die by the Sword | **The demo runs**: the tutorial, about 17 KB a frame |
| Half-Life: Uplink | **The demo runs**, on 3dfx's mini OpenGL or ours, and looks right. About 55 KB a frame. The game itself is heavy: expect it to be playable, not smooth, on a Pentium 200 |
| Heretic II | The demo's menus draw. No level tried yet: the demo refuses to load one under Wine, even without our driver |
| Unreal Tournament | **The demo runs**: a bot match, about 20 KB a frame. The full game's city fly-by runs too, at 37. In the full game, set `GameRenderDevice` in `UnrealTournament.ini` to `GlideDrv.GlideRenderDevice`. The game wants a much faster PC than a Pentium 200 |
| Formula 1 (1997) | The 3dfx demo's menu draws. No race tried yet |
| Unreal | **Runs**: the castle fly-by and the first two levels. Put our `glide2x.dll` in its `System` folder in place of GOG's, and choose 3dfx. Heavy: fire and water are textures that change all the time. The game wants a faster PC than a Pentium 200 |
| Need for Speed III, FreeSpace | Not tried. Expected to be heavy for ISA |
| POD | Works with our `glide.dll` ([tested](compatibility.md)). Patched to POD Gold it uses `glide2x.dll` ([source](https://www.vogons.org/viewtopic.php?p=275198)) |
| Quake II | Uses OpenGL. The test release runs with 3dfx's own `3dfxgl.dll` on top of our `glide2x.dll`. The 3.14 demo runs under Wine with our own `opengl32.dll` too: `+set vid_ref gl +set gl_driver opengl32`, about 25 KB a frame |

| Direct3D, up to DirectX 5 | With our `ddraw.dll` in the game's folder |
|---|---|
| Incoming | **The demo runs**, the first mission too, and looks right. About 28 KB a frame |
| Carmageddon 2 | **The demo's Direct3D version runs**. With the newest driver it sends about as much as the 3dfx version: 42 KB in a typical racing frame, against 36 |
| Shadows of the Empire | **The demo runs**, the Battle of Hoth, and looks right. Very light: about 8 KB a frame |
| Motocross Madness | **The trial version runs**, a race too. 40 to 60 KB a frame. It tests the card once, at the first start |
| Moto Racer | The demo's menus are right and its races play, but it draws those itself, without the card |
| Jedi Knight | **The demo runs** and looks right. Very light: about 7 KB a frame. Turn on 3D acceleration in Setup, Display |
| Tomb Raider II | **Both official demos run** and look right. Light: about 16 KB a frame |
| Ultim@te Race Pro | The demo's film and menus draw. No race tried yet |
| Others | Not tried. Older ones that use DirectX 3 or 5 stand the best chance |

| Will not work | |
|---|---|
| Glide 3 games | Diablo II |
| DirectX 6 and later | Games that ask for it and have no Glide or OpenGL. DirectX 6 is [on the list for later](status.md#ideas-for-next) |

Quake also has [our own DOS build](../games/quake/README.md).

## Blood
The 3dfx version is an alpha from 1998, `3DFX.EXE` 1.20, which Monolith never finished. It is not in GOG's "One Unit Whole Blood".
The patch `OUWB-3DFX_patch.7z` for that edition is in [Dukeworld's copy of the RTCM archive](https://dukeworld.com/2001-current/rtcm/blood-patchs/).

For [DOSBox on the Mac](../tools/dosbox/README.md), in `build/games/BLOOD`:
1. The files of the GOG game, `3DFX.EXE` from the patch, and our `GLIDE2X.OVL`. No `GLIDEISA.CFG`: Blood takes every `.CFG` for its own and asks which one to use.
2. `GO.BAT`: `set BUILD_640x480=1`, then `3dfx.exe -quick`. The patch's own batch file lists the other settings.
3. `data.cue`, for the CD: GOG's `game.ins` with only its first track. DOSBox could not open the whole one, so there is no CD music.

`./play.sh blood --direct` starts it: about 19 frames a second in the first room. Through the BB48R's USB it was 7, and with the newest driver it is 22 to 59.

**How it draws.** Not as 3D shapes: walls, floors and sprites are cut into strips one pixel wide, about 5,000 a frame, already flattened by the PC. Each brightness is a palette of its own.
That cost 97 KB a frame standing still and up to 158 on the move. Since 1 January 2027 a strip goes as what changed since the last one: 28 KB standing still, and up to about 60 when new textures come into view.
Every corner has the same 1/w, so there is no distance in what it sends. Bump mapping and ambient occlusion do nothing.
