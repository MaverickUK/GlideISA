# glide_pi 0.25: the Pi renderer for the Glide card

Reads the card's command stream and draws it on HDMI with the Pi Zero 2 W's GPU (OpenGL ES 2, no desktop needed).
**Tested on a PC with a software GPU and a model of the card, and [on a bare Pi Zero 2 W](../docs/status.md#first-run-on-the-cards-own-pi-a-zero-2-w). On HDMI too, with DOS games [through a BB48R](../docs/status.md#dos-games-on-this-desk-drawn-by-the-real-pi). Not yet with a real card.**
It needs card firmware 0.2 or later.

## Try it on a bare Pi Zero 2 W (no card)
The quick way is `./install/setup.sh`, then `./install/first_run.sh`: [before the card arrives](../docs/before-the-card.md). By hand:

Use Raspberry Pi OS Lite, 64-bit. Power the Pi from its own USB supply, **never while it is fitted to the card**.

    sudo apt update && sudo apt install -y build-essential pkg-config libegl-dev libgles-dev libgbm-dev libdrm-dev libgles2 libegl1 libgl1-mesa-dri
    git clone <this repository> && cd <it>/pi && make
    ./glide_pi --bench                # GPU speed, nothing shown
    ./glide_pi --looks                # the cost of each picture setting
    sudo ./glide_pi --link-speed      # how fast the card's pins can be read
    ./glide_pi --demo --stats         # test scene on HDMI, Ctrl-C to stop
    ./glide_pi --intro                # the start-up animation

Run these at the Pi or over SSH. `--demo` needs the display to itself, so stop any desktop first (`sudo systemctl stop lightdm`).
If it says permission denied, add yourself to the groups with `sudo usermod -aG video,render,gpio $USER` and log in again.

What to look for:
- `--bench`: the 500-triangle line is a busy ISA frame. It must be well above 30 frames/s, and the first line must name VC4, not llvmpipe.
- `--looks`: what each [picture setting](../settings/README.md#the-picture-settings) costs. If it says that multisampling is missing, `AA=MSAA` will do nothing. `--set AA=FXAA,BLOOM=1` tries some with `--demo` or `--play`.
- `--link-speed`: ISA delivers 3-4 MB/s at most, and the SMI line must be well above that. SMI is the Pi's own parallel port, and needs root. Without it the pins are read one at a time, which is only just enough. `--link-pins` asks for that.

## Use it with the card
`./install/setup.sh --card` does all of this, and `--undo` takes it back. By hand:

1. Add to `/boot/firmware/config.txt`: `enable_uart=0`, `disable_splash=1`, `boot_delay=0`. Remove `dtparam=spi=on` if it is there.
2. In `/boot/firmware/cmdline.txt` remove `console=serial0,115200` (GPIO14 and 15 carry data) and add, on the same line:
   `quiet isolcpus=3 video=HDMI-A-1:640x480@60D`. The last part forces the HDMI mode, so that boot does not wait for the monitor.
   `setup.sh` also adds `console=tty3 logo.nologo vt.global_cursor_default=0`, which moves Linux's own messages to another screen (Alt+F3 on a keyboard), and installs `glide_banner`, which shows GLIDE ISA instead.
3. `sudo make install && sudo systemctl enable glide_pi`

### The quick start
`./install/setup.sh --fast`, after `--card`: the card is ready 4.3 s after a reset, not 23, and nothing is written to the SD card. Only `glide_pi` runs, so there is **no network and no login**.
1. On a PC or Mac with Docker, once: `./install/mesa.sh` makes a small Mesa, and `./install/kernel.sh` a small Linux kernel. Copy `glide-mesa-armhf.tar.gz` and `glide-kernel-armhf.img` to `pi/install` on the Pi. Without them the start takes about 2.4 s and 2 s longer. Both are for a 32-bit system, the kernel only for a Zero 2 W.
2. `./install/setup.sh --try-fast`, then `sudo reboot "0 tryboot"`: one quick start of 90 seconds. The normal system then comes back by itself, with a report in `/boot/firmware/glide_try.log`.
3. `./install/setup.sh --fast` makes it the start for good.

To get back in, for example to update `glide_pi`: put the SD card in any PC and delete the last lines of `config.txt`, from "glide_pi quick start" on. `setup.sh --fast` turns it on again.
It also lets a game ask for a [faster processor and faster graphics](../settings/README.md#overclocking-the-pi) on a Zero 2 W. The Pi itself still starts at its normal speed.
If Linux freezes, the Pi's watchdog restarts it after about a minute. [What was measured](../docs/status.md#starting-quickly-and-losing-power-safely).

The card's PI_READY goes high once the renderer is running. If the renderer restarts, it ignores the card until the PC driver resets it.
`--record FILE` saves everything the card sends, and `--play FILE` draws it again on any Linux machine. That is the way to report a drawing bug.

New in 0.40: three more picture styles, as if the game ran on an older card: `STYLE=VGA` (640 x 480 with 256 colours), `EGA` (16) and `CGA` (4).

New in 0.39: starting the renderer for the card could stop the Pi's own firmware until a restart, about ten minutes or more after the last such start. It now asks the firmware for memory only once ([how it was found](../docs/status.md#the-pis-firmware-stops-answering)).
New in 0.38: a game that changes texture all the time is drawn with far fewer drawing calls: its small textures go together on one sheet. Need for Speed II SE went from 31 to 82 frames a second on a Zero 2 W. It starts by itself where it helps; `--no-sheet` turns it off, to compare.
New in 0.37: the web page's Debug tab can record a game and has a log of the last frames ([below](#finding-out-what-a-game-did)).
New in 0.36: understands the newest driver's corners that lie on a corner of their texture, which cost no bytes. Need for Speed II SE has many. Update it before the PC driver.
New in 0.35: a frame finished while a damaged block is being fetched again is still reported to the card. Before, the game could wait minutes for it when it closed.
New in 0.34: understands everything the newest driver source sends: remembered walls, water, sky, particles and light, settings by number, and Blood's strips as what changed since the last one. Palette textures with alpha are made quicker: Blood went from 41 to 44 frames a second on a Zero 2 W. A damaged block costs only what was in it. Update it before the PC driver; older drivers still work with it.
New in 0.26: understands the shorter 1/w of driver 0.21.
New in 0.25: strips one pixel wide with corners on the pixels' centres are drawn as a Voodoo does, and a texture is kept for each palette it is used with. Blood needs both. The web page has scales for the frame rate, the ISA bus, and the Pi's processor, graphics and temperature. Processor means our busiest thread, not counting the one that reads the card. Graphics needs the kernel's debugfs.
New in 0.24: Lara's guns light the room when they fire. In 0.23: shadows from her torch.
New in 0.22: [a torch for Lara](../docs/mods/README.md) in Tomb Raider, an experiment. Bump mapping works in its light.
New in 0.21: the web page shows a test card while no game runs. Its pictures, and those in DOSBox's window, were too dark in games that ask for more brightness, such as Tomb Raider. The monitor was right.
New in 0.20: at night, lamps for buses, lorries and motorbikes, and none on parked cars.
New in 0.19: [night in GTA](../docs/mods/README.md), an experiment. GLIDE ISA and the version on the monitor while the Pi starts, and with the turning logo until the first game. `--version`.
New in 0.18: the web page names the game (`GS_NAME`) and saves screenshots. Spare connections, which browsers open and leave silent, no longer hold the page up for seconds.
New in 0.16: any speed up to 1300 MHz, and faster graphics too. The start-up files no longer say anything about it: after an update from 0.15, run `setup.sh --fast` again.
New in 0.15: runs the Pi's processor at 1100 MHz for a game that asks (`GS_SPEED`, `src/speed.c`), only with the quick start and only after a power-on. `--any-start` allows it after any start, for testing.
New in 0.14: the [start-up animation](../settings/README.md#the-start-up-animation) (`GS_INTRO`, `src/intro.c`). The logo comes from the board's artwork: `python3 tools/logo3d.py > src/logo3d.h` after a change to it.
Since 0.13: reads the card with the Pi's SMI hardware, [6.8 MB/s on wires](../docs/status.md#smi-the-pis-hardware-reads-the-pins) against about 4.
New in 0.13: what a first run on a real Pi showed. The experiments work on its GPU, several picture settings are faster, `ENLARGE` works in the background, and cut-outs are right with `AA=MSAA`. Quake is about half as fast again on a Zero W, and `glide_pi` rests while no game runs. With nothing set the picture is the same as before.
New in 0.12: [picture settings](../settings/README.md#the-picture-settings) (`GS_LOOK`). With none set the picture is the same as before.
New in 0.11: copies a rectangle from one of its two pictures to the other (`GS_COPY`).
New in 0.10: keeps 128 palettes, and does not make a texture again when its palette comes back.
New in 0.9: sends the picture back to the PC (`GS_READ`). For tests: `--follow` and `--answers`.
New in 0.8: texture memory outlives a new opening, and direct writes can blend (`GS_LFB_PIPE`).
New in 0.7: depths written directly (`GS_LFB_DEPTH`), and the fixed-value depth modes store the real depth.
New in 0.6: a second 1/w for fog and depth (`GS_K_FOGW`).
New in 0.5: keeps screen writes and draws them again on request (`GS_LFBAGAIN`).
New in 0.4: a second texture unit, and packed triangles (`GS_PACKED`). Update it together with the PC driver.
New in 0.3: drawing straight to the visible picture, light maps over fog, and mipmaps that change where a Voodoo's do. `--shots` saves every frame. `--frames N` stops exactly at the Nth frame.
New in 0.2: swap intervals above 1 are honoured, and frame-buffer writes can leave pixels out (needed by the DOS driver).

## Command stream
`src/glide_stream.h` defines it, for this renderer and for the PC driver. It works over any bus, so a PCI card could use the same renderer.
`tools/gs_writer.h` builds streams, and `tools/demo.c` shows it in use. The rules:
- Start each session with a card reset, then `HELLO`. Commands before that are ignored.
- State keeps its value until changed. Combine functions, blend factors and texture formats use Glide 2.x's own numbers.
- Texture memory is 4 MB for each unit, unit 1's after unit 0's, addressed as in Glide. Levels are packed largest first, each padded to 4 bytes, so the driver must answer
  `grTexTextureMemRequired` with these sizes.
- A textured, shaded, w-buffered vertex is 16 bytes (`GS_V_COLOR | GS_V_OOW | GS_V_ST16`), 48 for a separate triangle. `GS_PACKED` sends only what is new about each corner: about 19 bytes a triangle in Quake.
- Send no more than two or three swaps ahead of the card's swap counter, or controls will feel slow.

## What it draws
All colour and alpha combine functions and factors, all 13 texture formats including palettes and NCC, mipmaps, z- and w-buffering with bias,
alpha blending and test, table fog, chroma key, clipping, culling, gamma, frame-buffer writes (565, 555, 1555).

## Not there yet
- Frame-buffer writes with depth or 24-bit colour, LOD dither, detail textures and anti-aliased lines.
- Blending with the pre-fog colour uses the fogged colour instead.
- A swap interval of 0 still waits for one vertical sync.

### Finding out what a game did
Both are on the web page's Debug tab, and at these addresses for scripts:

| | |
|---|---|
| `GET /log.csv` | One line for each of the last 18,000 frames: its time, the Pi's processor time, the time spent waiting for data, bytes (all, triangles, textures, 2D pictures), triangles, drawing calls, new textures, blocks sent again. `?after=N` gives only those after row N |
| `POST /record/1`, `/record/0` | Records from the next game's start until stopped. Not a game that is already running: its textures were sent before |
| `GET /recordings`, `GET /recording/NAME`, `POST /forget/NAME` | The list, one file, and deleting it. `--play` draws it again |
| `GET /state`, `/picture`, `/screenshot` | What the page shows now |

A `POST` needs the header `X-Glide: 1`. In the log, processor time close to the frame's time means that the Pi is the limit; a lot of waiting means that the PC or the bus is.
Recordings go to `/var/lib/glide_pi` (`--recordings DIR` changes it), up to 1 GB each, and stop when less than 1 GB is free. The quick start never writes to the SD card, and has no web page either.

`make cut` builds a tool that cuts a scene out of a recording: `cut IN FIRST COUNT OUT`. `--play` says how fast a scene was drawn, and `--loop` repeats it.

## Tests (on a PC)
    make test
`tests/test_render.c` compares pixels with values worked out separately. `tests/test_link.c` runs the link code against the card's real buffer code,
including lost clock pulses, misread bytes and resets. `make tests/damage` builds one that is not part of it: it plays a recording with random damage
for as long as you like, to run after a change to the commands.
