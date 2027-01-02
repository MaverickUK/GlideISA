# Performance record
Every change that made games faster, oldest first. The aim: a steady 30 frames a second or more, which leaves 33 ms for everything in a frame.

**How each figure was found matters, so each row says so:**
- **PC**: timed on the Packard Bell (Pentium MMX 200), with a pretend card. Its bus speed, 3.5 MB/s, is an estimate.
- **Pi**: timed on the real Pi Zero 2 W.
- **Count**: bytes counted in recordings of games. Exact, but not a time.
- **Model**: clocks counted on an emulated Pentium. A real one has been 1.2 to 1.3 times slower in most measurements.
- **DOSBox**: a whole game at a fixed number of instructions a second.

**Nothing here has been timed with the card itself, which has not run yet.** Rows cannot be added up: they were measured on different games and against different versions.

| Date | Change | Who gains | Before | After | Found by |
|---|---|---|---|---|---|
| 29 Dec 2026 | Driver 0.15: shared corners worked out once, slow instructions avoided | All games | 1,231 clocks a triangle | 571 | Model |
| | | Quake, demo 2 | 20.3 frames a second | 31.1 | DOSBox |
| 30 Dec | The Pi reads the card with its SMI hardware | All games | - | 6.8 MB/s, more than the ISA bus brings | Pi, real wires |
| 31 Dec | Driver 0.21: smaller tables, memory read before it is written | All games | 805 clocks a triangle, 3,381 a wall | 614, 2,748 | PC |
| 31 Dec | Repeated textures moved by whole repeats, and 1/w in steps | Quake, demo 2 | 100% of the bytes | 67% | Count |
| | | Tomb Raider | 100% | 92 to 93% | Count |
| 31 Dec | The busiest code in Pentium assembly | All games | 616 clocks a triangle, 2,737 a wall | 530, 2,291 | PC |
| 31 Dec | 1/z worked out from 1/w | Games with a z-buffer: Carmageddon 2 | 78.7 KB a frame | 62.3 | Count |
| 31 Dec | The Pi remembers monsters, with `SHAPES=ON` | Quake, demo 1 | 40.7 frames a second | 49.0 | PC |
| 1 Jan 2027 | The Pi remembers walls, water, skies and light too, with `SHAPES=ON` | Quake, demo 1 | 49.0 | 116.6 | PC |
| 1 Jan | Settings by number, and only the changed part of a texture | Tomb Raider, two recordings | 25.2, 36.0 MB | 21.3, 30.6 | Count |
| 1 Jan | Columns and rows sent as what changed | Blood | 7 frames a second | 22 to 59 | Pi, real wires, in DOSBox |
| 1 Jan | Corners of a whole texture take no bytes | Need for Speed II SE | 65.0 KB a frame | 44.2 | Count |
| 1 Jan | Renderer 0.38: many textures on one sheet | Need for Speed II SE | 31 frames a second | 82 | Pi |
| 1 Jan | Less work in `ddraw.dll` | Direct3D: Carmageddon 2, busiest frame | 39.3 ms, processor and bus | 33.3 | Model |
| 1 Jan | Triangles too small to see are left out | Need for Speed II SE | 100% of the bytes | 87 to 100% | Count |
| | | Quake, `SHAPES=OFF` | 100% | 89 to 99.5% | Count |
| | | Half-Life: Uplink | 100% | 93% | Count |
| | | Carmageddon 2, the same busy frame | 33.3 ms | 30.9 | Model |
| 2 Jan | Lights at half size, three to a surface, only what can be seen, and a few shadows redrawn at a time | Doom mock-up, demo 2, first 5 seconds | 169 ms a frame, each step timed alone | 44.5 | Pi |
| 2 Jan | Empty edges of pictures cut off; the room's own light worked out at half size; lamps reach less far; two lights to a guard; fewer reads for the glow; no reading back of old pictures; no floors in shadows | Wolfenstein mock-up, live, the slowest and fastest five seconds | 23 to 32 frames a second (demos 1 to 3) | 29.5 to 59 (all four) | Pi |

The details, checks and limits of each are in [status.md](status.md), mostly under [What it costs the processor](status.md#what-it-costs-the-processor).

## Tried, and not worth it
| Idea | Why not |
|---|---|
| Remembering 128 corners instead of 32 | 3% fewer bytes in Quake, but 20 to 44% more clocks a triangle |
| A shorter gap between writes to the bus | The PC's bridge forces most of the gap, so about 1% |
| Mesa's second thread on the Pi | The same speed in Need for Speed |
| Drawing triangles with the same texture together, on the Pi | 1,346 drawing calls would become 1,198 |
| Looking for too-small triangles in `ddraw.dll` as well | No gain in busy frames, up to 0.4 ms worse in others |
| [Leaving out triangles hidden behind others](hidden-triangles.md) | In Carmageddon 2 the check costs more than it saves: 0.5 to 1.7 ms slower in busy frames, 1.8 in a light one, with 32x32 blocks (model, not tuned) |
