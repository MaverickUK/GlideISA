# A virtual Glide ISA card for DOSBox

Adds the card's ports to DOSBox, so that real games can be tried with our driver before, or without, the hardware.
There are two ways to use it: [live on a Mac](#on-a-mac-live), with a real Pi drawing, or [through a file](#through-a-file) on Linux.

## On a Mac, live
The game runs in DOSBox, a real Pi draws it, and the pictures come back over the network into DOSBox's window. You play with the Mac's keyboard and mouse.

    brew install sdl2 cmake autoconf automake
    ./build_mac.sh                  # once, a few minutes
    ./play.sh quake

1. Put each game in its own folder in `build/games`, with our `GLIDE2X.OVL` from [`prebuilt/`](../../prebuilt) in it. `play.sh` starts `QUAKE` (`qglide.exe`) `GTA` (`gta\gtados\demofx.exe`) `TOMB` and `BLOOD` ([how to set it up](../../docs/games.md#blood)) by itself. [`tomb.py`](tomb.py) makes that last one, two levels of Tomb Raider, from the free demos and a patch. With any other folder's name it stops at the DOS prompt.
2. Connect an Olimex BB48R to the Pi with the [16 wires](../../firmware/bench/wiring-bb48r.svg), and load `bb48r_usb.uf2` on it ([how](../../firmware/bench/README.md#3-dos-games-through-the-wires)).
3. On the Pi, let `glide_pi` show its pictures: `sudo systemctl edit glide_pi`, and add

       [Service]
       ExecStart=
       ExecStart=/usr/local/bin/glide_pi --card --view 7300 --web 8080

   Anyone on your network can then see the game, so take it out again when you are done.

`PI=name` gives the Pi's address if it is not `glidezero.local`. **Without a BB48R**, `./play.sh quake --direct` sends everything over the network, and the picture is on the Pi's monitor too. That needs SSH to the Pi, and games that read the picture back do not work.
`./play.sh gta --tour` shows every picture setting of the Pi in turn once the 3D has started, 6 seconds each (`EACH=10` for 10). The names appear in the terminal and in the overlay on the Pi's monitor; DOSBox's window does not show the overlay.
Or change them yourself from a phone: `http://glidezero.local:8080`.
GTA gives some effects nothing to work with: depth of field, bump mapping, detail textures and sharper textures change nothing there. Quake shows them all.

**GTA without sound?** The demo comes with an empty `DIG.INI`. Put this in it, in `gta\gtados`:

    DEVICE    Creative Labs Sound Blaster 16 or AWE32
    DRIVER    SB16.DIG
    IO_ADDR   220h
    IRQ       7
    DMA_8_bit 1
    DMA_16_bit 5

A game's menu may be the PC's own graphics, as GTA's is. It then shows in DOSBox's window only, and the Pi's monitor keeps its last picture. Our Quake has no sound. Its mouse works once you click in the window.
`GLIDEISA_KEYS="12:enter 26:up+"` presses keys by itself, for tests: here Enter after 12 seconds, and Up from 26 on, held down. The names are enter, esc, space, ctrl, up, down, left and right.
Ctrl+F10 gives the mouse back, Ctrl+F9 ends DOSBox.

USB brings about 1 MB/s, less than ISA: this shows whether a game works, not how fast it will be.

## Through a file
What the PC sends goes to a file or a named pipe, for `glide_pi --play`. Tested with a small 3dfx demo; the card never makes the PC wait, so speeds mean nothing.

    apt-get source dosbox && cd dosbox-0.74-3
    cp <this folder>/glideisa.cpp src/hardware/ && patch -p1 < <this folder>/dosbox-0.74-3.patch
    autoreconf -fi && ./configure --disable-opengl CXXFLAGS='-O2 -std=gnu++98 -fpermissive -w' && make
    GLIDEISA_STREAM=/tmp/game.gs src/dosbox          # then play /tmp/game.gs with glide_pi

For games that read the picture back, start the renderer first, alongside:

    : > /tmp/game.gs; glide_pi --play /tmp/game.gs --follow --offscreen --answers /tmp/answers &
    GLIDEISA_STREAM=/tmp/game.gs GLIDEISA_ANSWERS=/tmp/answers src/dosbox

`GLIDEISA_PORT=320` moves the card. DOSBox is GPL-2.0-or-later, and so are `glideisa.cpp` and the two patches. `dosbox-svn.patch` is for DOSBox's later source, which the Mac needs.
