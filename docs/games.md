# Games

Our driver replaces the file a game loads: `GLIDE2X.OVL` (DOS) or `glide2x.dll` (Windows 95/98). Games with Glide built in talk straight to a Voodoo's registers and cannot work.
**None of these has been tried with a real card yet.** With the virtual card, the demos of GTA, Extreme Assault, Outlaws and Turok run, and so does Quake. The split comes from
[James Mackenzie's list](https://www.jamesfmackenzie.com/reference/dos-glide-games/),
[VOGONS](https://www.vogons.org/viewtopic.php?t=886) and [Glidulator's compatibility list](https://github.com/ElTentakel/Glidulator).

## DOS

| Should be possible | Notes |
|---|---|
| Grand Theft Auto | **The demo runs in DOSBox** ([details](status.md)). Uses the simple `guTex` texture manager and direct drawing |
| Tomb Raider | Only the later "Voodoo Rush" patch: `tumbrush.exe`, copied over `TOMB.EXE`. Tested with the demo's level: 28 KB a frame. The inventory has a black background. `BOARD=rush` is not needed |
| Descent II | The D2_3DFX patch, not D2VOODOO |
| Extreme Assault | **The demo runs in DOSBox**: menus, briefing and flight. 43 KB a frame in flight (busiest tenth 72), much of it the cockpit's radar and scrolling text |
| Carmageddon Splat Pack | The full game only. Its demo has Glide 2.11 built in and cannot work |
| Archimedean Dynasty | Tested with its demo: a mission plays and looks right, about 28 KB a frame |
| Screamer 2, Blood | The December 1996 Screamer 2 demo has no 3dfx support |
| Redguard | Tested with its demo: plays and looks right, about 84 KB a frame. The menu shows black where a picture of the game belongs |

## Free demos to test with
Playable demos their publishers gave away, from the [DOS Games Archive](https://www.dosgamesarchive.com/related-games/3dfx).
Copy our `GLIDE2X.OVL` over the one in the demo's folder. Program names are from Glidulator's test scripts.

| Demo | Start | Why it is a good test |
|---|---|---|
| Grand Theft Auto, `gta3dfx.zip` | `DEMOFX.EXE` in `GTA3DFX\GTADOS` | First choice: 2D scenery, `guTex` textures, direct drawing |
| Archimedean Dynasty | `AD3DFX.EXE` in `ADDEMO` | **Works.** Marks its cockpit in the depth buffer |
| Burnout: Championship Drag Racing, `burndemo.zip` | `BURNOUT.EXE` in `BURNDEMO` | Tested: a race, the garage and a drive look right, about 25 KB a frame while driving. Nothing wrong seen with motion blur on |
| Extreme Assault, [`xa_demo.exe`](https://archive.org/details/ExtremeAssault_1020) | `XA_3DFX.EXE`, after installing | **Works.** Cockpit drawn directly, over 3D |

| Cannot work | |
|---|---|
| Glide built in | Tomb Raider's first 3dfx patch, EF2000, Whiplash / Fatal Racing, Battle Arena Toshinden, Actua Soccer 96, VR Soccer 96, Starfighter 3000 |

## Windows 95 and 98
Tried under Wine with the virtual card: GLQuake, and the demos of [Outlaws](https://archive.org/details/outdemo_v2) and [Turok](https://archive.org/details/TUROK_201402). The rest have not been. Names are from VOGONS' lists
([1](https://www.vogons.org/viewtopic.php?p=219191), [2](https://www.vogons.org/viewtopic.php?p=810322)), which do not always say which Glide a game uses.

| Candidates | Notes |
|---|---|
| Quake (GLQuake) | **id's Windows source runs under Wine** with our `opengl32.dll` ([details](status.md)) |
| Outlaws | **The demo runs**: choose "3Dfx Glide 2.3" in `OLCFG.EXE`. Matches the software Voodoo by eye, except the in-game menu's background, which is plain purple: the game reads the screen back, and our card cannot. About 30 KB a frame |
| Turok: Dinosaur Hunter | **The 3dfx demo runs** into the first level. Matches the software Voodoo by eye. About 26 KB a frame (busiest tenth 42) |
| Need for Speed II SE, Need for Speed III, Unreal, FreeSpace | Heavy for ISA, Unreal most of all |
| POD | Works with our `glide.dll` ([tested](compatibility.md)). Patched to POD Gold it uses `glide2x.dll` ([source](https://www.vogons.org/viewtopic.php?p=275198)) |
| Quake II | Uses OpenGL. The test release runs with 3dfx's own `3dfxgl.dll` on top of our `glide2x.dll`. Our `opengl32.dll` has every call its source makes, but has not been run with it |

| Will not work | |
|---|---|
| Glide 3 games | Diablo II |
| Direct3D | Everything that only has Direct3D |

Quake also has [our own DOS build](../games/quake/README.md).
