# Experiments: what a 1990s card never did

In `glide_pi`, all off unless asked for. They are not in the DOS and Windows settings programs yet. With none on, 758 recorded Quake frames are exactly the same as from renderer 0.12.
**Tried on a PC with a software GPU, with recordings of our DOS Quake and LibreQuake's levels, and with the same kind of recordings on a bare Pi Zero W and Zero 2 W ([speeds](status.md#first-run-on-the-cards-own-pi-a-zero-2-w)). Not yet with a real card.**

![Quake on a Pi Zero W](experiments/real-pi.jpg)
Drawn by the Zero W's own GPU: nothing added, bump mapping; detail textures, ambient occlusion.

    ./glide_pi --play game.gs --lab BUMP=2,DETAIL=2,AO=2
    ./glide_pi --play game.gs --loop --pace 30 --web 8080          # then open http://<the Pi>:8080 and change things while it plays

The moving pictures below are short pieces of videos. Off is on the left of the gold line, on is on the right: the same frame of the same recording, brightened equally on both sides. No sound.

| `--lab` | What | State |
|---|---|---|
| `BUMP=1` to `3` | Bump mapping | Works well on Quake's rock and stone |
| `DETAIL=1` to `3` | Detail textures: grain that appears close up | Works on rock and other natural surfaces, and looks the cheapest. Wrong on doors and brickwork |
| `AO=1` to `3` | Ambient occlusion | Works. Not together with the T-buffer or multisampling: it is then left out, and `glide_pi` says so |
| `BETWEEN=1` | A made-up frame before each real one | The frames are good at 30 to 60. Showing them evenly in time is not done |
| `ENLARGE=2`, `4` | The game's textures, enlarged by the Pi | Works, in the background: a texture is sharpened a moment after it first appears |
| `PACK=folder` | Better textures from the SD card | Works |
| `NIGHT=1` | [Night in GTA](mods/README.md), with headlights | Works in the demo's first streets. No street lamps |
| `TORCH=1` | [A torch for Lara](mods/README.md), in Tomb Raider | Works, also with `BUMP`. `TORCH=2` adds shadows |
| `DUMP=folder` | Saves the game's textures, to make a pack from | Works |

"Cheapest" is by speed on the software GPU, which says little about the Pi: plain 118 frames a second, `DETAIL=2` 122, `AO=2` 86, `BUMP=2` 83, `BETWEEN=1` 42 (it draws the scene three times).

## Textures
[![A rock wall, plain and with detail textures](experiments/better-textures.webp)](experiments/better-textures.mp4)

*This piece shows detail textures. The video also has the enlarged textures and the pack. [Watch the whole video](experiments/better-textures.mp4)*

![One wall, four ways](experiments/textures.jpg)

A game's textures arrive once, when a level loads. `glide_pi` makes a number from the contents of each one and looks for a file of that name in the pack. If there is one, it goes to the GPU in place of the game's. The PC and the ISA bus do not notice.
The game's own smaller copies (mipmaps) are kept, so only what is seen close up changes. Light maps are left alone: they have no mipmaps.

**Enlarged by the Pi.** Each new pixel is a mix of the 16 old ones around it. Where the picture has an edge, the mix is stretched along it, so slanting edges stay lines. It sharpens, but it cannot know what was never there. On a Zero W, one 128x128 texture takes about 0.8 s at twice the size and 3 s at four times. So it is done in the background, and the game's own texture is shown until it is ready. Keeping the results on the SD card is not done.

**A pack made on a PC.** [`tools/textures/make_pack.py`](../tools/textures/make_pack.py) runs a neural network (Real-ESRGAN) that has learnt what rock, metal and wood look like, and makes up plausible grain. About 5 s a texture, once. Our three levels use 28 textures worth enlarging. The files can also be repainted by hand.
The tool leaves out results that no longer look like the original: 4 of the 28, all fine 64x64 patterns.
A pack made from a commercial game is that publisher's artwork. Share the tool, not the pack.

**Memory** is the limit: 24 textures at four times the size take 46 MB as they are now, and more with mipmaps. The Pi's GPU can read ETC1, which is an eighth of that. Not done yet.

**Detail textures** are Unreal's answer from 1998, and perhaps ours: the texture itself, 5 and 17 times smaller, fades in close up. It needs no files.
On rock it looks natural. On anything with a design, such as a door or brickwork, it prints tiny copies of the pattern. Next: a plain grain instead, or only on textures without a clear pattern.

## Bumps
[![A brick hall and a rocket, plain and with bump mapping](experiments/bump-mapping.webp)](experiments/bump-mapping.mp4)

*[Watch the whole video](experiments/bump-mapping.mp4)*

![Bump mapping](experiments/bumps.jpg)

The texture's brightness stands for its height. The light's direction is the nice part: Quake sends a light map for each wall, and it gets brighter towards the light. So the bumps are lit from where the level's lamps are. When a rocket goes off, Quake changes the light map, and the bumped walls around it light up too: it is at the end of the video.
That needs `gl_flashblend 0`. GLQuake normally draws a glowing ball in place of the light.
It needs a game that sends light maps as a second texture: Quake, Quake II and Half-Life do; most others do not.
The Pi's GPU has room for only a small calculation at each pixel, so the relief is one comparison with the wall a little nearer the light, without shine. The first version, with which the picture and video above were made, looked at more points and did not fit on the Pi.
The relief fades out far away, where it only made noise.
Seen: dark paint counts as a dent, and there is a visible step where the texture changes to its smaller copy.

## Ambient occlusion
[![A courtyard, plain and with ambient occlusion](experiments/ambient-occlusion.webp)](experiments/ambient-occlusion.mp4)

*[Watch the whole video](experiments/ambient-occlusion.mp4)*

![Ambient occlusion](experiments/occlusion.jpg)

Corners and creases get a little darker, because less light reaches them. It is worked out from the depth buffer at a third of the size, with 8 samples a pixel, and multiplied in before the game draws its status bar.
Quake's light maps already hold much of this for the walls, so games without them should gain more.

## Frame generation
[![The same turn with and without made-up frames](experiments/frame-generation.webp)](experiments/frame-generation.mp4)

*This piece is at one eighth of the speed. The video starts at full speed, and needs a screen of 60 Hz or more. [Watch the whole video](experiments/frame-generation.mp4)*

![A made-up frame](experiments/between.jpg)

DLSS 3 and FSR 3 work from finished pictures and guess how things moved. We have the triangles, so we can work it out:
1. Corners in both frames that sit at the same place on the same texture are the same corner.
2. For all that stands still, one map takes every corner from one frame to the other. We solve for it. It fits to within a tenth of a pixel, without knowing the game's lens.
3. Half of that map moves this frame's triangles half-way back. Things that move by themselves, such as monsters, are matched and put half-way; the player's gun stays with the player.
4. The last frame's walls are drawn first, to fill the edges.

The test: leave out every other frame of a recording, make it up, and compare it with the real one. Higher is closer; 6 dB is half the error.

| 30 to 60 frames a second | The last frame again | The two blended | Made up |
|---|---|---|---|
| Temple, with a fight, 277 frames | 20.6 dB | 22.6 dB | **26.8 dB** |
| Cave, 273 frames | 26.9 dB | 28.5 dB | **34.3 dB** |
| Temple, from 10 to 20 a second, 182 frames | 21.2 dB | 23.1 dB | 22.7 dB |

It was the closest of the three in 70 to 74% of the frames at 60. A shot, a flash or a change of view cannot be guessed, and from 10 frames a second the steps are too large.
What it costs: the real frame waits, so everything is about half a frame later, and the Pi draws about three times as much. The PC does nothing extra.

## The web page
[![A phone changing the picture of a running game](experiments/web-page.webp)](experiments/web-page.mp4)

*Recorded live, on a PC. [Watch the whole video](experiments/web-page.mp4)*

![On a phone](experiments/phone.png)

A small server inside `glide_pi` (`--web 80`). It shows what the game is showing, the frame rate, the bus and the Pi's temperature, and changes every picture setting while the game runs, between two frames.
It runs on cores 0 to 2 at a low priority: core 3 reads the card. If the page is slow or gone, the game does not wait for it.
The settings are in tabs, and the page opens on the one used last. **Games** holds those that work in only one game: the game's name, then what it adds.
Under each setting is one line about the choice that is in use. **Explain settings** hides or shows these lines, and each phone remembers which.
**Debug** chooses the figures on the monitor one by one: frame rate, ISA bus, triangles, the Pi's processor, graphics and temperature, and the effects in use. It can also show a badge, *Glide ISA ON* when a setting makes the picture better than the game's own, *OFF* when none does. 16-bit colour, dithering and a Voodoo's output filter do not count. **Reset settings** leaves this tab alone.
It names the game, from the name of the program that started it (`GS_NAME`; the titles are in `pi/src/names.h`). An unknown program shows its file name.
**Screenshot** saves the picture as a PNG, at the size the Pi draws it. The effects are in it. The figures and the badge are only on the monitor. While no game runs the page shows a test card.
It can only change the picture, and refuses requests from other web sites, but anyone on the same network can use it.

Not done: starting with the card, Wi-Fi set-up from a phone as Synth WiFi has, a name such as `glideisa.local`, and remembering settings for each game. The Pi has to be on the network first, which its own imager can set up.
Not known: whether Wi-Fi disturbs the reading of the card, how much it warms a Pi inside a PC case, and how well it gets out of one. The aerial is on the Pi's board, near the bracket.

The levels and artwork in the pictures are from [LibreQuake](https://github.com/lavenderdotpet/LibreQuake), [BSD-3-Clause](../LICENSES/LibreQuake-BSD-3-Clause.txt).
