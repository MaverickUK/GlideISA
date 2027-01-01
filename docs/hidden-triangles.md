# Triangles hidden behind others: tried, and left
1 January 2027. **In short: the driver can find some of them, but finding them costs the PC more time than sending them.** The trial made Carmageddon 2 slower, so it is not in the driver.

All of this is from recordings and an emulated Pentium. Nothing ran on a real PC or with the card.

## The question
The driver already leaves out triangles that face away, lie off the screen, or are [too small to see](status.md#triangles-too-small-to-see). Triangles behind a hill or a wall still go over the bus, and the Pi then finds that none of their pixels show.

In five recorded frames of Carmageddon 2's Direct3D demo, 30 to 39% of the triangles sent were hidden like this by something drawn **before** them. (What is covered by something drawn later cannot be known in time.) Without the cost of finding them, that looked like 4 to 12 ms a frame.

## What was tried
A full depth picture would cost far more than it saves, so the trial keeps a coarse one. The screen is split into blocks, and each remembers how near the solid surface covering it is.

- **Covering**: only one large, solid triangle or polygon that fills a whole block by itself counts.
- **Checking**: a triangle is left out if its nearest corner is behind every block it touches. Those touching more than three blocks either way are not checked.
- **When it is safe**: the depth test must be the usual "nearer wins". See-through surfaces, cut-outs and a colour key never cover. Clearing the screen or changing the kind of depth starts again.

## What it finds
Simulated first, hidden triangles found in each frame:

| Frame | Sent | Hidden | Found, blocks of 32x32 | 16x16 |
|---|---|---|---|---|
| 400 | 2,122 | 633 | 188 | 267 |
| 600 | 1,873 | 554 | 118 | 148 |
| 1000 | 1,021 | 336 | 18 | 41 |
| 2400 | 2,081 | 813 | 440 | 530 |
| 3000 | 2,579 | 843 | 393 | 495 |

None of those left out would have shown. Adding up small pieces until a block is full did better in the two lighter frames (600 and 1000) and worse in the others, for 5 to 34 times as many updates.

Then in a copy of the driver, bytes saved in whole recordings. This is the most it could do, as it never stopped looking:

| Recording | 32x32 | 16x16 |
|---|---|---|
| Half-Life: Uplink | -11.6% | -20.2% |
| Carmageddon 2, Direct3D | -2.1% | -6.2% |
| Carmageddon 2, 3dfx | -0.4% | -0.8% |
| Quake, three recordings | 0 to -0.6% | -0.4 to -1.2% |
| Need for Speed II SE, Tomb Raider, GTA, Blood | 0 | 0 |

**Why many games gain nothing:** Blood and GTA do not use the depth test. Tomb Raider draws everything with a colour key, and Need for Speed II SE with blending on, so nothing counts as solid. Quake's levels hold little that is hidden by something drawn earlier.

## What it costs
Three Carmageddon 2 frames through the real DLLs, in ms at 200 MHz with the bus at 3.5 MB/s (an estimate). The work saved on triangles left out is already counted.

| Frame | | Without | 32x32 | 16x16 |
|---|---|---|---|---|
| 400, busy | Processor + bus | 16.8 + 14.1 = **30.9** | 19.2 + 13.4 = **32.6** | 19.9 + 13.1 = **33.0** |
| 3000, busy | | 19.4 + 14.2 = **33.6** | 21.6 + 12.5 = **34.1** | 22.2 + 12.1 = **34.3** |
| 1000, light | | 7.8 + 5.8 = **13.6** | 9.6 + 5.8 = **15.4** | 10.3 + 5.8 = **16.1** |

## Why it was left
- **Every triangle pays, few are left out.** Even in the best frame three in four triangles are sent anyway.
- **It is worst where it helps least.** A light frame costs 1.8 ms more for nothing.
- **Tuning would not change much.** A guess, not a measurement: a check written as carefully as the rest of the driver might win 1 to 2 ms in the busiest frames, with light ones still a little slower. That does not bring a game to 30 frames a second by itself.
- **It adds risk.** A mistake makes things vanish from the picture, and the rules for when it is safe are many.

## Not done
- **The pictures were not compared.** Only the simulation checked that nothing visible was dropped; the trial driver's pictures were never looked at.
- Half-Life was not timed. It gains most in percent, but its frames are small: about 19 KB in the busiest tenth, where the trial saves 2.7 to 4.3 KB, or 0.8 to 1.2 ms of bus.
- The driver's tests were not run with it.

## If someone picks it up again
It would be worth another look if the real bus turns out much slower than 3.5 MB/s, as every byte saved is then worth more, or for a game that draws near things first and hides a lot.

1. The trial is kept in [trial.patch](hidden-triangles/trial.patch), against the commit "Triangles too small to see are not sent" (`ebe84a6`): `git apply docs/hidden-triangles/trial.patch`. `BLK` is the block size: 5 for 32x32, 4 for 16x16. The code is rough: screen writes to the depth buffer do not clear the blocks yet, and our OpenGL's own path does not check at all.
2. Make the check itself cheaper first. It works on corners before the driver has turned them into whole numbers, and the same corners are then worked out again.
3. Time a light frame as well as a busy one, and compare pictures before believing a gain.

A cheaper idea, not tried: a game's own code knows whole objects. Dropping a hidden car at once costs one check instead of hundreds, but that means changing the game.
