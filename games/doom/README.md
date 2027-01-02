# Doom with lights and shadows: a mock-up

Shows how Doom could look if the Pi drew it. Doom's own engine plays a recorded demo, and the same moment is drawn again at 640x480 with OpenGL ES 2, as on the Pi.

- Lamps, torches, fireballs, explosions, gunfire, slime and lava light the room, up to eight at a time.
- Walls and monsters cast shadows. Walls and floors have bumps and shine.

**This is a simulation, not a driver.** Nothing here has run on a 386 or through the card. The plan is in [docs/status.md](../../docs/status.md), under "Ideas for next".

## Build
On Linux, with the packages that `pi/` needs, and curl:
```
./build.sh        # fetches Doom's source, writes to build/
```

## Run
Bring your own `doom.wad`. No game data is in this repository.
```
./doomsim -iwad doom.wad -timedemo demo1 -from 700 -to 720 -both -out /tmp/f
```

| Option | Does |
|---|---|
| `-from A -to B -step N` | Which frames to draw |
| `-out P` | Writes `P_00700.ppm` and so on |
| `-both` | Also writes Doom's own picture, as `P_orig_00700.ppm` |
| `-lit 0` | Doom's own light levels only |
| `-raw F` | Both pictures side by side, 1280x480, 24-bit, with no headers, for making a video |
| `-count` | Draws nothing. Prints the bytes a PC would send for each frame (an estimate), and whether a gun is firing |

## Licence
GPL-2.0-or-later, because it becomes part of Doom. The engine comes from [doomgeneric](https://github.com/ozkl/doomgeneric).
