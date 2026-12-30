# Mods: night in GTA, a torch for Lara

A mod changes how the Pi draws one game, chosen by the game's name (`GS_NAME`). The PC sends nothing more, so the ISA bus carries nothing more.
Both are experiments, off unless asked for. There is no system for adding others yet: these two are part of `glide_pi` (`pi/src/night.c` and `torch.c`).

## A torch for Lara, in Tomb Raider

![Lara at a wall and running through a door: as it is, with the torch, and with the torch and bump mapping](tomb-torch.jpg)

Drawn by a Pi Zero 2 W from a recording. Left: the game as it is. Middle: the torch. Right: the torch, with bump mapping on High. Switch it on with **A torch for Lara, in Tomb Raider** on the [web page](../experiments.md#the-web-page), or `--lab TORCH=1`.

- The rest of the level gets darker, and the torch lights what is in front of her, whichever way she faces.
- **Bump mapping works with it.** The game has no light maps, so without the torch there is nothing for bumps to work with. The light now has a place, and the grain of the stone changes as she moves.
- Menus, text and the health bar stay as they are.
- Nothing casts a shadow: the light goes through animals and round corners.

**Speed on a Zero 2 W**, 640x480, from the recording: 196 frames a second without it, 128 with it, 91 with bump mapping on High. In play through the BB48R it is 30 in small rooms and about 20 in a big cave, with or without the torch.

How it works: each corner comes with its distance, so the Pi can work out where it is and which way each surface faces. Lara is found by her shadow. It lies flat on the floor and turns with her, so it gives her place, which way is up and which way she looks.

Not tried: swimming, climbing, slopes, and the inventory with the torch on. Where the game draws no shadow for Lara, the torch should fade out.

## Night in GTA, with headlights

![Three cars in a street](gta-night-412.jpg)
![A junction](gta-night-500.jpg)

Drawn by a Pi Zero 2 W from a recording of GTA's 3dfx demo. Switch it on with **Night with headlights, in GTA** on the [web page](../experiments.md#the-web-page), or `--lab NIGHT=1`.

- Everything that drives has headlights and tail lights: cars, buses, lorries, and motorbikes with one of each. Buildings and other cars block the beams.
- Parked cars are dark. Lamps come on when a car first moves over the street, and stay on while it is in view. So traffic that is already waiting when it comes into view is dark until it drives off.
- Lit windows are found by their colour. Five shining signs from the demo's first streets are known by their pictures.
- Text keeps its colours.
- There are no street lamps. In the first mock-up they looked placed at random. They should be real ones that stay in place in the street.

**Speed on a Zero 2 W**, 640x480: 64 to 71 frames a second at night, about 218 by day. In play through the BB48R it is 23 either way, which is what DOSBox and USB allow.
Night is left out, without a message, with multisampling, the T-buffer or more than one view.

### What the recording shows
1,470 frames of one level, about 50 shapes in each.

| Question | Answer |
|---|---|
| Where is the light blocked? | Each corner of the street and buildings comes with its distance from the camera. The street is at 320, and each storey is 64 nearer. So the Pi can tell a road from a roof |
| Which shapes are cars? | Cars, people, trees and text all come at distance 1. Cars can be told by the size and shape of the solid part of the picture. Tried on all 1,034 sprites in the demo's `STYLE001.G24`: it finds every car and bus. Some objects and explosions look like cars too, but they do not drive |
| Is a car parked? | The street's tiles form a grid, which tells how the camera moves. Over the street, parked cars stay within 0.05 of a tile, and driving ones pass 0.12 within a few frames |
| Which end is the front? | The bottom edge of the picture, on every car looked at |
| Can a picture be recognised? | Yes, but only by the part the game uses. The rest of the texture is left over from other pictures and changes |
| Does the size stay the same? | No. The camera climbs as the player drives faster, so beams are measured in car lengths |

### Not known
- Street lamps that stay in place as the view moves. The game sends no position in the city, so they must be tied to street pictures. The movement can now be followed, which should help.
- Damaged cars, police cars, night colours for other cities, and the full game: only the demo's first streets have been recorded.

[tools/night](../../tools/night) holds the scripts that read the recording and made the first mock-ups.
