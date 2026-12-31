# Decisions, and why

| Decision | Reason | Ruled out |
|---|---|---|
| ISA first, not PCI | RP2354B can do ISA alone. PCI needs an FPGA with it | RP2350 on PCI: too slow to answer the bus. ISA costs speed: 3-4 MB/s against PCI's ~100 |
| Pi Zero 2 W draws | Cheap, real GPU, HDMI built in. Boots while the PC does its own start-up | Software 3D on a Pico or ESP32; a full Voodoo in an FPGA (cost) |
| A command stream, not Voodoo registers | Far fewer bytes per triangle. The bus is the bottleneck | Register-level emulation. The price: games with Glide built in cannot work |
| RP2354B | 48 GPIOs, flash on the chip | RP2350A: too few pins |
| 74LVC245 buffers and a 74LVC138 decoder | 5 V tolerant, and address decoding needs no firmware | Wiring ISA straight to the RP2354B |
| IOCHRDY through a transistor | The card can stretch reads until the answer is ready | |
| 16-bit only | Half the bus cycles. IOCS16# is driven in hardware | An 8-bit version: ~1 MB/s |
| Economic JLCPCB assembly, no gold-finger option | Cost. ENIG is good enough for a prototype's edge contacts | OSP: bare copper contacts. HASL: uneven for the 0.4 mm-pitch chip, and spoils the gold logo |
| Pi parallel to the board on a hand-soldered header | Component side out, HDMI at the bracket | A Zero 2 **WH**: its header is on the wrong side and mirrors the pinout |
| Driver culls, clips and packs triangles | Bytes saved on the bus are worth more than processor time, down to about a Pentium 100 | Fans and strips alone: twice the bytes |
| The Pi keeps screen writes; the PC keeps an exact copy to compare with | Text and panels are redrawn every frame. Costs up to 2 MB of PC memory at 1024x768, 0.9 MB at 640x480, only in games that draw directly | Checksums: a clash would show the wrong picture |
| Large textures sent again unchanged are found by two 32-bit checksums | An exact copy would take up to 8 MB of PC memory. A clash is far less likely than a wrong bit in memory, and would only show an old texture. Reading a texture costs a few percent of sending it (estimate) | An exact copy; sending every time (Redguard's menu: 256 KB a frame) |
| The stream is not compressed | In play, a small fast compressor (LZF's format) saves 5.5% of Quake's `demo1` and 9.5% of `demo2`. That is 3 to 5 clocks a byte at an estimated 3.5 MB/s, and looking at every byte costs about as much | Worth another look if the bus turns out much slower. Textures save 15 to 35%, but are few in play |
| Two texture units | A wall and its light map go once, not twice. GLQuake, Quake II and Voodoo 2 games look for it | A Quake-only command |
| Windows 95/98/Me only, no VxD | They let programs use ports directly, so one DLL in the game's folder is enough | NT, 2000 and XP: need a kernel driver, and few such PCs have ISA |
| Direct3D as a DLL in the game's folder | It can be tested without a Windows 95 PC, and cannot upset the desktop | A system-wide Windows display driver |
| Our own small OpenGL | Quake-family games need about 60 calls. Half the texture data with shared palettes | Porting Mesa: large, and built for speed on PCI |
| Picture settings go to the Pi as one command when a game starts | The Pi does all the work, so nothing is lost on the bus or the PC. Nothing is sent when nothing is chosen | Settings in the firmware or on the Pi: the PC is where the games are |
| Settings live in `GLIDEISA.CFG`, one for each game | Works the same in DOS and Windows, can be edited by hand, and needs no driver | The registry: DOS cannot see it |
| Every improvement is off to begin with | The first picture should be the one that was tested | |
| `glide_pi` raises the Pi's speeds while a game runs, by asking the Pi's firmware. The start-up files say nothing about it | Every start is at the normal speed, with nothing to write or repair | A higher limit in the start-up file: the Pi then started at that limit, and at 1300 MHz not at all. A restart for the graphics: not needed |

## Lessons, so they are not learned twice
- **JLCPCB rotations** differ from KiCad's. The first upload had U1 90° and L1 180° out. `hardware/jlcpcb/make_bom_cpl.py` has the
  right corrections; always check pin 1 in their preview. U1: bottom left. L1's dot: bottom, towards +1V1.
- **L1 must be C42411119** or an exact equivalent: the RP2350's regulator cares which way round the coil is.
- **Firmware 0.1** could pad in the middle of a command. 0.2 gives every block a header and a check.
- **DOS "overlays" are DLLs.** `GLIDE2X.OVL` is a DOS/4G LE DLL. Open Watcom's `wlink` makes it, `lefix.py` corrects the module name and flags.
- **The OVL has no C start-up code**, so nothing in it may call the C library.
- **The BIOS clock cannot be trusted.** Games reprogram the timer. Driver 0.1 used it for its time-outs and frame rate; 0.2 reads the battery-backed clock.
- **Open Watcom's DOS/4GW loads no DLLs**, not even 3dfx's own (error 2302). GTA's built-in DOS/4GW Professional does. Run a control before blaming the driver.
- **Measure before choosing what to speed up.** Sending Quake's walls once was meant to halve the data. In the busiest demo it saved 9%: that scene is mostly monsters. Packing every triangle saved far more.
- **Measure play, not the whole recording.** Compression seemed to save 25 to 50% of Quake's data, because of the text of its start-up console.
- **Count the processor's cost too.** The first packing code would have eaten most of its own gain on a Pentium 100.
- **A test must check that a new picture arrived.** One passed with a broken driver, because the picture before it looked the same.
- **A Voodoo has one memory.** Games may read through the pointer they were given for writing. Outlaws does.
- **Real games find what test programs do not.** Turok's fog and Outlaws' menu were both missed by 3dfx's own tests and by ours.
- **Check that the reference is the reference.** Outlaws quietly falls back to software drawing after a crash, and that was compared for a while.
- **A vertex can be 6 dwords**, not 5: position, colour, 1/w, 1/z, s, t. The tests caught that one.
