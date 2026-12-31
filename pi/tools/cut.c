// cut IN FIRST COUNT OUT: a scene of COUNT frames from a recorded stream. What came before keeps its settings and textures, not its drawing.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "../src/glide_stream.h"
int main(int c, char **v) {
    if (c != 5) { fprintf(stderr, "cut IN FIRST COUNT OUT\n"); return 2; }
    FILE *f = fopen(v[1], "rb"), *o = fopen(v[4], "wb"); static uint32_t b[1 + 65535]; long from = atol(v[2]), to = from + atol(v[3]), swaps = 0;
    if (!f || !o) { perror(f ? v[4] : v[1]); return 1; }
    while (swaps < to && fread(b, 4, 1, f) == 1) {
        uint32_t n = b[0] & 0xffff, op = b[0] >> 24; int draws = op == GS_TRIS || op == GS_PACKED || op == GS_CLEAR || op == GS_LFBAGAIN || op == GS_READ;
        if (fread(b + 1, 4, n, f) != n) break;
        if (op == GS_SWAP) { swaps++; if (swaps < from) continue; }
        else if (swaps < from && draws) continue;
        if (op == GS_SHAPES && swaps < from) b[0] |= 3u << 16;          /* how light they are may be used again later */
        fwrite(b, 4, n + 1, o);
    }
    fclose(o); return swaps < to;
}
