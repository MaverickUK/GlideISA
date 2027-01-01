# Quake for DOS on Glide ISA

Builds two DOS programs from id's released source, so the same scene can be compared with and without the card:

| Program | Draws with | Size |
|---|---|---|
| `QGLIDE.EXE` | id's GLQuake code, on our small OpenGL ([`driver/opengl`](../../driver/opengl/minigl.c)), on `GLIDE2X.OVL` | 640x480 |
| `QSOFT.EXE` | id's software renderer in plain C, on ordinary VGA | 320x200 |

![Software on the left, Glide on the right](../../docs/quake-comparison.jpg)

**Tested in DOSBox, and on a Pentium MMX 200 with a pretend card, which only waits as long as the bus would.** The card itself has not run it. Results and frame-rate estimates are in [docs/status.md](../../docs/status.md).

## Build
```
WATCOM=/path/to/watcom ./build.sh        # fetches id's source, writes to build/
```

## Run
1. Put the program, `DOS4GW.EXE` and `GLIDE2X.OVL` in one folder.
2. Add game data in `ID1`: Quake's own, or the free [LibreQuake](https://github.com/lavenderdotpet/LibreQuake), whose `lite` release was used here.
3. Start it, for example `QGLIDE.EXE +map start` or `QGLIDE.EXE +timedemo demo1`.

| Option | Does |
|---|---|
| `-mem N` | Megabytes of memory to use |
| `-frames N` | Quit after N level frames: of a timed demo, or in all of a game, or of the demos Quake plays when it starts with no commands |
| `-shots A B C` | Record these frames: `QSOFT` writes `S<frame>.PPM`, `QGLIDE` logs which picture on the card it was |
| `-nomtex` | Draw walls twice, as with one texture unit |
| `-play` | Count frames in a level, not in a demo |

`test/walk.cfg` and `test/go.cfg` play a fixed walk, for comparing: `-play +exec walk.cfg +map lq_e0m6 +exec go.cfg -frames 60 -shots 58`

## Limits
- No sound or network play.
- `SHAPES=ON` in `GLIDEISA.CFG` makes `QGLIDE.EXE` nearly three times as fast on that PC. It needs renderer 0.34 on the Pi.
- id's assembly is switched off, so **both programs are slower than the originals**. Do not use `QSOFT.EXE` to judge the original's speed.
- The two versions can differ slightly in the same frame: monsters move with some randomness.
- LibreQuake sets blocky textures; `gl_texturemode GL_LINEAR_MIPMAP_NEAREST` smooths them.
- GLQuake needs a large stack (it recolours the player's skin on it). With 256 KB it crashed at the first level frame; it now has 1 MB.
