# Wolfenstein 3D with lights and shadows: a mock-up

Shows how Wolfenstein 3D could look if the Pi drew it. The game's own engine plays its four recorded demos, and the same moment is drawn again at 640x480 with OpenGL ES 2. The drawing is shared with the [Doom mock-up](../doom), in [games/lit](../lit).

- Lamps, chandeliers, stoves, gunfire, rockets and treasure light the rooms.
- Walls, doors and guards cast shadows. Walls have bumps and shine.
- The game's floors and ceilings are one plain colour. Here they keep that colour and have worn stone tiles; the web page can turn the tiles off.
- The demos move about 23 times a second. The places in between are worked out as well, for smoother movement.

**This is a simulation, not a driver.** The Pi runs the game as well as drawing it. Nothing here has run on a 386 or through the card.

## Build
On Linux, with the packages that `pi/` needs, curl and Python 3. Bring your own full copy of the game, version 1.1, 1.2 or 1.4, as `*.wl6` with the names in small letters. Only 1.1 or 1.2 data (the two cannot be told apart here) has been tried. No game data is in this repository.
```
./build.sh ~/wolf3d        # the folder with the .wl6 files. Fetches the engine's source, writes to build/
```

## Run
From the folder with the `.wl6` files:
```
wolfsim -live                                             # on the monitor, in real time
wolfsim -demo 1 -from 100 -to 200 -step 50 -out /tmp/f    # pictures
```
`-live` also starts a web page on port 8080, with the same controls as the Doom mock-up's. The look is kept in `wolfenstein-look.txt`, next to the game's files. On a Pi, stop the normal renderer first: `sudo systemctl stop glide_pi`. The other options are in [Doom's README](../doom/README.md); `-demo N` takes the place of `-iwad` and `-timedemo`.

On a Pi Zero 2 W at 640x480 (2 January 2027), read from the web page once a second over one round of the demos:

| Demo | Usual frames a second | Lowest | Seconds under 30 |
|---|---|---|---|
| 1 | 38 | 18 | 5 of 21, near the end, in a room with many lamps |
| 2 | 37 | 29 | 1 of 31 |
| 3 | 41 | 32 | none |
| 4 | 56 | 46 | none |

## The demos of version 1.1
- They are stored differently from those of 1.4: each step has a fourth byte, the length of the step. Wolf4SDL reads only the newer kind, so `wolfsim.c` reads both.
- 1.1 also seems to have used its random numbers a little differently, so the guards do not do exactly what they did when the demos were recorded. All 256 places to start in the list of random numbers were tried, and the best is used for each demo. Demos 1 and 2 play to their end. In demo 3 the player dies after about three quarters, and in demo 4 a little before half way.

## Licence
Our code here is GPL-2.0-or-later. The engine is fetched from [Wolf4SDL](https://github.com/KS-Presto/Wolf4SDL) and is not in this repository. Wolf4SDL says that id's source may be used under id's own limited licence or the GPL; id's release of 1995 came with the limited licence only. Check this before sharing a finished program.
