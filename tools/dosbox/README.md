# A virtual Glide ISA card for DOSBox

Adds the card's ports to DOSBox 0.74-3, so that real games can be tried with our driver before, or without, the hardware.
What the PC sends goes to a file or a named pipe, for `glide_pi --play`. Tested with a small 3dfx demo; the card never makes the PC wait, so speeds mean nothing.

    apt-get source dosbox && cd dosbox-0.74-3
    cp <this folder>/glideisa.cpp src/hardware/ && patch -p1 < <this folder>/dosbox-0.74-3.patch
    autoreconf -fi && ./configure --disable-opengl CXXFLAGS='-O2 -std=gnu++98 -fpermissive -w' && make
    GLIDEISA_STREAM=/tmp/game.gs src/dosbox          # then play /tmp/game.gs with glide_pi

For games that read the picture back, start the renderer first, alongside:

    : > /tmp/game.gs; glide_pi --play /tmp/game.gs --follow --offscreen --answers /tmp/answers &
    GLIDEISA_STREAM=/tmp/game.gs GLIDEISA_ANSWERS=/tmp/answers src/dosbox

`GLIDEISA_PORT=320` moves the card. DOSBox is GPL-2.0-or-later, and so are these two files.
