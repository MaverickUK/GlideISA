/* redrive IN.gs OUT.gs: draws a recording again with another version of the driver: every triangle goes through its own code, and everything else as it is.
 * Not for recordings with SHAPES=ON, whose walls go as they are, with numbers of settings that this driver gives to others.
 * So two versions can be compared on the same frames of a real game, in bytes (tools/compare/streams.c) and in pictures (glide_pi --play).
 *   D=/folder/with/driver/src; gcc -std=gnu11 -O2 -w -I$D -I../../pi/src -I../../firmware/src -o redrive redrive.c $D/draw.c $D/stream.c -lm */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "drv.h"
#include "regs.h"
#include "shape_api.h"
typedef int s32;
settings_t settings = { 0, 0, 0, 20, 0.0f, 2, 1, 0, 1 };
__attribute__((weak)) void looks_again(void) { }          /* for drivers from before it */
static FILE *to; static u32 total, token, swaps;
u32 hw_in(int r) { switch (r) { case REG_ID: return CARD_ID; case REG_STATUS: return ST_PI_READY | ST_EMPTY | token << 8; case REG_CONSUMED: return total / 4 & 0xffff; case REG_SWAPS: return ++swaps & 0xffff; case REG_VERSION: return 2; } return 0xffff; }
void hw_out(int r, u32 v) { if (r == REG_CONTROL) token = v >> 8 & 255; }
void hw_write(const void *p, u32 n) { total += n; fwrite(p, 4, n, to); }
void hw_take(u16 *p, u32 n) { (void)p; (void)n; }
u32 hw_seconds(void) { return 0; }
void hw_log(const char *t) { fprintf(stderr, "driver: %s\n", t); }
void lfb_changed(int b) { (void)b; } void lfb_swapped(void) { } void lfb_copy(const u32 *p) { (void)p; } void tex_flush(void) { }
void SHAPE_CALL tex_part(int a, u32 b, int c, int d, int e, int f, const u32 *g, u32 h, u32 i) { } void SHAPE_CALL tex_set(int a, const u32 *b) { } void SHAPE_CALL tex_get(int a, u32 *b) { }
void GAPI grDrawTriangle(const GrVertex *a, const GrVertex *b, const GrVertex *c);
void GAPI grHints(u32 type, u32 mask);

static const u8 *P;
static u32 take(int n) { u32 v = 0; for (int i = 0; i < n; i++) v |= (u32)P[i] << 8 * i; P += n; return v; }
static u32 get_long(int how, u32 old) { return !how ? old : how == 1 ? old + (u32)(s32)(s16)take(2) : how == 2 ? old + (u32)((s32)(take(3) << 8) >> 8) : take(4); }
static u32 get_pair(int how, u32 old) {
    if (!how) return old;
    if (how == 3) return take(4);
    u32 v = take(how + 1); int x = how == 1 ? (signed char)v : (s32)(v << 20) >> 20, y = how == 1 ? (signed char)(v >> 8) : (s32)(v << 8) >> 20;
    return ((old + (u32)x) & 0xffff) | ((old >> 16) + (u32)y) << 16;
}
static u32 get_step(int how, u32 old) { return !how ? old : how == 1 ? old + ((u32)(s32)(signed char)take(1) << 10) : how == 2 ? old + ((u32)(s32)(s16)take(2) << 10) : take(3) << 10; }
typedef struct { u32 xy, c, w, z, fw, st, st1, f[4]; } v_t;
static float fl(u32 u) { bits_t b; b.u = u; return b.f; }
static GrVertex game(const v_t *v, u32 f) {
    GrVertex g; memset(&g, 0, sizeof g); float w = f & GS_V_OOW ? fl(v->w) : 1;
    g.x = (s16)v->xy / 16.0f; g.y = (s16)(v->xy >> 16) / 16.0f; g.a = v->c >> 24; g.r = v->c >> 16 & 255; g.g = v->c >> 8 & 255; g.b = v->c & 255; g.ooz = fl(v->z);
    g.oow = f & GS_K_FOGW ? fl(v->fw) : w; g.tmuvtx[0].oow = g.tmuvtx[1].oow = w;
    if (f & GS_V_STF) { g.tmuvtx[0].sow = fl(v->f[0]); g.tmuvtx[0].tow = fl(v->f[1]); g.tmuvtx[1].sow = fl(v->f[2]); g.tmuvtx[1].tow = fl(v->f[3]); }
    else { g.tmuvtx[0].sow = (s16)v->st / 16.0f * w; g.tmuvtx[0].tow = (s16)(v->st >> 16) / 16.0f * w; g.tmuvtx[1].sow = (s16)v->st1 / 16.0f * w; g.tmuvtx[1].tow = (s16)(v->st1 >> 16) / 16.0f * w; }
    return g;
}
static long odd; static float line[2];        /* GS_DEPTHLINE */
static u32 get_colour(u32 c, u32 old) { switch (c & 3) { case 1: return (old & 0xff000000) | take(1) * 0x10101u; case 2: return (old & 0xff000000) | take(3); case 3: if ((c >> 2 & 3) == 2) { u32 g = take(2); return g >> 8 << 24 | (g & 255) * 0x10101u; } return take(4); } return old; }
static struct { u32 first, n, v[3]; } sets[GS_SETS];      /* GS_SET */
static void use_set(u32 nr) {
    if (nr >= GS_SET_PALETTE) { state_flush(); settings_use(nr); return; }
    for (u32 i = 0; i < sets[nr].n; i++) set_reg((int)(sets[nr].first + i), sets[nr].v[i]);
}
static void packed(u32 f, const u32 *p, u32 len) {
    static v_t seen[GS_K_MAX + 2]; static GrVertex g[GS_K_MAX + 2]; int n = 0, corners = 0, t[3] = { 0 }; const u8 *end = (const u8 *)(p + len);
    u32 want = (f & 31 & ~(u32)(GS_V_ST16 | GS_V_STF)) | (f & GS_K_TWO ? NEED_ST1 : 0) | (f & GS_K_FOGW ? NEED_FOGW : 0);
    grHints(0, (f & GS_K_TWO ? HINT_ST_DIFF_TMU1 : 0) | (f & GS_K_FOGW ? HINT_W_DIFF_TMU0 | HINT_W_DIFF_TMU1 : 0)); state_flush();
    if ((drv.need & (GS_V_COLOR | GS_V_OOW | GS_V_OOZ | NEED_ST1 | NEED_FOGW)) != want) odd++;
    int from_w = (f & GS_K_FROMW) == GS_K_FROMW; if (from_w) f &= ~(u32)GS_V_STF;
    memset(seen, 0, sizeof seen[0]); P = (const u8 *)p;
    while (P < end && *P) {
        u32 a = take(1), join = a >> 6; int now;
        if ((a & 0x33) == 3) { use_set((a >> 2 & 3) << 8 | take(1)); corners = 0; continue; }
        if ((a & 0x33) == 2 && !from_w) {          /* a line one pixel wide */
            static v_t l[3]; static u32 move; GrVertex o[3]; u32 b = take(1), y = join ? 0 : 16, x = 16 - y, st; int d[2], at;
            if (corners == 3) { for (int i = 0; i < 3; i++) l[i] = seen[t[i]]; move = 0; corners = 4; }
            for (int i = 0; i < 2; i++) { int h = b >> 2 * i & 3; d[i] = h == 3 ? (signed char)take(1) * 16 : h == 2 ? -16 : h * 16; }
            d[0] += (int)(l[0].xy >> y); d[1] += (int)(l[2].xy >> y); at = (int)(l[0].xy >> x) + 16;
#define PLUS(a, b) (((a) + (b)) & 0xffff | ((a) >> 16) + ((b) >> 16) << 16)
            if (a >> 2 & 3) { st = get_pair(a >> 2 & 3, l[0].st); move = (st - l[0].st) & 0xffff | (st >> 16) - (l[0].st >> 16) << 16; } else if (b >> 7) move = 0;
            l[0].st = PLUS(l[0].st, move); st = l[1].st;
            switch (b >> 4 & 7) { case 0: st = PLUS(st, move); break; case 1: st = PLUS(st, (move & 0xffff0000u) | ((u32)(signed char)take(1) & 0xffff)); break;
                case 2: st = PLUS(st, (move & 0xffff) | (u32)(signed char)take(1) << 16); break; default: st = get_pair((int)(b >> 4 & 7) - 2, st); }
            l[1] = l[2] = l[0]; l[1].st = l[2].st = st;
            l[0].xy = (u32)(at & 0xffff) << x | (u32)(d[0] & 0xffff) << y; l[1].xy = (u32)(at + 16 & 0xffff) << x | (u32)(d[join ? 1 : 0] & 0xffff) << y; l[2].xy = (u32)(at & 0xffff) << x | (u32)(d[1] & 0xffff) << y;
            for (int i = 0; i < 3; i++) o[i] = game(&l[i], f);
            grDrawTriangle(&o[0], &o[1], &o[2]); continue;
        }
        if (corners == 4) corners = 3;
        if (!(a >> 4 & 3)) {
            now = n + 1 - (int)take(1);
            if (from_w && (a & 3) == 2) {
                u32 c = take(1); v_t *v = &seen[n + 1]; *v = seen[now]; now = ++n;
                if (f & GS_V_COLOR) v->c = get_colour(c, v->c);
                v->st = get_pair(a >> 2 & 3, v->st); if (f & GS_K_TWO) v->st1 = get_pair(c >> 4 & 3, v->st1);
                g[now] = game(v, f);
            }
        } else if (from_w) {
            u32 c = take(1), whole; v_t *v = &seen[n + 1]; *v = seen[n]; now = ++n;
            v->xy = get_pair(a >> 4 & 3, v->xy); if (f & GS_V_COLOR) v->c = get_colour(c, v->c);
            v->w = get_step(a >> 2 & 3, v->w); whole = (c >> 2 & 3) == 3 ? take(4) : 0;
            v->fw = f & GS_K_FOGW && c >> 6 ? get_step(c >> 6, v->fw) : v->w;
            if ((c >> 2 & 3) == 3) v->z = whole; else if ((c >> 2 & 3) != 1) { bits_t z; z.f = line[0] + line[1] * fl(f & GS_K_FOGW ? v->fw : v->w); v->z = z.u; }
            v->st = get_pair(a & 3, v->st); if (f & GS_K_TWO) v->st1 = get_pair(c >> 4 & 3, v->st1);
            g[now] = game(v, f);
        } else {
            u32 c = f & (GS_V_COLOR | GS_V_OOZ | GS_K_TWO | GS_K_FOGW) ? take(1) : 0; v_t *v = &seen[n + 1]; *v = seen[n]; now = ++n;
            v->xy = get_pair(a >> 4 & 3, v->xy);
            if (f & GS_V_COLOR) switch (c & 3) { case 1: v->c = (v->c & 0xff000000) | take(1) * 0x10101u; break; case 2: v->c = (v->c & 0xff000000) | take(3); break; case 3: v->c = take(4); }
            v->w = (f & GS_K_STEPS ? get_step : get_long)(a >> 2 & 3, v->w); v->z = get_long(c >> 2 & 3, v->z); v->fw = (f & GS_K_STEPS ? get_step : get_long)(c >> 6, v->fw);
            if (f & GS_V_STF) for (int i = 0; i < (f & GS_K_TWO ? 4 : 2); i++) v->f[i] = take(4);
            else { v->st = !(f & GS_K_TWO) && c & 0x20 ? (a & 1) * 0xff0u | (a >> 1 & 1) * 0xff00000u : get_pair(a & 3, v->st); v->st1 = get_pair(c >> 4 & 3, v->st1); }
            g[now] = game(v, f);
        }
        if (join) { if (join == 2) { t[0] = t[1]; t[1] = t[2]; } if (join == 3) { t[1] = t[0]; t[0] = t[2]; } t[2] = now; }
        else { if (corners == 3) corners = 0; t[corners++] = now; }
        if (corners == 3) grDrawTriangle(&g[t[0]], &g[t[1]], &g[t[2]]);
    }
}
int main(int c, char **v) {
    if (c < 3) return 1;
    FILE *f = fopen(v[1], "rb"); fseek(f, 0, 2); long n = ftell(f) / 4; rewind(f); u32 *d = malloc((size_t)n * 4 + 64); n = (long)fread(d, 4, (size_t)n, f); to = fopen(v[2], "wb");
    { extern int line_off; if (getenv("WHOLE")) line_off = 2; }          /* every 1/z as it is, so that two versions must give exactly the same picture */
    drv.open = 1; drv.w = 640; drv.h = 480; looks_again(); stream_start(); sent_all(); total = 0;
    for (long i = 0; i < n;) {
        u32 h = d[i], op = h >> 24, len = h & 0xffff; const u32 *p = d + i + 1; if (i + 1 + len > n) break;
        i += len + 1; if (!h) continue;
        if (op == GS_STATE) { for (u32 k = 0; k < len; k++) set_reg((int)((h >> 16 & 255) + k), p[k]); continue; }
        if (op == GS_SET) { u32 nr = p[0], first = h >> 16 & 255; sets[nr].first = first; sets[nr].n = len - 1; memcpy(sets[nr].v, p + 1, len * 4 - 4); use_set(nr); continue; }
        if (op >> 2 == GS_USE >> 2) { use_set((op & 3) << 8 | (h >> 16 & 255)); continue; }
        if (op == GS_WALLS) { fprintf(stderr, "a recording with SHAPES=ON\n"); return 1; }
        if (op == GS_PACKED) { packed(h >> 16 & 255, p, len); continue; }
        if (op == GS_DEPTHLINE) { line[0] = fl(p[0]); line[1] = fl(p[1]); continue; }
        if (op == GS_SWAP) { drv.frames++; looks_again(); }
        state_flush(); prim_close(); cmd_bulk((int)op, (int)(h >> 16 & 255), p, 0, len); out_data(p, len);
        if (op == GS_HELLO) { drv.w = (int)(p[2] & 0xffff); drv.h = (int)(p[2] >> 16); sent_all(); }       /* a game that starts again: the Pi has forgotten everything */
    }
    out_flush(); fclose(to); if (odd) printf("%ld commands with other fields than this driver would send\n", odd); return 0;
}
