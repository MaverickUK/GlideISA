// Runs on the PC that builds this: writes demo_setup()'s part of the stream (HELLO, textures, fog) to a file, for pico2_link to keep in flash.
#include <stdio.h>
#include "../../pi/tools/demo.h"
int main(int c, char **v) {
    gs_t g = { 0 }; FILE *f = c > 1 ? fopen(v[1], "wb") : NULL;
    if (!f) return 1;
    demo_setup(&g);
    return fwrite(g.d, 4, g.n, f) != g.n || fclose(f);
}
