// cut IN FIRST COUNT OUT: a scene of COUNT frames from a recorded stream. What came before keeps its settings and textures, not its drawing.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "../src/glide_stream.h"
/* The settings that are changed inside PACKED and WALLS (see GS_SET) are kept when those are not. What a vertex takes is worked out here only to step over it. */
static FILE *o;
static void use(uint32_t nr) { uint32_t h = (uint32_t)GS_HDR(GS_USE + (nr >> 8 & 3), nr & 255, 0); fwrite(&h, 4, 1, o); }
static void settings_in(uint32_t op, uint32_t f, const uint32_t *d, uint32_t len) {
    static const uint8_t pair[4] = { 0, 2, 3, 4 }, lng[4] = { 0, 2, 3, 4 }, step[4] = { 0, 1, 2, 3 }, plain[4] = { 0, 1, 3, 4 }, line[4] = { 0, 1, 3, 2 };
    if (op == GS_WALLS) { for (uint32_t i = f & (GS_WALLS_WAVE | GS_WALLS_WATER) ? 2 : f & GS_WALLS_SKY ? 8 : 0; i < 2 * len; i++) { uint32_t n = d[i / 2] >> (i & 1 ? 16 : 0) & 0xffff; if (n >> 14 == GS_WALL_SET >> 14) use(n & 0x3fff); } return; }
    const uint8_t *p = (const uint8_t *)d, *end = p + len * 4; int from_w = (f & GS_K_FROMW) == GS_K_FROMW, stf = f & GS_V_STF && !from_w, two = !!(f & GS_K_TWO); const uint8_t *w = f & GS_K_STEPS ? step : lng;
    while (p < end && *p) {
        int a = *p++, b = 0;
        if ((a & 0x33) == 3) { use((uint32_t)(a >> 2 & 3) << 8 | *p++); continue; }
        if ((a & 0x33) == 2 && !from_w) { b = *p++; int k = b >> 4 & 7; p += ((b & 3) == 3) + ((b >> 2 & 3) == 3) + pair[a >> 2 & 3] + (k > 2 ? pair[(k - 2) & 3] : k > 0); continue; }
        if (!(a & 0x30)) { p++; if (!from_w || (a & 3) != 2) continue; b = *p++; p += ((b >> 2 & 3) == 2 ? line : plain)[f & GS_V_COLOR ? b & 3 : 0] + pair[a >> 2 & 3] + (two ? pair[b >> 4 & 3] : 0); continue; }
        if (from_w || two || f & (GS_V_COLOR | GS_V_OOZ | GS_K_FOGW)) b = *p++;
        p += pair[a >> 4 & 3] + (f & GS_V_COLOR ? (from_w && (b >> 2 & 3) == 2 ? line : plain)[b & 3] : 0) + (f & GS_V_OOW ? w[a >> 2 & 3] : 0);
        if (from_w) p += (b >> 2 & 3) == 3 ? 4 : 0; else if (f & GS_V_OOZ) p += lng[b >> 2 & 3];
        if (f & GS_K_FOGW) p += w[b >> 6];
        p += stf ? two ? 16 : 8 : f & GS_V_ST16 ? (!from_w && !two && b & 0x20 ? 0 : pair[a & 3]) + (two ? pair[b >> 4 & 3] : 0) : 0;
    }
}
int main(int c, char **v) {
    if (c != 5) { fprintf(stderr, "cut IN FIRST COUNT OUT\n"); return 2; }
    FILE *f = fopen(v[1], "rb"); o = fopen(v[4], "wb"); static uint32_t b[1 + 65535]; long from = atol(v[2]), to = from + atol(v[3]), swaps = 0;
    if (!f || !o) { perror(f ? v[4] : v[1]); return 1; }
    while (swaps < to && fread(b, 4, 1, f) == 1) {
        uint32_t n = b[0] & 0xffff, op = b[0] >> 24; int draws = op == GS_TRIS || op == GS_PACKED || op == GS_WALLS || op == GS_FLOWS || op == GS_CLEAR || op == GS_LFBAGAIN || op == GS_READ;
        if (fread(b + 1, 4, n, f) != n) break;
        if (op == GS_SWAP) { swaps++; if (swaps < from) continue; }
        else if (swaps < from && draws) { if (op == GS_PACKED || op == GS_WALLS) settings_in(op, b[0] >> 16 & 255, b + 1, n); continue; }
        if (op == GS_SPARKS && swaps < from) {                          /* their colours too */
            uint32_t m = 3; for (uint32_t i = 3; i + 1 < n; i += 2) if (!(b[i + 2] & 255)) { b[1 + m] = b[i + 1]; b[2 + m] = b[i + 2]; m += 2; }
            n = m; b[0] = (uint32_t)GS_HDR(GS_SPARKS, b[0] >> 16 & 255, n);
        }
        if (op == GS_SHAPES && swaps < from) b[0] |= 3u << 16;          /* how light they are may be used again later */
        fwrite(b, 4, n + 1, o);
    }
    fclose(o); return swaps < to;
}
