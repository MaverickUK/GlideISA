# How fast is this PC?
A DOS program that times the driver's own code on a real PC, without a card, and the ISA bus as far as an empty port allows.

`WATCOM=/path/to/watcom BUS=-DWITH_BUS ./build.sh` makes `build/PCSPEED.EXE`. To compare two versions of the driver, build each from its own source folder:
`./build.sh BEFORE /folder/with/old/src "0.20"`.

Run it in plain DOS or "MS-DOS mode": under Windows the times jump about. It takes about a minute and adds its report to `PCSPEED.TXT`.

- **Clocks** are the processor's own on a Pentium or later. Without that, they are worked out from a loop that takes one clock a turn, and a long test can be 5% out.
- **The lines under a result**, on a Pentium in plain DOS only, are its counters: cache misses, and clocks spent waiting. Small negative numbers are noise.
- **The driver's times** leave out the waiting for the bus, and the copying that stands for the game writing its corners.
- **`PCSPEED GAP`** also sets the gap after 8-bit port writes to its shortest for two seconds, on Intel's PCI to ISA bridges, and puts it back.

`GL=1 ./build.sh GLSPEED` makes another program: what Quake's models and walls cost with our OpenGL layer on top of the driver, with `SHAPES` off and on.

`WAITER.EXE` runs one test disk after another by itself. It looks at drive A: every 8 seconds, and when the first line of `JOB.TXT` is new it runs `JOB.BAT`, whatever that holds, and then writes `DONE.TXT`. Esc stops it.

`card_disk.py` makes the first disk for the real card, to be run by `WAITER`: `ISATEST` five times, for the speed of the bus, then real Quake's demos with the real driver. It stops at the first thing that fails. Rehearsed in DOSBox with the BB48R and a Zero 2 W; not yet run on a PC.
