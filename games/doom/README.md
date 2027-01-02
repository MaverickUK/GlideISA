# Doom with lights and shadows: a mock-up

Shows how Doom could look if the Pi drew it. Doom's own engine plays a recorded demo, and the same moment is drawn again at 640x480 with OpenGL ES 2, as on the Pi. The drawing is in [games/lit](../lit), shared with the [Wolfenstein mock-up](../wolfenstein).

- Lamps, torches, fireballs, explosions, gunfire, slime and lava light the room, up to eight at a time and three on any one surface.
- Walls and monsters cast shadows. Walls and floors have bumps and shine.

**This is a simulation, not a driver.** Nothing here has run on a 386 or through the card. The plan is in [docs/status.md](../../docs/status.md), under "Ideas for next".

## On the Pi
`./doomsim -iwad doom.wad -live` plays Doom's own loop of title pictures and demos on the monitor, in real time. Stop the normal renderer first: `sudo systemctl stop glide_pi`. There is no sound, and it cannot be played.

Its own web page is on port 8080 of the Pi (`-web N` for another port). The normal page is part of `glide_pi`, which is not running then. Changes show at once, and the look is kept in `doom-look.txt`, next to the program:
- **Game:** go to any of the four demos, repeat one, pause or play in slow motion. Changes still show while paused.
- **Lights and surfaces:** strength, colour, which kinds of things give light, shadows, bumps and shine, or Doom's own lighting to compare.
- **Picture:** glow, smooth textures, black and white, green or amber, and drawing at 320x240.

On a Pi Zero 2 W at 640x480 (2 January 2027), over five seconds at a time: demo 1 at 38 to 51 frames a second, demo 2 at 35 to 45 except for one stretch at 29. Doom itself moves 35 times a second, so anything above that repeats a picture. Here the Pi runs the game as well; with the card, the PC would.

The lights on walls and floors are worked out at half size, and a few shadow pictures are redrawn each frame, in turn.

## Build
On Linux, with the packages that `pi/` needs, curl and Python 3:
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
| `-bench -time 2` | Draws without a monitor and prints how long each step takes |
| `-count` | Draws nothing. Prints the bytes a PC would send for each frame (an estimate), and whether a gun is firing |

## Licence
GPL-2.0-or-later, because it becomes part of Doom. The engine comes from [doomgeneric](https://github.com/ozkl/doomgeneric).
