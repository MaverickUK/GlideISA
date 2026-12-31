# To do: one lighting system for many games

Agreed as a direction on 31 December 2026. Nothing here is built yet, except where it says so. [What exists today](README.md) is made for one game each.

**The aim:** the lights, shadows, bumps and mist are written once. Each game adds a short profile, not new code. The PC sends nothing more, so the ISA bus carries nothing more.

## Steps
- [ ] **1. Quake: a torch in first person, with shadows.** The light sits beside the camera, so there is no player to find. It runs in DOSBox on the desk, and there are recordings.
- [ ] **2. Quake: rockets and explosions light the room.** Quake brightens the walls near an explosion by itself, so this mainly adds shadows and finer detail.
- [ ] **3. Move the shared parts out of `torch.c`** into one lighting system, with a profile for each game. Tomb Raider must look the same as before.
- [ ] **4. The same code on Extreme Assault.** This tells whether it really is general.
- [ ] **5. Things that glow give light, in any game.** Many games draw explosions, lasers and fire by adding brightness, and the Pi can see that. Check it first in recordings of several games.
- [ ] **6. One more of each kind:** see the table below.

Each step: pictures first, then installed when Peter has seen them.

## What a profile holds
- The field of view, and what a distance of 1 means
- How to find the player, if the game shows them
- What glows, and what colour its light is
- What belongs to the status bar, menus and the weapon in view, and must stay as it is

## What the Pi knows, and what it does not
| It gets | So it can work out |
|---|---|
| Each corner's place on the screen and its distance | Where every surface is, and which way it faces |
| The textures | Grain for bumps, holes in leaves, and pictures it can recognise |
| How each shape is drawn | What is solid, see-through or glowing |
| A whole frame, held before it is drawn | Shadows |

It does not know what a thing is, where it is on the map, or anything out of view. The game's own light is mostly part of the colours: it can be made darker or added to, but not cleanly taken out.

## Ideas by kind of game
Not tried, unless it says so.

| Kind | Games that run with our driver | Ideas |
|---|---|---|
| First person | Quake, Quake II, Half-Life, Unreal Tournament, Turok, Outlaws, Extreme Assault | Torch, gunfire and rockets that light the room |
| Third person | Tomb Raider (**done**), Tomb Raider II, Redguard, Die by the Sword | Torch or lantern, once the player can be found |
| Driving | GTA (**done**), POD, Need for Speed II SE, Carmageddon 2, Burnout, Motocross Madness | Night, headlights, brake lights, wet roads |
| Flying and vehicles | Incoming, Shadows of the Empire, Archimedean Dynasty | Lasers and explosions that light the ground, a submarine's searchlight |
| Its own | Jedi Knight | A lightsabre that lights the room |
| Any | | Mist, beams of light, shiny floors that reflect what is on the screen |

Quake, Tomb Raider, GTA, Extreme Assault, Redguard, Burnout and Archimedean Dynasty are DOS games, so they run on the desk now. The others need Windows: only simulated until there is a card.

## What it may cost
Measured on a Zero 2 W in Tomb Raider at 640x480: 143 frames a second with the torch, 77 with shadows and gunfire. The game asks for 30.
- Lights without shadows should be cheap, if they are all added in one pass after the scene is drawn. Not measured.
- A light with shadows is dear: the scene is drawn again for it. Plan for one or two.
- Ray tracing, or light that bounces round a room, is too much for this GPU.
