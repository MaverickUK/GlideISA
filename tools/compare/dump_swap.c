/* Link into a Glide test program built with -DgrBufferSwap=dump_swap (for this file, without it).
 * With TLDUMP=NAME. set, saves every frame before it is shown: width, height, then 16-bit pixels. Only works on drivers that can read back,
 * so run the same program on ours with GLIDEISA_STREAM set instead, and use compare.py. */
#include <stdio.h>
#include <stdlib.h>
#include <glide.h>
void dump_swap(int n) {
    static FxU16 b[1024 * 768]; static int f; char *d = getenv("TLDUMP"), nm[80]; int w = grSstScreenWidth(), h = grSstScreenHeight(); FILE *o;
    f++;
    if (d) {
        grSstIdle(); grLfbReadRegion(GR_BUFFER_BACKBUFFER, 0, 0, w, h, w * 2, b);
        sprintf(nm, "%s%04d.raw", d, f);
        if ((o = fopen(nm, "wb")) != NULL) { fwrite(&w, 4, 1, o); fwrite(&h, 4, 1, o); fwrite(b, 2, w * h, o); fclose(o); }
    }
    grBufferSwap(n);
}
