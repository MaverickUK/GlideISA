/* Builds a command stream in memory. A starting point for the PC driver: plain C, no allocation per call. */
#ifndef GS_WRITER_H
#define GS_WRITER_H
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "../src/glide_stream.h"
typedef struct { uint32_t *d; size_t n, cap; } gs_t;
static inline uint32_t *gs_room(gs_t *g, size_t n) {
    if (g->n + n > g->cap) { g->cap = (g->n + n) * 2; g->d = realloc(g->d, g->cap * 4); if (!g->d) abort(); }
    g->n += n; return g->d + g->n - n;
}
static inline void gs_w(gs_t *g, uint32_t v) { *gs_room(g, 1) = v; }
static inline uint32_t gs_f(float f) { uint32_t v; memcpy(&v, &f, 4); return v; }
static inline void gs_cmd(gs_t *g, int op, int flags, int len) { gs_w(g, (uint32_t)GS_HDR(op, flags, len)); }
static inline void gs_hello(gs_t *g, int w, int h) { gs_cmd(g, GS_HELLO, 0, 3); gs_w(g, GS_MAGIC); gs_w(g, GS_VERSION); gs_w(g, (uint32_t)w | (uint32_t)h << 16); }
static inline void gs_swap(gs_t *g, int interval) { gs_cmd(g, GS_SWAP, 0, 1); gs_w(g, (uint32_t)interval); }
static inline void gs_clear(gs_t *g, uint32_t argb, uint32_t depth) { gs_cmd(g, GS_CLEAR, 0, 2); gs_w(g, argb); gs_w(g, depth); }
static inline void gs_state(gs_t *g, int r, uint32_t v) { gs_cmd(g, GS_STATE, r, 1); gs_w(g, v); }
/* func, factor, local, other, invert: as grColorCombine and grAlphaCombine */
static inline uint32_t gs_combine(int fn, int fac, int loc, int oth, int inv) { return (uint32_t)(fn | fac << 8 | loc << 12 | oth << 16 | inv << 20); }
static inline uint32_t gs_blend(int rs, int rd, int as, int ad) { return (uint32_t)(rs | rd << 4 | as << 8 | ad << 12); }
static inline uint32_t gs_depth(int mode, int fn, int write, int bias) { return (uint32_t)(mode | fn << 4 | write << 8) | (uint32_t)bias << 16; }
static inline uint32_t gs_texfmt(int fmt, int small, int large, int aspect) { return (uint32_t)(fmt | small << 8 | large << 12 | aspect << 16); }
static inline void gs_mem(gs_t *g, int op, uint32_t addr, const void *p, uint32_t bytes) {
    const uint8_t *s = p;
    while (bytes) {
        uint32_t n = bytes > 65534 * 4 ? 65534 * 4 : bytes, w = (n + 3) / 4;
        gs_cmd(g, op, 0, (int)w + 1); gs_w(g, addr);
        uint32_t *d = gs_room(g, w); d[w - 1] = 0; memcpy(d, s, n);
        addr += n; s += n; bytes -= n;
    }
}
#endif
