# Mods: an idea, not built

A mod would change how the Pi draws one game, chosen by the game's name (`GS_NAME`). It needs nothing more from the PC, so nothing more on the ISA bus.
The first idea is night in GTA, with headlights.

![Three cars in a street](gta-night-412.jpg)
![A junction](gta-night-500.jpg)

These are mock-ups: made on a computer by [tools/night](../../tools/night), from a recording of what GTA's 3dfx demo sends the card. **The Pi does not do this yet, and how fast it would is not known.**
The street lamps, and which pictures are shining signs, were placed by hand. Cars, their lamps, the shadows and the lit windows were found by rules.

## What the recording shows
1,470 frames of one level, about 50 shapes in each.

| Question | Answer |
|---|---|
| Where is the light blocked? | Each corner of the street and buildings comes with its distance from the camera. The street is at 320, and each storey is 64 nearer. So the Pi can tell a road from a roof |
| Which shapes are cars? | Cars, people, trees and text all come at distance 1. Cars can be told by the size and shape of the solid part of the picture. Tried on every fifth frame: nothing else was taken for a car. It missed the motorbike, and sometimes a car partly off the screen, which needs remembering from when it was whole |
| Which end is the front? | The bottom edge of the picture, on every car looked at |
| Can a picture be recognised? | Yes, but only by the part the game uses. The rest of the texture is left over from other pictures and changes |
| Does the size stay the same? | No. The camera climbs as the player drives faster, so beams are measured in car lengths |

## Not known
- The speed on a Pi Zero 2 W.
- Street lamps that stay in place as the view moves. The game sends no position in the city, so they must be tied to street pictures, or the movement followed.
- Damaged cars, police cars, night colours for other cities, and the full game: only the demo's first streets have been recorded.
