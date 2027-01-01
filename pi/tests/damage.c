// damage RECORDING SECONDS SEED: plays a recording again and again with something in it damaged, to find what could stop the renderer.
// What is drawn does not matter. The compiler's checks (see the Makefile) stop it at the first wrong step, and it says which seed that was.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../src/glide_stream.h"
#include "../src/lab.h"
#include "../src/output.h"
#include "../src/render.h"
#define LARGER (GS_LOOK_PUT(1, GS_LOOK_DOUBLE) | GS_LOOK_PUT(3, GS_LOOK_SIZE) | GS_LOOK_PUT(3, GS_LOOK_AA))      // these only make it slow
static uint32_t *d, *e; static size_t n; static unsigned seed; static uint64_t r;
static uint32_t rnd(void) { r ^= r << 13; r ^= r >> 7; r ^= r << 17; return (uint32_t)(r >> 16); }
static void present(int v, bool c) { (void)v; (void)c; }
static void answer(const uint32_t *p, uint32_t k) { static volatile uint32_t sum; while (k--) sum += *p++; }
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }
static uint32_t odd(uint32_t was) {
    static const uint32_t some[] = { 0, 1, 0xffffffff, 0x7f800000, 0xff800000, 0x7fc00000, 0x7f7fffff, 0x80000000, 0x7fffffff, 0xffff, 0x8000, 0x7fff8000, 1u << 31 | 3, 0x3f800000, 0x00800000 };
    switch (rnd() % 5) { case 0: return rnd(); case 1: return was ^ 1u << rnd() % 32; case 2: return some[rnd() % 15]; case 3: return was + rnd() % 9 - 4; default: return was ^ (rnd() & 0xff) << rnd() % 4 * 8; }
}
int main(int argc, char **argv) {
    if (argc < 4) return 2;
    FILE *f = fopen(argv[1], "rb"); if (!f) { perror(argv[1]); return 2; }
    fseek(f, 0, SEEK_END); n = (size_t)ftell(f) / 4; rewind(f); if (n > 1500000) n = 1500000;
    d = malloc(n * 4); e = malloc(n * 4 + 4); if (fread(d, 4, n, f) != n) return 2;
    size_t *at = malloc(n * sizeof *at), heads = 0, i = 0; while (i < n) { if (d[i]) at[heads++] = i; if (d[i] >> 24 == GS_HELLO) d[i + 3] = 64 | 48 << 16;        // small: the drawing itself is not what is tested
        i += d[i] ? 1 + (d[i] & 0xffff) : 1; }
    unsigned fbo; if (!offscreen_open(320, 240, &fbo) || !render_init(320, 240, fbo, present)) return 2;
    render_answer = answer; double end = now() + atof(argv[2]); unsigned plays = 0;
    for (seed = (unsigned)atoi(argv[3]); now() < end; seed++, plays++) {
        r = seed * 0x9E3779B97F4A7C15u | 1; for (int k = 0; k < 9; k++) rnd();
        render_sheet = seed & 1 ? 2 : 1;                 // by itself it would hardly start in so short a play
        fprintf(stderr, "\rseed %u ", seed); memcpy(e, d, n * 4); size_t m = n;
        uint32_t every = 200u << rnd() % 8;                   // how much of it is damaged, and not before the first picture's settings
        for (size_t k = rnd() % 16 ? 200 : 4; k < n; k += 1 + rnd() % (2 * every)) e[k] = odd(e[k]);
        if (rnd() % 2) for (size_t k = 5 + rnd() % every; k < heads; k += 1 + rnd() % every) { uint32_t *p = &e[at[k]]; *p = rnd() % 3 ? (*p & 0x00ffffff) | rnd() % 0x30 << 24 : rnd() % 2 ? *p ^ (rnd() & 0xff) << 16 : (*p & 0xffff0000) | rnd() % 300; }
        if (rnd() % 3 == 0) { size_t from = 0, to = 0; while (from < n) { size_t k = 127 * (1 + rnd() % 400); if (k > n - from) k = n - from; memmove(e + to, e + from, k * 4); to += k; from += k + 127; } m = to; }      // blocks that never came
        uint32_t stop = rstats.swaps + 10 + rnd() % 60; render_reset(); render_change(rnd() % 8 ? 0 : rnd() & ~LARGER, true, false);
        for (size_t k = 0; k < m && rstats.swaps < stop && now() < end + 20;) { size_t z = 1 + rnd() % 2000; if (z > m - k) z = m - k; render_feed(e + k, z); k += z; if (rnd() % 50 == 0) render_pause(); }
    }
    printf("\n%s: %u damaged plays, %u frames, %u triangles, %u commands refused, %u unknown\n", argv[1], plays, rstats.swaps, rstats.tris, rstats.bad, rstats.unknown);
    return 0;
}
