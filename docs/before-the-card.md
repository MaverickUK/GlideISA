# Before the card arrives

## The old PC (about 10 minutes)
Neither program changes anything on the PC. From `prebuilt/`, all of it fits on one floppy:

1. **`PCCHECK.COM`**, in plain DOS ("Restart in MS-DOS mode", or F8 at start-up, "Command prompt only"). It shows the processor, MMX, memory, how long an ISA cycle takes, and which of the card's four addresses are free. Writes `PCCHECK.TXT`.
2. **`WINCHECK.EXE`**, in Windows, in a new folder together with `glide2x.dll`, `glide.dll`, `opengl32.dll` and `ddraw.dll`. It shows whether Windows loads our DLLs and not its own, and whether they notice that there is no card. Writes `WINCHECK.TXT`.

"No card" is the right answer for now. Do not copy the DLLs into `WINDOWS\SYSTEM`.
Both programs have only been run in simulation: DOSBox, and Wine acting as Windows 98.

## The bare Pi Zero 2 W (about 20 minutes, before it is soldered or fitted)
Raspberry Pi OS Lite, 64-bit, on its own USB power, with network. Then:

    sudo apt install -y git && git clone https://github.com/MaverickUK/GlideISA.git && cd GlideISA/pi
    ./install/setup.sh
    # log out and in again
    ./install/first_run.sh scenes --show

`scenes` is a folder of recorded games (`*.gs`). It is optional, and not in this repository because the games' pictures are not ours to publish.
`first_run.sh` answers the two big questions, and writes them to `glide_report.txt`:

| Question | Good | If not |
|---|---|---|
| Can the Pi read the card's pins fast enough? | Well above 4 MB/s | Use the Pi's SMI hardware. Its two pins are already wired |
| Is the GPU fast enough? | The recorded games run well above 30 frames a second | Lower the resolution, look at the slow case |

With a monitor on the Pi, `--show` then plays the games round and round.

When the card is there: `./install/setup.sh --card` makes the Pi start as a graphics card. `--undo` puts it back.
