# Windows 95/98/Me driver 0.13

| File | For |
|---|---|
| `glide2x.dll` | Games that use Glide 2.x |
| `glide.dll` | The first Voodoo games (1996 to early 1997), which use Glide 2.1. Complete in itself; needs no `glide2x.dll` |
| `opengl32.dll` | GLQuake and games built on Quake's engine. A small OpenGL that draws through `glide2x.dll`, like 3dfx's MiniGL |

**Not yet run on real Windows or with a real card.** Tested under Wine set to act as Windows 98, with a virtual card. [What has been tested](../../docs/status.md).
Needs `glide_pi` 0.10 or later. There is no driver for NT, 2000 or XP: they do not let programs use ports.

## Using it
1. Copy `glide2x.dll` into the game's folder, or `glide.dll` if that is what the game came with. For OpenGL games copy `opengl32.dll` there too. Keep the originals. Nothing goes in `WINDOWS\SYSTEM`.
2. The game's 3D picture comes out of the card's own HDMI. The normal screen goes on showing Windows.
3. Tell Windows to leave the card's address alone: Device Manager, Computer, Properties, Reserve Resources, Input/output, 0300 to 031F.
4. Settings go in `GLIDEISA.CFG`, in the game's folder or next to the DLL. They are the same as [for DOS](../dos/README.md). Errors go to `GLIDEISA.LOG` in the game's folder.

Games that use Glide 3 (`glide3x.dll`) or Direct3D are not covered.

## How it works
Windows 95, 98 and Me let any program use I/O ports, so there is no VxD or installer. `hw_win.c` is the only Windows-specific part of `glide2x.dll`; `glide.dll` adds `glide21.c`, with the calls Glide 2.2 dropped. The rest is
[the DOS driver's code](../dos/README.md). `opengl32.dll` is [`driver/opengl/minigl.c`](../opengl/minigl.c), also used by [Quake for DOS](../../games/quake/README.md), plus `wgl.c`.
It has every OpenGL 1.1 function so that games start, but the ones Quake-family games never use do nothing. Two textures at once (`GL_SGIS_multitexture`, which GLQuake and Quake II look for, and `GL_ARB_multitexture`), textures up to 256x256, no reading back.

## Building and testing
    make WATCOM=/path/to/watcom           # build/glide2x.dll, build/glide.dll and build/opengl32.dll
    make WATCOM=/path/to/watcom test      # needs 32-bit Wine and xvfb

To watch any Windows Glide program: `GLIDEISA_STREAM='Z:\tmp\x.gs' wine build/run.exe GAME.EXE`, then `glide_pi --play /tmp/x.gs`.
`run.exe` loads `card.dll` into the game, which catches the port instructions and answers as the card would. The DLLs under test are the real ones.
For OpenGL games also set `WINEDLLOVERRIDES=opengl32=n`.
