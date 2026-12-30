# Before the card arrives

## The old PC (about 10 minutes)
Neither program changes anything on the PC. From `prebuilt/`, all of it fits on one floppy (the settings programs below fit on another):

1. **`PCCHECK.COM`**, in plain DOS ("Restart in MS-DOS mode", or F8 at start-up, "Command prompt only"). It shows the processor, MMX, memory, how long an ISA cycle takes, and which of the card's four addresses are free. Writes `PCCHECK.TXT`.
2. **`WINCHECK.EXE`**, in Windows, in a new folder together with `glide2x.dll`, `glide.dll`, `opengl32.dll` and `ddraw.dll`. It shows whether Windows loads our DLLs and not its own, and whether they notice that there is no card. Writes `WINCHECK.TXT`.

"No card" is the right answer for now. Do not copy the DLLs into `WINDOWS\SYSTEM`.
Both have run on [one real PC](status.md#first-run-on-a-real-old-pc-a-packard-bell), with Windows 95. If `PCCHECK` stops, the last name in square brackets says where.

## The settings programs, on the old PC (about 15 minutes)
They need neither card nor driver, and write only small text files. The preview shows roughly what each setting will do. From `prebuilt/`, [more about them](../settings/README.md):

1. **`GLIDMIND.EXE`**, in plain DOS, in a folder of its own. Go through the pages with 1 to 7, F1 and F5, change something and save with F10.
2. **`GLIDESET.EXE`**, in Windows. Try the tabs, Apply, and the taskbar icon under Card Options.

Worth writing down, because simulation cannot tell us:

| Look at | What we want to know |
|---|---|
| The picture and the colours in DOS | Does your graphics card's 24-bit mode work? If not, try `/16`, `/8` and `/4`, and note which work |
| The time until the preview is complete | It is about 8 seconds on a simulated fast 486 |
| The mouse in DOS | Does it move without leaving marks? |
| F2 in DOS | Does it find the games you have, and how long does it take? |
| The lettering and layout in Windows | Is anything cut off, with small and with large fonts? |

## A Raspberry Pi Pico 2 (about 5 minutes, nothing else needed)
It has the card's chip in a smaller case. Hold BOOTSEL while plugging it in, and copy `prebuilt/pico2_self_test.uf2` to the drive that appears.
The card's own firmware then runs on it, with the other half of the chip playing the PC and the Pi. LED on = all good, blinking = something failed.
The figures come over USB serial: [the steps](../firmware/bench/README.md).

## The bare Pi Zero 2 W (about 20 minutes, before it is soldered or fitted)
Raspberry Pi OS Lite, 64-bit, on its own USB power, with network. Then:

    sudo apt install -y git && git clone https://github.com/MaverickUK/GlideISA.git && cd GlideISA/pi
    ./install/setup.sh
    # log out and in again
    ./install/first_run.sh scenes --show

An SD card already set up in a Zero W, with the 32-bit system, has the files a Zero 2 W needs as well: move it over, run `setup.sh` once more, then `first_run.sh`. This works. For the finished card, use the 64-bit system.

`scenes` is a folder of recorded games (`*.gs`). It is optional, and not in this repository because the games' pictures are not ours to publish.
`first_run.sh` answers the big questions, and writes them to `glide_report.txt`:

| Question | Good | If not |
|---|---|---|
| Can the Pi read the card's pins fast enough? | The SMI line is well above 4 MB/s | If it says there is no SMI hardware, run it with `sudo` |
| Is the GPU fast enough? | The recorded games run well above 30 frames a second | Lower the resolution, look at the slow case |
| What does each picture setting cost, and does multisampling work? | Under 16.7 ms a picture | Leave the dear ones for older games, or use FXAA |

With a monitor on the Pi, `--show` then plays the games round and round.

## Pi and Pico 2 together (about 30 minutes, once both have header pins)
With 14 signal wires and ground, the Pico 2 stands in for the card and sends the Pi a 3D scene, for the monitor. It measures the real link speed, and checks pictures sent back.
`prebuilt/pico2_link.uf2`, [wiring and steps](../firmware/bench/README.md#2-link-test).

When the card is there: `./install/setup.sh --card` makes the Pi start as a graphics card. `--undo` puts it back.
