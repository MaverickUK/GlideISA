# The settings programs 0.1

| File | For |
|---|---|
| `GLIDMIND.EXE` | GlideMinder, for DOS |
| `GLIDESET.EXE` | Glide ISA Properties, for Windows 95, 98 and Me |
| `GLIDEISA.CPL` | Optional: puts the Windows program in the Control Panel |

Both write `GLIDEISA.CFG`, the small text file that the drivers read. Neither needs the card: the preview is drawn by the PC itself, through the same steps as the picture on the card.
**Both programs start and run on [one real PC](../docs/status.md#first-run-on-a-real-old-pc-a-packard-bell), with Windows 95.** The rest was tested in simulation: DOSBox, and Wine acting as Windows 98.

![GlideMinder](../docs/settings-dos.png)
![Glide ISA Properties](../docs/settings-windows.png)

## GlideMinder, for DOS
A 286 or later with VGA and about 500 KB of free memory. A 486DX or better is comfortable; a mouse is optional.

    GLIDMIND                    choose from the list, F2 looks for games on the hard disks
    GLIDMIND C:\GAMES\QUAKE     go straight to one game

`/16`, `/8` and `/4` make it use fewer colours if the picture is wrong. `/4` is plain VGA and works on any card.
Settings are for one game, and saved in its folder. The list of games is in `GLIDMIND.INI`, next to the program.

## Glide ISA Properties, for Windows
Copy `GLIDESET.EXE` anywhere and run it. For the Control Panel, put it and `GLIDEISA.CPL` in `WINDOWS\SYSTEM`; nothing else is installed.
Settings are for all games (`GLIDEISA.CFG` in the Windows folder), or for one (Game Profiles). A game's own file wins, and the shared one is then not read at all.
The shared settings reach Windows games only. DOS games read just the file in their own folder.

## The picture settings
All are off unless chosen, and then the picture is what it was before driver 0.16. They need driver 0.16 and `glide_pi` 0.12. The work is done by the Pi, so none of them costs the PC or the ISA bus anything.

| In `GLIDEISA.CFG` | What it does |
|---|---|
| `AUTHENTIC=1` | Looks like a real Voodoo: 16-bit colour, dithering and the Voodoo's output filter. Turns the improvements below off |
| `AA=FXAA`, `MSAA` or `TBUFFER` | Smooth edges: a filter over the finished picture, four samples in each pixel, or four pictures blended as on a Voodoo 5 |
| `SCALE=1`, `800`, `1024` or `2` | The size the Pi draws at: the game's own, 800 x 600, 1024 x 768, or twice as wide and high. The monitor follows if it can. Never smaller than the game asks for, and not together with the T-buffer |
| `FILTER=POINT`, `BILINEAR` or `TRILINEAR` | Texture filtering, whatever the game asks for |
| `SHARP=1` to `3` | Sharper distant textures |
| `COLOR=16`, `DITHER=1`, `OUTFILTER=1` or `2` | Voodoo colour, step by step. The output filter is that of the Voodoo 1 and 2, or the Voodoo 3 |
| `BLUR=1` to `3`, `DOF=1` to `3` | Motion blur, depth of field |
| `BLOOM=1` to `3`, `VIBRANCE=1` to `3` | Glow around bright things, stronger colours |
| `STYLE=MONO`, `GREEN`, `AMBER` or `CEL` | Black and white, a green or amber monitor, or a drawn look with outlines |
| `STYLE=VGA`, `EGA` or `CGA` | As an older card would show it: 640 x 480 with 256 colours, or 320 x 240 big pixels with 16 or 4 (renderer 0.40 or later) |
| `STATS=1` or `2` | Frame rate, or everything, in the corner of the picture. Everything also lists the effects that are switched on (renderer 0.17). An effect can be on and have nothing to work with in a game |

The other settings are in the [DOS driver's list](../driver/dos/README.md).

**What they cost has been measured on a Pi Zero 2 W**, the card's own: [the figures](../docs/status.md#first-run-on-the-cards-own-pi-a-zero-2-w). All but the T-buffer fit in 60 frames a second when tried one at a time on a simple scene, and `AA=MSAA` gets its four samples. `./glide_pi --looks` measures it again.

## The start-up animation
When a game switches the card on, the Glide ISA logo spins in over a circuit board, as 3dfx's cards had theirs. `INTRO=OFF` turns it off, and `INTRO=FIRST` shows it only for the first game since the PC was switched on.
- The PC sends 8 bytes, and the Pi draws the rest. The game goes on loading meanwhile.
- The game's first picture waits until it is over: about 3 seconds, counted from when the card was opened. A game that takes longer to load finds it still there, and it then fades out in 0.3 seconds.
- A game that opens the card again within 15 seconds, for another resolution say, does not get it twice.
- It needs driver 0.17 and `glide_pi` 0.14. With an older one there is no animation and no wait.

## Overclocking the Pi
Two sliders, for while that game is open. Both are at normal unless moved.

| Line | Speeds, in steps of 25 MHz | What it gains, on a Pi Zero 2 W |
|---|---|---|
| `PISPEED=1150` | The processor: 1000 (normal) to 1300 | Busy Quake scenes: 3 to 9% at 1100, 11 to 16% at 1200. Light ones 1% |
| `PIGRAPHICS=325` | The graphics: 300 (normal) to 400 | About 6% at 350 with several effects on |

The bar under each slider shows the risk:

| | Processor | Graphics |
|---|---|---|
| Green: low risk | up to 1100 | up to 325 |
| Yellow: some risk | up to 1200 | up to 350 |
| Red: may freeze | up to 1300 | up to 400 |

- The ISA bus and the PC are not changed.
- **Side effects:** the Pi runs warmer and takes more power from the PC's 5 volts. An overclocked part can freeze or draw wrongly.
- **It cannot stop the card from working.** The Pi always starts at its normal speed, and nothing is written to its SD card.
- Before a game runs fast, the Pi checks its processor and graphics against known results, in about 0.1 seconds.
- At 80 °C it goes back to normal until it is below 70. It also goes back 30 seconds after the last picture.
- If the voltage drops, a check fails or something freezes, it stays at normal speed until the PC has been switched off and on.
- `STATS=2` shows the speeds, such as `1150/325`, while it is on, or why it is not: `TOO HOT`, `LOW 5V`, `FAILED` or `HUNG`. Nothing there: the Pi cannot do it.

It needs driver 0.19, `glide_pi` 0.16, a Zero 2 W and the [quick start](../pi/README.md#the-quick-start). [What was measured](../docs/status.md#overclocking-the-pi).

## How it works
| File | Job |
|---|---|
| `common/model.c` | Every setting, its choices, the presets, and reading and writing the file. Keeps comments and lines it does not know |
| `common/scene.c` | The preview, a row at a time |
| `common/topics.c` | The explanations and the history |
| `dos/`, `windows/` | The programs. `dos/fonts.c` comes from `make_fonts.py` |

A new setting needs a line in `common/model.c`, the same name in `driver/dos/src/setup.c`, bits in `pi/src/glide_stream.h`, and the work itself in `pi/src/post.c` or `render.c`.

## Building and testing
    make WATCOM=/path/to/watcom          # build/
    make WATCOM=/path/to/watcom test     # needs gcc, DOSBox, 32-bit Wine, Xvfb and xdotool

The tests write files with the programs' code and read them with the driver's, then work both programs with a pretend keyboard and mouse and look at the files they leave.
