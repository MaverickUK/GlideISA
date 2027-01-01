# Windows 95/98/Me driver 0.21

| File | For |
|---|---|
| `glide2x.dll` | Games that use Glide 2.x |
| `glide.dll` | The first Voodoo games (1996 to early 1997), which use Glide 2.1. Complete in itself; needs no `glide2x.dll` |
| `opengl32.dll` | GLQuake and games built on Quake's engine. A small OpenGL that draws through `glide2x.dll`, like 3dfx's MiniGL |
| `ddraw.dll` | Direct3D games up to DirectX 5, such as Incoming. DirectDraw and Direct3D, drawn through `glide2x.dll` |

**Not yet run with a real card.** On [real Windows 95](../../docs/status.md#first-run-on-a-real-old-pc-a-packard-bell) the DLLs load and find no card; no game has run there. Tested under Wine set to act as Windows 98, with a virtual card. [What has been tested](../../docs/status.md).
Needs `glide_pi` 0.11 or later, or 0.12 for the picture settings. There is no driver for NT, 2000 or XP: they do not let programs use ports.

## Using it
1. Copy `glide2x.dll` into the game's folder, or `glide.dll` if that is what the game came with. For OpenGL games copy `opengl32.dll` there too, for Direct3D games `ddraw.dll`. Keep the originals. Nothing goes in `WINDOWS\SYSTEM`.
2. The game's 3D picture comes out of the card's own HDMI. The normal screen goes on showing Windows.
3. Tell Windows to leave the card's address alone: Device Manager, Computer, Properties, Reserve Resources, Input/output, 0300 to 031F.
4. Settings go in `GLIDEISA.CFG`: in the game's folder, else next to the DLL, else in the Windows folder. The first one found is used. They are the same as [for DOS](../dos/README.md), and [`GLIDESET.EXE`](../../settings/README.md) changes them in a window. Errors go to `GLIDEISA.LOG` in the game's folder.

Games that use Glide 3 (`glide3x.dll`) or DirectX 6 and later are not covered.

## How it works
Windows 95, 98 and Me let any program use I/O ports, so there is no VxD or installer. `hw_win.c` is the only Windows-specific part of `glide2x.dll`; `glide.dll` adds `glide21.c`, with the calls Glide 2.2 dropped. The rest is
[the DOS driver's code](../dos/README.md). `opengl32.dll` is [`driver/opengl/minigl.c`](../opengl/minigl.c), also used by [Quake for DOS](../../games/quake/README.md), plus `wgl.c`.
It has every OpenGL 1.1 function so that games start, but the ones Quake-family games never use do nothing. Two textures at once (`GL_SGIS_multitexture`, which GLQuake and Quake II look for, and `GL_ARB_multitexture`), textures up to 256x256, no reading back.

## Building and testing
    make WATCOM=/path/to/watcom           # build/glide2x.dll, build/glide.dll, build/opengl32.dll and build/ddraw.dll
    make WATCOM=/path/to/watcom test      # needs 32-bit Wine and xvfb

To watch any Windows Glide program: `GLIDEISA_STREAM='Z:\tmp\x.gs' wine build/run.exe GAME.EXE`, then `glide_pi --play /tmp/x.gs`.

Where Wine cannot catch port instructions, as in a PC emulated on a Mac, `make direct` builds the same DLLs in `build/direct` so that they call the virtual card as a function. Put them and `card.dll` with the game and start it without `run.exe`. Never for a real card.
`make test-direct` runs the tests that way: all but the one without a card, which needs real ports.
`run.exe` loads `card.dll` into the game, which catches the port instructions and answers as the card would. The DLLs under test are the real ones.
For OpenGL games also set `WINEDLLOVERRIDES=opengl32=n`, for Direct3D games `WINEDLLOVERRIDES=ddraw=n,b`.

## Direct3D
[`driver/direct3d`](../direct3d): `ddraw.c` has surfaces and 2D, `d3d.c` has execute buffers, `DrawPrimitive`, textures, matrices and lights.
It only affects the game whose folder it is in; Windows' own `ddraw.dll` stays as it is. If a game has a 3dfx version, use that: it sends less.
Set `DDRAWISA=1` in the environment to get a log, `DDRAWISA.LOG`, or `DDRAWISA=2` for every 2D call too. `tests/d3dcompare.sh` compares it with Wine's Direct3D; [results](../../docs/compatibility.md#direct3d).
**Not yet run on real Windows.**
