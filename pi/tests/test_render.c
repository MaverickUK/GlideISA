// Draws small cases and compares pixels with values worked out here, separately from the renderer.
#include <GLES2/gl2.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/lab.h"
#include "../src/output.h"
#include "../src/post.h"
#include "../src/render.h"
#include "../tools/demo.h"
#define W 64
#define H 48
static gs_t g; static uint8_t px[1024 * 1024 * 4]; static int fails, checks, pw, ph; static const char *what = "";
static void run(void) { render_feed(g.d, g.n); g.n = 0; }
static void grab(void) { gs_swap(&g, 0); run(); render_read_front(px, &pw, &ph); }
static void begin(const char *n) { what = n; g.n = 0; gs_hello(&g, W, H); }
static void near4(int x, int y, const float *want, float tol) {
    const uint8_t *p = px + (y * pw + x) * 4; checks++;
    for (int i = 0; i < 3; i++) if (fabsf(p[i] - want[i] * 255) > tol + 0.001f) {          // 64-bit ARM gives 64.000004 for 64
        if (fails++ < 25) printf("FAIL %s at %d,%d: got %d %d %d want %.1f %.1f %.1f\n", what, x, y, p[0], p[1], p[2], want[0] * 255, want[1] * 255, want[2] * 255);
        return; }
}
static void want(int x, int y, uint32_t rgb, float tol) { float f[3] = { (rgb >> 16 & 255) / 255.0f, (rgb >> 8 & 255) / 255.0f, (rgb & 255) / 255.0f }; near4(x, y, f, tol); }
static void ok(bool c, const char *m) { checks++; if (!c && fails++ < 25) printf("FAIL %s: %s\n", what, m); }
#define V_ALL (GS_V_COLOR | GS_V_OOW | GS_V_OOZ | GS_V_STF)
static void vert(float x, float y, uint32_t c, float oow, float ooz, float s, float t) {
    gs_w(&g, (uint32_t)GS_XY(x, y)); gs_w(&g, c); gs_w(&g, gs_f(oow)); gs_w(&g, gs_f(ooz)); gs_w(&g, gs_f(s * oow)); gs_w(&g, gs_f(t * oow)); }
static void rect(float x0, float y0, float x1, float y1, uint32_t c, float oow, float ooz, float s1, float t1) {
    gs_cmd(&g, GS_TRIS, V_ALL | GS_P_FAN, 24);
    vert(x0, y0, c, oow, ooz, 0, 0); vert(x1, y0, c, oow, ooz, s1, 0); vert(x1, y1, c, oow, ooz, s1, t1); vert(x0, y1, c, oow, ooz, 0, t1); }
static void full(uint32_t c) { rect(0, 0, W, H, c, 1, 0, 256, 256); }
static float rnd(void) { return (rand() % 256) / 255.0f; }
static uint32_t pack(const float *c) { return (uint32_t)lrintf(c[3] * 255) << 24 | (uint32_t)lrintf(c[0] * 255) << 16 | (uint32_t)lrintf(c[1] * 255) << 8 | (uint32_t)lrintf(c[2] * 255); }
static float cl(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
static void tex1(uint32_t addr, int fmt, const void *p, int bytes) { gs_mem(&g, GS_TEXMEM, addr, p, (uint32_t)bytes); gs_state(&g, GS_R_TEXADDR, addr); gs_state(&g, GS_R_TEXFORMAT, gs_texfmt(fmt, 8, 8, 3)); gs_state(&g, GS_R_TEXMODE, 0); }

static bool four;                                        // drawing with 4 samples
static void t_cover(void) {
    begin("coverage"); gs_clear(&g, 0xff000040, 0xffff); rect(10, 5, 20, 9, 0xffff8020, 1, 0, 0, 0); grab();
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) want(x, y, x >= 10 && x < 20 && y >= 5 && y < 9 ? 0xff8020 : 0x000040, 0);
    begin("lower-left origin and clip"); gs_clear(&g, 0xff000040, 0xffff); gs_state(&g, GS_R_MISC, 1 << 4 | 1 << 6);
    gs_state(&g, GS_R_CLIPMIN, 12 | 6 << 16); gs_state(&g, GS_R_CLIPMAX, 60 | 40 << 16); rect(10, 5, 20, 9, 0xffff8020, 1, 0, 0, 0); grab();
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) want(x, y, x >= 12 && x < 20 && H - 1 - y >= 6 && H - 1 - y < 9 ? 0xff8020 : 0x000040, four && x == 11 ? 255 : 0);     // the software GPU lets half a pixel past the clip window with 4 samples
    begin("clear obeys clip and colour mask"); gs_clear(&g, 0xff112233, 0xffff); gs_state(&g, GS_R_CLIPMIN, 8 | 8 << 16); gs_state(&g, GS_R_CLIPMAX, 16 | 16 << 16); gs_clear(&g, 0xffffffff, 0);
    gs_state(&g, GS_R_MISC, 0); gs_clear(&g, 0xff00ff00, 0); grab();
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) want(x, y, x >= 8 && x < 16 && y >= 8 && y < 16 ? 0xffffff : 0x112233, 0);
}

// Strips one pixel wide, as Blood draws everything: each triangle's corners lie on the pixels' centres, and it has one row or column of them.
static void corners(const float (*v)[2], uint32_t c) { gs_cmd(&g, GS_TRIS, V_ALL | GS_P_LIST, 18); for (int i = 0; i < 3; i++) vert(v[i][0], v[i][1], c, 1, 0, 0, 0); }
static uint32_t stripe(int i) { static const uint32_t c[3] = { 0xff0000, 0x00ff00, 0x0000ff }; return c[i % 3]; }
static void t_strips(void) {
    begin("columns of one pixel"); gs_clear(&g, 0xffffffff, 0xffff);
    for (int x = 0; x < W; x++) { float l = x + 0.5f; corners((const float[3][2]){ { l, 4.5f }, { l + 1, 4.5f }, { l, 40.5f } }, 0xff000000 | stripe(x)); } grab();
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) want(x, y, y >= 4 && y < 40 ? stripe(x) : 0xffffff, 0);
    begin("rows of one pixel"); gs_clear(&g, 0xffffffff, 0xffff);
    for (int y = 0; y < H; y++) { float t = y + 0.5f, l = 3.5f, r = 60.5f; if (y & 1) corners((const float[3][2]){ { r, t }, { l, t + 1 }, { l, t } }, 0xff000000 | stripe(y)); else corners((const float[3][2]){ { l, t }, { r, t }, { r, t + 1 } }, 0xff000000 | stripe(y)); } grab();
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) want(x, y, x >= 3 && x < 60 ? stripe(y) : 0xffffff, 0);
    begin("corners on centres"); gs_clear(&g, 0xffffffff, 0xffff);
    for (int x = 0; x < W; x += 8) for (int y = 0; y < H; y += 8) rect(x + 0.5f, y + 0.5f, x + 8.5f, y + 8.5f, 0xff000000 | stripe(x / 8 + y / 8), 1, 0, 0, 0);
    grab(); for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) want(x, y, stripe(x / 8 + y / 8), 0);
}

static float factor(int f, float local, float oa, float la, float ta, float trgb) {
    float v = 0; switch (f & 7) { case 1: v = local; break; case 2: v = oa; break; case 3: v = la; break; case 4: v = ta; break; case 5: v = trgb; break; }
    return f & 8 ? 1 - v : v; }
static float unit(int fn, float f, float o, float l, float la) {
    switch (fn) { case 0: return 0; case 1: return l; case 2: return la; case 3: return cl(f * o); case 4: return cl(f * o + l); case 5: return cl(f * o + la); case 6: return cl(f * (o - l));
    case 7: return cl(f * (o - l) + l); case 8: return cl(f * (o - l) + la); case 9: return cl(l - f * l); case 16: return cl(la - f * l); } return -1; }
static void t_combine(void) {
    static const int fns[] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 16 }, facs[] = { 0, 1, 2, 3, 4, 5, 8, 9, 10, 11, 12, 13 };
    for (int n = 0; n < 1500; n++) {
        float it[4] = { rnd(), rnd(), rnd(), rnd() }, k[4] = { rnd(), rnd(), rnd(), rnd() }, tx[4];
        uint16_t t = (uint16_t)rand(); tx[3] = (t >> 12) / 15.0f; tx[0] = (t >> 8 & 15) / 15.0f; tx[1] = (t >> 4 & 15) / 15.0f; tx[2] = (t & 15) / 15.0f;
        int cf = fns[n % 11], cx = facs[n / 11 % 12], cl_ = rand() % 2, co = rand() % 3, ci = rand() % 4 == 0, af = fns[rand() % 11], ax = facs[rand() % 12], al = rand() % 2, ao = rand() % 3, ai = rand() % 4 == 0, tfn = rand() % 4 ? 1 : 0, tinv = rand() % 4 == 0;
        static char nm[160]; snprintf(nm, sizeof nm, "combine colour %d/%d/%d/%d/%d alpha %d/%d/%d/%d/%d tex %d/%d", cf, cx, cl_, co, ci, af, ax, al, ao, ai, tfn, tinv); begin(nm);
        gs_clear(&g, 0xff000000, 0xffff); tex1(0x1000, 0xc, &t, 2);
        gs_state(&g, GS_R_TEXCOMBINE, (uint32_t)(tfn | tinv << 12 | tfn << 16 | tinv << 28)); gs_state(&g, GS_R_CONSTCOLOR, pack(k));
        gs_state(&g, GS_R_COLORCOMBINE, gs_combine(cf, cx, cl_, co, ci)); gs_state(&g, GS_R_ALPHACOMBINE, gs_combine(af, ax, al, ao, ai));
        gs_state(&g, GS_R_BLEND, gs_blend(4, 0, 4, 0)); full(pack(it));
        // Then show alpha: draw again as colour x src alpha onto the lower half.
        gs_state(&g, GS_R_CLIPMIN, 0 | 24 << 16); gs_clear(&g, 0xffffffff, 0xffff); gs_state(&g, GS_R_BLEND, gs_blend(0, 1, 4, 0)); full(pack(it)); grab();
        for (int i = 0; i < 4; i++) { float v = tfn ? tx[i] : 0; tx[i] = tinv ? 1 - v : v; }
        const float *L = cl_ ? k : it, *O = co == 0 ? it : co == 1 ? tx : k; float la = al ? k[3] : it[3], oa = ao == 0 ? it[3] : ao == 1 ? tx[3] : k[3], out[3], a;
        for (int i = 0; i < 3; i++) { out[i] = unit(cf, factor(cx, L[i], oa, la, tx[3], tx[i]), O[i], L[i], la); if (ci) out[i] = 1 - out[i]; }
        a = unit(af, factor(ax, la, oa, la, tx[3], tx[3]), oa, la, la); if (ai) a = 1 - a;
        near4(30, 10, out, 1.6f); float aaa[3] = { a, a, a }; near4(30, 40, aaa, 1.6f);
    }
}

static void t_formats(void) {
    static uint32_t pal[256], ncc[12]; int y[16], iq[8][3]; memset(ncc, 0, sizeof ncc);
    for (int i = 0; i < 256; i++) pal[i] = (uint32_t)rand() & 0xffffff;
    for (int i = 0; i < 16; i++) { y[i] = rand() & 255; ncc[i / 4] |= (uint32_t)y[i] << (8 * (i % 4)); }
    for (int i = 0; i < 8; i++) for (int c = 0; c < 3; c++) { iq[i][c] = rand() % 511 - 255; ncc[4 + i] |= (uint32_t)(iq[i][c] & 0x1ff) << (18 - 9 * c); }
    static const int fmts[] = { 0, 1, 2, 3, 4, 5, 8, 9, 10, 11, 12, 13, 14 };
    for (int n = 0; n < 390; n++) {
        int f = fmts[n % 13]; uint16_t v = (uint16_t)rand(); float c[4]; int lo = v & 255; static char nm[60]; snprintf(nm, sizeof nm, "texture format %d value %04x", f, v); begin(nm);
        gs_cmd(&g, GS_PALETTE, 0, 256); memcpy(gs_room(&g, 256), pal, 1024); gs_cmd(&g, GS_NCC, 0, 12); memcpy(gs_room(&g, 12), ncc, 48);
        c[3] = f < 8 ? 1 : (v >> 8) / 255.0f;
        switch (f & 7) { case 0: c[0] = (lo >> 5) / 7.0f; c[1] = (lo >> 2 & 7) / 7.0f; c[2] = (lo & 3) / 3.0f; break;
        case 1: for (int i = 0; i < 3; i++) c[i] = cl((y[lo >> 4] + iq[lo >> 2 & 3][i] + iq[4 + (lo & 3)][i]) / 255.0f); break; }
        if (f == 2) c[0] = c[1] = c[2] = c[3] = lo / 255.0f;
        if (f == 3 || f == 13) c[0] = c[1] = c[2] = lo / 255.0f;
        if (f == 4) { c[0] = c[1] = c[2] = (lo & 15) / 15.0f; c[3] = (lo >> 4) / 15.0f; }
        if (f == 5 || f == 14) for (int i = 0; i < 3; i++) c[i] = (pal[lo] >> (16 - 8 * i) & 255) / 255.0f;
        if (f == 10) { c[0] = (v >> 11) / 31.0f; c[1] = (v >> 5 & 63) / 63.0f; c[2] = (v & 31) / 31.0f; c[3] = 1; }
        if (f == 11) { c[0] = (v >> 10 & 31) / 31.0f; c[1] = (v >> 5 & 31) / 31.0f; c[2] = (v & 31) / 31.0f; c[3] = (float)(v >> 15); }
        if (f == 12) { c[0] = (v >> 8 & 15) / 15.0f; c[1] = (v >> 4 & 15) / 15.0f; c[2] = (v & 15) / 15.0f; c[3] = (v >> 12) / 15.0f; }
        gs_clear(&g, 0xffffffff, 0xffff); tex1(0x1000, f, &v, 2);
        gs_state(&g, GS_R_COLORCOMBINE, gs_combine(3, 8, 0, 1, 0)); gs_state(&g, GS_R_ALPHACOMBINE, gs_combine(3, 8, 0, 1, 0)); full(0xffffffff);
        gs_state(&g, GS_R_CLIPMIN, 24 << 16); gs_clear(&g, 0xffffffff, 0xffff); gs_state(&g, GS_R_BLEND, gs_blend(0, 1, 4, 0)); full(0xffffffff); grab();
        near4(30, 10, c, 1.6f); float a[3] = { c[3], c[3], c[3] }; near4(30, 40, a, 1.6f);
    }
}

static void t_perspective(void) {                    // s,t and colour against hand interpolation
    begin("perspective"); static uint8_t t[256 * 256]; for (int y = 0; y < 256; y++) for (int x = 0; x < 256; x++) t[y * 256 + x] = (uint8_t)x;
    gs_mem(&g, GS_TEXMEM, 0x10000, t, sizeof t); gs_state(&g, GS_R_TEXADDR, 0x10000); gs_state(&g, GS_R_TEXFORMAT, gs_texfmt(3, 0, 0, 3));
    gs_state(&g, GS_R_TEXMODE, 2 | 3 << 2); gs_state(&g, GS_R_COLORCOMBINE, gs_combine(3, 8, 0, 1, 0)); gs_clear(&g, 0, 0xffff);
    float w0 = 1, w1 = 0.1f; gs_cmd(&g, GS_TRIS, V_ALL | GS_P_FAN, 24); vert(0, 0, ~0u, w0, 0, 0, 0); vert(W, 0, ~0u, w1, 0, 256, 0); vert(W, H, ~0u, w1, 0, 256, 256); vert(0, H, ~0u, w0, 0, 0, 256); grab();
    for (int x = 1; x < W - 1; x++) { float k = (x + 0.5f) / W, s = k * 256 * w1 / (w0 + (w1 - w0) * k); float c = (s - 0.5f) / 255; float f[3] = { c, c, c }; near4(x, 20, f, 1.5f); }
    begin("packed st matches float st"); gs_mem(&g, GS_TEXMEM, 0x10000, t, sizeof t); gs_state(&g, GS_R_TEXADDR, 0x10000); gs_state(&g, GS_R_TEXFORMAT, gs_texfmt(3, 0, 0, 3));
    gs_state(&g, GS_R_TEXMODE, 2 | 3 << 2); gs_state(&g, GS_R_COLORCOMBINE, gs_combine(3, 8, 0, 1, 0)); gs_clear(&g, 0, 0xffff);
    gs_cmd(&g, GS_TRIS, GS_V_OOW | GS_V_ST16 | GS_P_STRIP, 12); static const int c[4][2] = { { 0, 0 }, { 1, 0 }, { 0, 1 }, { 1, 1 } };
    for (int i = 0; i < 4; i++) { gs_w(&g, (uint32_t)GS_XY(c[i][0] * W, c[i][1] * H)); gs_w(&g, gs_f(c[i][0] ? w1 : w0)); gs_w(&g, (uint32_t)(c[i][0] * 4096) | (uint32_t)(c[i][1] * 4096) << 16); } grab();
    for (int x = 1; x < W - 1; x++) { float k = (x + 0.5f) / W, s = k * 256 * w1 / (w0 + (w1 - w0) * k); float v = (s - 0.5f) / 255; float f[3] = { v, v, v }; near4(x, 20, f, 1.5f); }
    begin("colour is linear on screen"); gs_clear(&g, 0, 0xffff); gs_cmd(&g, GS_TRIS, V_ALL | GS_P_FAN, 24); vert(0, 0, 0xff000000, w0, 0, 0, 0); vert(W, 0, ~0u, w1, 0, 0, 0); vert(W, H, ~0u, w1, 0, 0, 0); vert(0, H, 0xff000000, w0, 0, 0, 0); grab();
    for (int x = 0; x < W; x++) { float v = (x + 0.5f) / W; float f[3] = { v, v, v }; near4(x, 30, f, 1.5f); }
}

static void t_aspect_mips(void) {
    for (int a = 0; a < 7; a++) {                    // a left/right and top/bottom marked texture in every shape
        static uint16_t t[256 * 256]; static char nm[40]; snprintf(nm, sizeof nm, "aspect %d", a); begin(nm); int w = a > 3 ? 64 >> (a - 3) : 64, h = a < 3 ? 64 >> (3 - a) : 64;
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) t[y * w + x] = (uint16_t)((x < w / 2 ? 31 << 11 : 0) | (y < h / 2 ? 31 : 0) | 32 << 5);
        gs_mem(&g, GS_TEXMEM, 0, t, (uint32_t)(w * h * 2)); gs_state(&g, GS_R_TEXFORMAT, gs_texfmt(10, 2, 2, a)); gs_state(&g, GS_R_COLORCOMBINE, gs_combine(3, 8, 0, 1, 0)); gs_clear(&g, 0, 0xffff);
        rect(0, 0, W, H, ~0u, 1, 0, a > 3 ? (float)(256 >> (a - 3)) : 256, a < 3 ? (float)(256 >> (3 - a)) : 256); grab();
        want(5, 5, 0xff82ff, 1); want(60, 5, 0x0082ff, 1); want(5, 43, 0xff8200, 1); want(60, 43, 0x008200, 1);
    }
    static const uint8_t lev[9] = { 10, 40, 70, 100, 130, 160, 190, 220, 250 }; static uint8_t t[90000]; uint32_t n = 0;
    for (int l = 0; l < 9; l++) { int s = 256 >> l, b = (s * s + 3) & ~3; memset(t + n, lev[l], (size_t)b); n += (uint32_t)b; }
    for (int l = 0; l < 6; l++) {                    // draw at 1:1 for level l
        static char nm[40]; snprintf(nm, sizeof nm, "mip level %d", l); begin(nm); gs_mem(&g, GS_TEXMEM, 0x20000, t, n); gs_state(&g, GS_R_TEXADDR, 0x20000); gs_state(&g, GS_R_TEXFORMAT, gs_texfmt(3, 8, 0, 3));
        gs_state(&g, GS_R_TEXMODE, 1 << 4); gs_state(&g, GS_R_COLORCOMBINE, gs_combine(3, 8, 0, 1, 0)); gs_clear(&g, 0, 0xffff); float k = (float)(1 << l); rect(0, 0, W, H, ~0u, 1, 0, W * k, H * k); grab(); want(20, 20, lev[l] * 0x10101u, 0);
        gs_state(&g, GS_R_TEXMODE, 1 << 4 | 4u << 16); rect(0, 0, W, H, ~0u, 1, 0, W * k, H * k); grab(); want(20, 20, lev[l + 1] * 0x10101u, 0);
    }
}

// Depths written straight into the buffer, and comparing with a fixed value while storing the real depth (Archimedean Dynasty's cockpit).
static void depth_rows(int x, int y, int w, int h, const uint16_t *p, uint32_t flags, uint32_t key) {
    int row = (w + 1) / 2; gs_cmd(&g, GS_LFB, flags | GS_LFB_DEPTH, (uint32_t)(3 + row * h)); gs_w(&g, (uint32_t)x | (uint32_t)y << 16); gs_w(&g, (uint32_t)w | (uint32_t)h << 16); gs_w(&g, key << 16);
    for (int j = 0; j < h; j++) for (int i = 0; i < row; i++) gs_w(&g, p[j * w + 2 * i] | (uint32_t)(2 * i + 1 < w ? p[j * w + 2 * i + 1] : 0) << 16);
}
static void t_fixed_depth(void) {
    static uint16_t d[W * H]; static char nm[90]; srand(3);
    for (int m = 1; m < 3; m++) for (int f = 0; f < 8; f++) for (int own = 0; own < 2; own++) {
        snprintf(nm, sizeof nm, "%c compared with a fixed value, test %d, stored %d", m == 1 ? 'z' : 'w', f, own); begin(nm);
        const int v0 = 0x5000; int X = 3, Y = 5, WW = W - 7, HH = H - 9;     // three values around the fixed one, in random pieces
        for (int j = 0; j < HH; j++) for (int i = 0; i < WW; i++) d[j * WW + i] = (uint16_t)(rand() % 3 && i ? d[j * WW + i - 1] : rand() % 2 && j ? d[(j - 1) * WW + i] : v0 - 1 + rand() % 4);
        gs_state(&g, GS_R_DEPTH, gs_depth(m, 7, 1, 0)); gs_clear(&g, 0xff0000ff, 0x4000); depth_rows(X, Y, WW, HH, d, 4, (uint32_t)v0 + 2);      // v0 + 2 = leave alone
        // stored: 0x6800, which is w = 96. Two triangles over each other: the second sees what the first stored.
        gs_state(&g, GS_R_DEPTH, gs_depth(m + 2, f, (unsigned)own, v0)); rect(0, 0, W, H, 0xffff0000, 1 / 96.0f, 0x6800, 0, 0); rect(0, 0, W, H, 0xff00ff00, 1 / 96.0f, 0x6800, 0, 0);
        gs_state(&g, GS_R_DEPTH, gs_depth(m, 1, 0, 0)); rect(0, 0, W / 2, H, 0xffffffff, 1 / 88.0f, 0x6600, 0, 0); grab(); int bad = 0;      // white where the depth is beyond 0x6600
        for (int j = 0; j < H; j++) for (int i = 0; i < W; i++) {
            int in = i >= X && i < X + WW && j >= Y && j < Y + HH, z = in ? d[(j - Y) * WW + i - X] : 0x4000; if (z == v0 + 2) z = 0x4000;
            uint32_t c = 0x0000ff; for (int k = 0; k < 2; k++) { int less = v0 < z, eq = v0 == z; if (less ? f & 1 : eq ? f & 2 : f & 4) { c = k ? 0x00ff00 : 0xff0000; if (own) z = 0x6800; } }
            if (i < W / 2 && z > 0x6600) c = 0xffffff;
            const uint8_t *q = px + (j * W + i) * 4; if (((uint32_t)q[0] << 16 | (uint32_t)q[1] << 8 | q[2]) != c) bad++;
        }
        ok(!bad, "every pixel"); if (bad) printf("  %d pixels wrong\n", bad);
    }
    begin("depth before the mode is set"); gs_state(&g, GS_R_DEPTH, gs_depth(2, 7, 1, 0)); gs_state(&g, GS_R_DEPTH, 0); d[0] = d[1] = 0; depth_rows(8, 8, 2, 1, d, 0, 0);
    gs_state(&g, GS_R_DEPTH, gs_depth(4, 5, 1, 0)); full(0xffff0000); grab(); want(8, 8, 0x000000, 0); want(10, 8, 0xff0000, 0); want(8, 9, 0xff0000, 0);
}
static void t_tests(void) {
    for (int f = 0; f < 8; f++) for (int d = -1; d <= 1; d++) {
        bool pass = f == 7 || (f & 1 && d < 0) || (f & 2 && d == 0) || (f & 4 && d > 0); static char nm[60];
        snprintf(nm, sizeof nm, "alpha test %d %+d", f, d); begin(nm); gs_clear(&g, 0xff0000ff, 0xffff); gs_state(&g, GS_R_ALPHATEST, (uint32_t)f | 100u << 8); full((uint32_t)(100 + d) << 24 | 0xff0000); grab(); want(9, 9, pass ? 0xff0000 : 0x0000ff, 0);
        snprintf(nm, sizeof nm, "z test %d %+d", f, d); begin(nm); gs_state(&g, GS_R_DEPTH, gs_depth(1, 7, 1, 0)); gs_clear(&g, 0xff0000ff, 0); rect(0, 0, W, H, 0xff0000ff, 1, 5000, 0, 0); gs_state(&g, GS_R_DEPTH, gs_depth(1, f, 1, 0)); rect(0, 0, W, H, 0xffff0000, 1, 5000.0f + d, 0, 0); grab(); want(9, 9, pass ? 0xff0000 : 0x0000ff, 0);
        snprintf(nm, sizeof nm, "z bias %d %+d", f, d); begin(nm); gs_state(&g, GS_R_DEPTH, gs_depth(1, 7, 1, 0)); gs_clear(&g, 0xff0000ff, 0); rect(0, 0, W, H, 0xff0000ff, 1, 5000, 0, 0); gs_state(&g, GS_R_DEPTH, gs_depth(1, f, 1, d)); rect(0, 0, W, H, 0xffff0000, 1, 5000, 0, 0); grab(); want(9, 9, pass ? 0xff0000 : 0x0000ff, 0);
        for (float w = 1.5f; w < 9000; w *= 7) { snprintf(nm, sizeof nm, "w test %d %+d at w=%g", f, d, w); begin(nm); gs_state(&g, GS_R_DEPTH, gs_depth(2, 7, 1, 0)); gs_clear(&g, 0xff0000ff, 0xffff); rect(0, 0, W, H, 0xff0000ff, 1 / w, 0, 0, 0); gs_state(&g, GS_R_DEPTH, gs_depth(2, f, 1, 0));
            rect(0, 0, W, H, 0xffff0000, 1 / (w * (1 + d * 0.003f)), 0, 0, 0); grab(); want(9, 9, pass ? 0xff0000 : 0x0000ff, 0); }
        snprintf(nm, sizeof nm, "w bias %d %+d", f, d); begin(nm); gs_state(&g, GS_R_DEPTH, gs_depth(2, 7, 1, 0)); gs_clear(&g, 0xff0000ff, 0xffff); rect(0, 0, W, H, 0xff0000ff, 1 / 50.0f, 0, 0, 0); gs_state(&g, GS_R_DEPTH, gs_depth(2, f, 1, d * 8)); rect(0, 0, W, H, 0xffff0000, 1 / 50.0f, 0, 0, 0); grab(); want(9, 9, pass ? 0xff0000 : 0x0000ff, 0);
    }
    begin("w clear value"); gs_state(&g, GS_R_DEPTH, gs_depth(2, 1, 1, 0)); gs_clear(&g, 0xff0000ff, 5 << 12 | 0x800); rect(0, 0, 32, H, 0xffff0000, 1 / 47.0f, 0, 0, 0); rect(32, 0, W, H, 0xffff0000, 1 / 49.0f, 0, 0, 0); grab(); want(9, 9, 0xff0000, 0); want(50, 9, 0x0000ff, 0); // 0x5800 is w = 48
    begin("depth mask off"); gs_state(&g, GS_R_DEPTH, gs_depth(2, 1, 0, 0)); gs_clear(&g, 0xff0000ff, 0); rect(0, 0, W, H, 0xffff0000, 0.5f, 0, 0, 0); rect(0, 0, W, H, 0xff00ff00, 0.1f, 0, 0, 0); grab(); want(9, 9, 0x00ff00, 0);
    for (int c = 0; c < 3; c++) {                    // counter-clockwise with y up is positive
        static char nm[40]; snprintf(nm, sizeof nm, "cull %d", c); begin(nm); gs_clear(&g, 0xff0000ff, 0xffff); gs_state(&g, GS_R_MISC, (uint32_t)c | 1 << 4);
        gs_cmd(&g, GS_TRIS, GS_V_COLOR, 12); static const int v[6][2] = { { 0, 0 }, { 30, 0 }, { 0, 40 }, { 34, 0 }, { 34, 40 }, { 64, 0 } }; for (int i = 0; i < 6; i++) { gs_w(&g, (uint32_t)GS_XY(v[i][0], v[i][1])); gs_w(&g, 0xffff0000); } grab();
        want(5, 5, c == 2 ? 0x0000ff : 0xff0000, 0); want(38, 5, c == 1 ? 0x0000ff : 0xff0000, 0);
        snprintf(nm, sizeof nm, "cull %d on a strip", c); begin(nm); gs_clear(&g, 0xff0000ff, 0xffff); gs_state(&g, GS_R_MISC, (uint32_t)c | 1 << 4);
        gs_cmd(&g, GS_TRIS, GS_V_COLOR | GS_P_STRIP, 12); for (int i = 0; i < 6; i++) { gs_w(&g, (uint32_t)GS_XY(i / 2 * 32, i & 1 ? 0 : 48)); gs_w(&g, 0xffff0000); } grab();
        for (int x = 2; x < 64; x += 6) { want(x, 6, c == 2 ? 0x0000ff : 0xff0000, 0); want(x, 40, c == 2 ? 0x0000ff : 0xff0000, 0); }
    }
    begin("chroma key"); uint16_t t[2] = { 0xf81f, 0xf81e }; gs_mem(&g, GS_TEXMEM, 0, t, 4); gs_state(&g, GS_R_TEXFORMAT, gs_texfmt(10, 7, 7, 2)); gs_state(&g, GS_R_COLORCOMBINE, gs_combine(3, 8, 0, 1, 0)); gs_state(&g, GS_R_CHROMA, 1u << 24 | 0xff00ff); gs_clear(&g, 0xff00ff00, 0xffff); rect(0, 0, W, H, ~0u, 1, 0, 256, 128); grab(); want(10, 10, 0x00ff00, 0); want(50, 10, 0xff00f7, 0);
}

static void t_blend(void) {
    static const int s[] = { 0, 1, 2, 3, 4, 5, 6, 7, 15 }, d[] = { 0, 1, 2, 3, 4, 5, 6, 7 };
    for (int i = 0; i < 9; i++) for (int j = 0; j < 8; j++) for (int n = 0; n < 3; n++) {
        float a[4] = { rnd(), rnd(), rnd(), rnd() }, b[4] = { rnd(), rnd(), rnd(), rnd() }, o[3]; static char nm[40]; snprintf(nm, sizeof nm, "blend %d,%d", s[i], d[j]); begin(nm);
        gs_state(&g, GS_R_MISC, 3 << 4); gs_clear(&g, pack(b), 0xffff); gs_state(&g, GS_R_BLEND, gs_blend(s[i], d[j], 4, 0)); full(pack(a)); grab();
        for (int c = 0; c < 3; c++) { float sf[8] = { 0, a[3], b[c], b[3], 1, 1 - a[3], 1 - b[c], 1 - b[3] }, df[8] = { 0, a[3], a[c], b[3], 1, 1 - a[3], 1 - a[c], 1 - b[3] };
            o[c] = cl(a[c] * (s[i] == 15 ? fminf(a[3], 1 - b[3]) : sf[s[i]]) + b[c] * df[d[j]]); } near4(9, 9, o, 1.6f); }
    begin("frame alpha reads as 1 unless written"); gs_clear(&g, 0x00204060, 0xffff); gs_state(&g, GS_R_BLEND, gs_blend(0, 3, 0, 4)); full(~0u); grab(); want(9, 9, 0x204060, 1);
}

static void t_fog(void) {
    uint8_t tab[64]; for (int i = 0; i < 64; i++) tab[i] = (uint8_t)(i * 4 + (i & 1) * 3); float col[3] = { 0.8f, 0.4f, 0.2f }, fc[3] = { 0.2f, 0.6f, 1.0f }; float cc[4] = { 0.8f, 0.4f, 0.2f, 0.25f }, fcc[4] = { 0.2f, 0.6f, 1.0f, 1 };
    for (int m = 0; m < 4; m++) for (float w = 1; w < 40000; w *= 1.37f) {
        // independently: find the two table entries whose w values surround this one, and interpolate in 1/w
        float f = tab[63] / 255.0f; for (int i = 0; i < 63; i++) { float a = powf(2, 3 + (float)(i / 4)) / (float)(8 - i % 4), b = powf(2, 3 + (float)((i + 1) / 4)) / (float)(8 - (i + 1) % 4); if (w >= a && w < b) { float k = (1 / a - 1 / w) / (1 / a - 1 / b); f = (tab[i] + (tab[i + 1] - tab[i]) * k) / 255.0f; } }
        static char nm[60]; snprintf(nm, sizeof nm, "table fog mode %d w=%g", m, w); begin(nm); gs_cmd(&g, GS_FOGTABLE, 0, 16); memcpy(gs_room(&g, 16), tab, 64); gs_state(&g, GS_R_FOGMODE, 2u | (uint32_t)m << 8); gs_state(&g, GS_R_FOGCOLOR, pack(fcc)); gs_clear(&g, 0, 0xffff); rect(0, 0, W, H, pack(cc), 1 / w, 0, 0, 0); grab();
        float o[3]; for (int i = 0; i < 3; i++) o[i] = (m & 1 ? 0 : col[i] * (1 - f)) + (m & 2 ? 0 : fc[i] * f); near4(9, 9, o, 2.2f); }
    begin("blend with the colour before fog"); gs_state(&g, GS_R_FOGMODE, 1); gs_state(&g, GS_R_FOGCOLOR, pack(fcc)); gs_state(&g, GS_R_BLEND, 0x04f4); gs_clear(&g, 0xff808080, 0xffff); full(pack(cc)); grab(); float pf[3]; for (int i = 0; i < 3; i++) pf[i] = fminf(1, 128 / 255.0f * col[i] + col[i] * 0.75f + fc[i] * 0.25f); near4(9, 9, pf, 2.2f);
    begin("fog from vertex alpha"); gs_state(&g, GS_R_FOGMODE, 1); gs_state(&g, GS_R_FOGCOLOR, pack(fcc)); gs_clear(&g, 0, 0xffff); full(pack(cc)); grab(); float o[3]; for (int i = 0; i < 3; i++) o[i] = col[i] * 0.75f + fc[i] * 0.25f; near4(9, 9, o, 1.6f);
}

static void t_reopen(void) {
    static uint16_t t[64]; for (int i = 0; i < 64; i++) t[i] = 0x07e0;
    begin("textures stay when the display is opened again"); tex1(4096, 10, t, 128); run(); begin("textures stay when the display is opened again");
    gs_state(&g, GS_R_TEXADDR, 4096); gs_state(&g, GS_R_TEXFORMAT, gs_texfmt(10, 5, 5, 3)); gs_state(&g, GS_R_COLORCOMBINE, gs_combine(3, 8, 0, 1, 0)); gs_clear(&g, 0, 0xffff); full(0xffffffff); grab(); want(20, 20, 0x00ff00, 0);
}
static void t_memory(void) {
    begin("texture changed after use"); uint16_t t = 0xf800; tex1(0x3000, 10, &t, 2); gs_state(&g, GS_R_COLORCOMBINE, gs_combine(3, 8, 0, 1, 0)); gs_clear(&g, 0, 0xffff); rect(0, 0, 32, H, ~0u, 1, 0, 0, 0); t = 0x07e0; gs_mem(&g, GS_TEXMEM, 0x3000, &t, 2); rect(32, 0, W, H, ~0u, 1, 0, 0, 0); grab(); want(9, 9, 0xff0000, 0); want(50, 9, 0x00ff00, 0);
    begin("kept palettes"); { uint8_t one = 7; tex1(0x3000, 5, &one, 1); tex1(0x3400, 5, &one, 1); gs_state(&g, GS_R_COLORCOMBINE, gs_combine(3, 8, 0, 1, 0)); gs_clear(&g, 0, 0xffff);
        static const uint32_t col[3] = { 0xff0000, 0x00ff00, 0x0000ff }; for (uint32_t k = 0; k < 3; k++) { uint32_t q[257] = { k * 60 }; q[1 + 7] = col[k]; gs_cmd(&g, GS_PALETTE, GS_PAL_KEEP, 257); memcpy(gs_room(&g, 257), q, 1028); }
        for (int f = 0; f < 3; f++) { for (uint32_t k = 0; k < 6; k++) { gs_cmd(&g, GS_PALAGAIN, 0, 1); *gs_room(&g, 1) = k % 2 * 120; gs_state(&g, GS_R_TEXADDR, k % 2 ? 0x3400 : 0x3000); rect((int)k * 10, 0, (int)k * 10 + 10, H, ~0u, 1, 0, 0, 0); }
            unsigned was = rstats.tex_uploads; grab(); for (int k = 0; k < 6; k++) want(k * 10 + 5, 9, col[k % 2 * 2], 0); if (f) { checks++; if (rstats.tex_uploads != was) { fails++; printf("FAIL kept palettes: textures made again\n"); } } }
    }
    begin("one texture, many palettes"); { uint8_t one = 7; tex1(0x3000, 5, &one, 1); gs_state(&g, GS_R_COLORCOMBINE, gs_combine(3, 8, 0, 1, 0)); gs_clear(&g, 0, 0xffff);
        for (uint32_t k = 0; k < 60; k++) { uint32_t q[257] = { k }; q[1 + 7] = k * 0x040201; gs_cmd(&g, GS_PALETTE, GS_PAL_KEEP, 257); memcpy(gs_room(&g, 257), q, 1028); }
        for (int f = 0; f < 3; f++) { for (uint32_t k = 0; k < 60; k++) { gs_cmd(&g, GS_PALAGAIN, 0, 1); *gs_room(&g, 1) = k; rect((float)k, 0, (float)k + 1, H, ~0u, 1, 0, 0, 0); }
            unsigned was = rstats.tex_uploads; grab(); for (uint32_t k = 0; k < 60; k++) want((int)k, 9, k * 0x040201, 0); if (f) { checks++; if (rstats.tex_uploads != was) { fails++; printf("FAIL many palettes: %u textures made again\n", rstats.tex_uploads - was); } } }
        one = 8; gs_mem(&g, GS_TEXMEM, 0x3000, &one, 1); rect(0, 0, W, H, ~0u, 1, 0, 0, 0); grab(); want(30, 9, 0, 0);
    }
    begin("palette changed after use"); uint32_t p[256] = { 0 }; p[7] = 0x123456; gs_cmd(&g, GS_PALETTE, 0, 256); memcpy(gs_room(&g, 256), p, 1024); uint8_t v = 7; tex1(0x3000, 5, &v, 1); gs_state(&g, GS_R_COLORCOMBINE, gs_combine(3, 8, 0, 1, 0)); gs_clear(&g, 0, 0xffff); rect(0, 0, 32, H, ~0u, 1, 0, 0, 0); p[7] = 0x654321; gs_cmd(&g, GS_PALETTE, 0, 256); memcpy(gs_room(&g, 256), p, 1024); rect(32, 0, W, H, ~0u, 1, 0, 0, 0); grab(); want(9, 9, 0x123456, 0); want(50, 9, 0x654321, 0);
    begin("2,000 textures in one frame"); gs_state(&g, GS_R_COLORCOMBINE, gs_combine(3, 8, 0, 1, 0)); gs_state(&g, GS_R_TEXFORMAT, gs_texfmt(10, 8, 8, 3)); for (uint32_t i = 0; i < 2000; i++) { uint16_t c = (uint16_t)(i * 29 + 1); gs_mem(&g, GS_TEXMEM, i * 1024, &c, 2); }
    for (int pass = 0; pass < 2; pass++) { for (uint32_t i = 0; i < 2000; i++) { gs_state(&g, GS_R_TEXADDR, i * 1024); float x = (float)(i % 64), y = (float)(i / 64); rect(x, y, x + 1, y + 1, ~0u, 1, 0, 0, 0); } grab(); for (int i = 0; i < 2000; i++) { uint16_t c = (uint16_t)(i * 29 + 1); float f[3] = { (c >> 11) / 31.0f, (c >> 5 & 63) / 63.0f, (c & 31) / 31.0f }; near4(i % 64, i / 64, f, 1); } }
}

static void t_lfb(unsigned fbo) {
    begin("LFB write"); gs_clear(&g, 0xff000040, 0xffff); uint16_t px3[3 * 2] = { 0xf800, 0x07e0, 0x001f, 0xffff, 0x0000, 0xf81f }; gs_cmd(&g, GS_LFB, 0, 3 + 4); gs_w(&g, 5 | 7 << 16); gs_w(&g, 3 | 2 << 16); gs_w(&g, 0); for (int j = 0; j < 2; j++) { gs_w(&g, px3[j * 3] | (uint32_t)px3[j * 3 + 1] << 16); gs_w(&g, px3[j * 3 + 2]); }
    grab(); static const uint32_t e[6] = { 0xff0000, 0x00ff00, 0x0000ff, 0xffffff, 0, 0xff00ff }; for (int i = 0; i < 6; i++) want(5 + i % 3, 7 + i / 3, e[i], 0); want(4, 7, 0x40, 0); want(8, 7, 0x40, 0); want(5, 9, 0x40, 0);
    begin("LFB write to the front, shown at once"); gs_clear(&g, 0xff000000, 0xffff); gs_swap(&g, 0); gs_cmd(&g, GS_LFB, 3, 4); gs_w(&g, 0); gs_w(&g, 1 | 1 << 16); gs_w(&g, 0); gs_w(&g, 0xffff); run(); render_read_front(px, &pw, &ph); want(0, 0, 0xffffff, 0); want(1, 0, 0, 0);
    begin("drawing to the front"); gs_clear(&g, 0xff0000ff, 0xffff); gs_swap(&g, 0); gs_clear(&g, 0xff00ff00, 0xffff); gs_cmd(&g, GS_TARGET, 0, 1); gs_w(&g, 1); rect(0, 0, 10, 10, 0xffff0000, 1, 0, 0, 0); run(); render_pause(); render_read_front(px, &pw, &ph); want(5, 5, 0xff0000, 0); want(20, 5, 0x0000ff, 0);
    gs_cmd(&g, GS_TARGET, 0, 1); gs_w(&g, 0); rect(20, 0, 30, 10, 0xffffffff, 1, 0, 0, 0); run(); render_read_front(px, &pw, &ph); want(25, 5, 0x0000ff, 0); grab(); want(5, 5, 0x00ff00, 0); want(25, 5, 0xffffff, 0);
    begin("output: right way up, 4:3, gamma"); gs_cmd(&g, GS_GAMMA, 0, 1); gs_w(&g, gs_f(2.0f)); gs_clear(&g, 0xff404040, 0xffff); rect(0, 0, 32, 24, 0xffff0000, 1, 0, 0, 0); grab();
    static uint8_t o[320 * 120 * 4]; (void)fbo; glBindFramebuffer(GL_FRAMEBUFFER, render_out_fbo()); glReadPixels(0, 0, 320, 120, GL_RGBA, GL_UNSIGNED_BYTE, o); // GL order: the first row is the bottom one
    #define O(x, y) (o + ((119 - (y)) * 320 + (x)) * 4)
    ok(O(100, 20)[0] == 255 && O(100, 20)[1] == 0, "top left is red"); ok(O(200, 20)[1] == 128, "gamma 2 takes 0x40 to 0x80"); ok(O(100, 100)[1] == 128, "bottom left is grey"); ok(O(40, 60)[1] == 0 && O(290, 60)[1] == 0, "black bars"); ok(O(82, 60)[1] || O(82, 30)[0], "picture starts at 80");
}

static void look(uint32_t v) { gs_cmd(&g, GS_LOOK, 0, 1); gs_w(&g, v); }
// GS_LOOK_SIZE: a 640x480 game drawn 1.25, 1.6 and 2 times as large, and a larger one left as it is
static void t_sizes(void) {
    static const struct { int size, w, h, pw, ph; } s[] = { { 1, 640, 480, 800, 600 }, { 2, 640, 480, 1024, 768 }, { 2, 800, 600, 1024, 768 }, { 1, 800, 600, 800, 600 }, { 1, 1024, 768, 1024, 768 }, { 1, 512, 384, 800, 600 }, { 3, 512, 384, 1024, 768 }, { 3, 640, 480, 640, 480 } };      // the last is drawn at 1280x960, too large to read whole
    for (unsigned i = 0; i < sizeof s / sizeof *s; i++) for (int after = 0; after < 3; after++) {          // nothing after it, bloom, and bloom with an output that has room for it
        float k = (float)s[i].pw / (float)s[i].w; static char nm[80]; snprintf(nm, sizeof nm, "%dx%d drawn with SIZE=%d, way %d", s[i].w, s[i].h, s[i].size, after); what = nm;
        #define P(v) (int)((v) * k)
        if (after == 2) render_out(s[i].pw, s[i].ph);
        g.n = 0; gs_hello(&g, s[i].w, s[i].h); look((uint32_t)(GS_LOOK_PUT(s[i].size, GS_LOOK_SIZE) | (after ? GS_LOOK_PUT(1, GS_LOOK_STYLE) : 0))); gs_clear(&g, 0xff000000, 0xffff);
        rect(100, 50, 200, 150, ~0u, 1, 0, 0, 0);
        gs_state(&g, GS_R_CLIPMIN, 300 | 200 << 16); gs_state(&g, GS_R_CLIPMAX, 400 | 300 << 16); rect(0, 0, (float)s[i].w, (float)s[i].h, ~0u, 1, 0, 0, 0);
        gs_state(&g, GS_R_CLIPMIN, 0); gs_state(&g, GS_R_CLIPMAX, (uint32_t)s[i].w | (uint32_t)s[i].h << 16);
        gs_cmd(&g, GS_COPY, 0, 3); gs_w(&g, 100 | 50 << 16); gs_w(&g, 100 | 100 << 16); gs_w(&g, 20 | 220 << 16); gs_cmd(&g, GS_COPY, 1, 3); gs_w(&g, 20 | 220 << 16); gs_w(&g, 100 | 100 << 16); gs_w(&g, 20 | 220 << 16);
        gs_cmd(&g, GS_LFB, 0, 3 + 32 * 64); gs_w(&g, 420 | 100u << 16); gs_w(&g, 64 | 64u << 16); gs_w(&g, 0); for (int q = 0; q < 32 * 64; q++) gs_w(&g, ~0u);
        grab(); int ww = after == 1 ? s[i].w : s[i].pw, hh = after == 1 ? s[i].h : s[i].ph; if (after == 1) k = 1;
        ok(pw == ww && ph == hh, "the picture has the wrong size"); if (pw != ww) continue;
        static const int in[][4] = { { 100, 50, 200, 150 }, { 300, 200, 400, 300 }, { 20, 220, 120, 320 }, { 420, 100, 484, 164 } };          // triangles, clipped triangles, a copy, a picture
        for (int q = 0; q < 4; q++) { int x0 = P(in[q][0]), y0 = P(in[q][1]), x1 = P(in[q][2]), y1 = P(in[q][3]), xm = (x0 + x1) / 2, ym = (y0 + y1) / 2;
            want(x0 + 2, ym, 0xffffff, 3); want(x1 - 3, ym, 0xffffff, 3); want(xm, y0 + 2, 0xffffff, 3); want(xm, y1 - 3, 0xffffff, 3); want(xm, ym, 0xffffff, 3);
            want(x0 - 3, ym, 0, 3); want(x1 + 2, ym, 0, 3); want(xm, y0 - 3, 0, 3); want(xm, y1 + 2, 0, 3); }
        int w = 640, h = 480, ex = s[i].size == 3 && s[i].w == 640 ? 1280 : s[i].pw; bool asks = render_wants(&w, &h); ok(asks && w == ex && h == ex * 3 / 4, "asks the display for the wrong size");
        look(0); render_feed(g.d, g.n); g.n = 0; w = 640; h = 480; asks = render_wants(&w, &h); ok(asks == (s[i].w > 640) && w == (s[i].w > 640 ? s[i].w : 640), "without SIZE the display should follow the game");
        render_out(320, 120);
    }
}
static void t_copy(void) {
    begin("copy inside the Pi"); gs_clear(&g, 0xff000000, 0xffff); rect(0, 0, 8, 8, 0xffff0000, 1, 0, 0, 0); rect(8, 8, 16, 16, 0xff00ff00, 1, 0, 0, 0);
    gs_cmd(&g, GS_COPY, 2, 3); gs_w(&g, 4 | 4 << 16); gs_w(&g, 12 | 12 << 16); gs_w(&g, 20 | 10 << 16);
    render_feed(g.d, g.n); g.n = 0; render_read_front(px, &pw, &ph);
    want(21, 11, 0xff0000, 0); want(25, 15, 0x00ff00, 0); want(25, 11, 0, 0); want(19, 11, 0, 0); want(32, 15, 0, 0);
    gs_clear(&g, 0xff0000ff, 0xffff); gs_cmd(&g, GS_COPY, 1, 3); gs_w(&g, 20 | 10 << 16); gs_w(&g, 8 | 8 << 16); gs_w(&g, 0); grab();
    want(1, 1, 0xff0000, 0); want(5, 5, 0x00ff00, 0); want(9, 9, 0x0000ff, 0);
}

// PACKED's GS_K_FROMW, byte by byte: every way 1/z, colour, the second 1/w and a corner in an old place can come, against the same triangles as TRIS.
static uint8_t fw_[4096]; static size_t fw_n; static void B(int n, uint32_t v) { while (n--) { fw_[fw_n++] = (uint8_t)v; v >>= 8; } }
static void fw_send(uint32_t flags) { while (fw_n & 3) fw_[fw_n++] = 0; gs_cmd(&g, GS_PACKED, (int)(GS_V_OOW | GS_K_FROMW | GS_K_STEPS | flags), (int)fw_n / 4); for (size_t i = 0; i < fw_n; i += 4) { uint32_t v; memcpy(&v, fw_ + i, 4); gs_w(&g, v); } fw_n = 0; }
static uint32_t step_of(float w) { return (gs_f(w) + 512) >> 10; }
static void t_from_w(void) {
    static const int at[6][2] = { { 0, 0 }, { W, 0 }, { 0, H }, { W, 0 }, { W, H }, { 0, H } }; uint32_t bad = rstats.bad;
    for (int kind = 0; kind < 6; kind++) for (int own = 0; own < 2; own++) for (int nearer = 0; nearer < 2; nearer++) {      // then a green square a little further than it should be is hidden, and one a little nearer is not
        static char nm[60]; snprintf(nm, sizeof nm, "1/z from 1/w, way %d, second 1/w %d", kind, own); begin(nm); gs_state(&g, GS_R_COLORCOMBINE, gs_combine(1, 0, 0, 0, 0));
        gs_state(&g, GS_R_DEPTH, gs_depth(1, 1, 1, 0)); gs_clear(&g, 0, 0xffff);
        float a = 60000, b = -40000, w = 0.5f, fw = own ? 0.25f : w;      // on the line: 40000, or 50000 with its own 1/w
        gs_cmd(&g, GS_DEPTHLINE, 0, 2); gs_w(&g, gs_f(a)); gs_w(&g, gs_f(b));
        for (int i = 0; i < 6; i++) {
            bool again = kind == 5 && i >= 3 && i != 4;                   // corners 1 and 2, once more, in another colour
            if (again) { B(1, 2); B(1, i == 3 ? 2 : 3); B(1, 1); B(1, 0x80); continue; }
            uint32_t c2 = 0, own2 = own && !i ? 3 : 0; if (own && i) own2 = 1;                      // a step of 0 from the last second 1/w
            c2 |= own2 << 6; int col = i ? 0 : kind == 1 ? 1 : kind == 2 ? 2 : 3; if (kind == 4 && i) c2 |= 4; if (kind == 3 || (kind == 4 && !i)) c2 |= 12; if (kind == 0 && !i) c2 |= 8;
            B(1, 3 << 4 | (i ? 0 : 3) << 2); B(1, c2 | (uint32_t)col); B(4, (uint32_t)GS_XY(at[i][0], at[i][1]));
            if (col == 1) B(1, 0x80); if (col == 2) B(3, 0x808080); if (col == 3) { if (kind == 0) B(2, 0xff80); else B(4, 0xff808080); }
            if (!i) B(3, step_of(w)); if (kind == 3 || (kind == 4 && !i)) B(4, gs_f(12345)); if (own2 == 3) B(3, step_of(fw)); if (own2 == 1) B(1, 0);
        }
        fw_send(GS_V_COLOR | GS_V_OOZ | (own ? GS_K_FOGW : 0));
        float z = kind == 3 || kind == 4 ? 12345 : a + b * fw;
        gs_cmd(&g, GS_TRIS, GS_V_COLOR | GS_V_OOW | GS_V_OOZ | GS_P_FAN, 16); for (int i = 0; i < 4; i++) { gs_w(&g, (uint32_t)GS_XY(i == 1 || i == 2 ? W / 2 : 0, i > 1 ? H : 0)); gs_w(&g, 0xff00ff00); gs_w(&g, gs_f(1)); gs_w(&g, gs_f(z + (nearer ? -4 : 4))); }
        grab(); ok(rstats.bad == bad, "it is understood"); for (int x = 2; x < W; x += 5) for (int y = 1; y < H; y += 5) want(x, y, nearer && x < W / 2 ? 0x00ff00 : 0x808080, 0);
    }
    begin("numbers that are none on the line"); gs_clear(&g, 0, 0xffff); gs_cmd(&g, GS_DEPTHLINE, 0, 2); gs_w(&g, 0x7f800000); gs_w(&g, 0x7fc00000); for (int i = 0; i < 3; i++) { B(1, 0x3c); B(1, 3); B(4, (uint32_t)GS_XY(at[i][0], at[i][1])); B(4, ~0u); B(3, 0x3fffff); } fw_send(GS_V_COLOR | GS_V_OOZ); grab(); ok(rstats.bad == bad, "allowed");
    begin("the new form damaged"); for (int n = 0; n < 4000; n++) { srand((unsigned)n); int k = 4 + rand() % 200; for (int i = 0; i < k; i++) B(1, rand() % 4 ? (uint32_t)rand() % 256 : 2u); fw_send((uint32_t)rand() & (GS_V_COLOR | GS_V_OOZ | GS_K_TWO | GS_K_FOGW)); if (n % 50 == 0) { gs_cmd(&g, GS_DEPTHLINE, 0, 2); gs_w(&g, (uint32_t)rand() * 3u); gs_w(&g, (uint32_t)rand() * 3u); } }
    grab(); ok(rstats.bad > bad, "some are refused"); while (glGetError()) { }
}

static uint32_t crc(void) { uint32_t h = 2166136261u; for (int i = 0; i < pw * ph * 4; i++) h = (h ^ px[i]) * 16777619u; return h; }
static void t_stream(void) {
    what = "stream split anywhere"; gs_t s = { 0 }; demo_setup(&s); for (int f = 0; f < 3; f++) demo_frame(&s, f * 40);
    render_reset(); render_feed(s.d, s.n); render_read_front(px, &pw, &ph); uint32_t a = crc();
    for (int n = 0; n < 6; n++) { srand((unsigned)n); render_reset(); for (size_t i = 0; i < s.n; ) { size_t k = 1 + (size_t)(rand() % (n ? 400 : 2)); if (k > s.n - i) k = s.n - i; uint32_t *c = malloc(k * 4); memcpy(c, s.d + i, k * 4); render_feed(c, k); free(c); i += k; } render_read_front(px, &pw, &ph); ok(crc() == a, "the picture differs"); }
    what = "reset part-way through a command"; render_feed(s.d, s.n / 2 + 3); render_reset(); render_feed(s.d, s.n); render_read_front(px, &pw, &ph); ok(crc() == a, "the picture differs");
    what = "damaged streams"; uint32_t bad = rstats.bad; for (int n = 0; n < 300; n++) { srand((unsigned)n + 100); gs_t c = { 0 }; gs_hello(&c, 640, 480); size_t len = 20000, at = (size_t)rand() % (s.n - len); uint32_t *d = gs_room(&c, len); memcpy(d, s.d + at, len * 4); for (int k = 0; k < 40; k++) d[(size_t)rand() % len] ^= 1u << (rand() % 32);
        for (int k = 0; k < 60; k++) { size_t q = (size_t)rand() % (len - 40); d[q] = (uint32_t)GS_HDR(rand() % 20 == 19 ? (rand() & 1 ? GS_INTRO : GS_SPEED) : rand() % 27, rand() & 255, rand() % 40); } render_reset(); render_feed(c.d, c.n); free(c.d); } ok(rstats.bad > bad, "some commands should be refused"); while (glGetError()) { }
    render_reset(); render_feed(s.d, s.n); render_read_front(px, &pw, &ph); what = "after damaged streams"; ok(crc() == a, "the picture differs"); free(s.d);
}

// ---------------------------------------------------------------- the player's settings (GS_LOOK)
static uint8_t was[1024 * 1024 * 4];
static void ramp(void) {                                 // every shade, and a hard edge
    gs_clear(&g, 0xff000000, 0xffff);
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { uint32_t c = 0xff000000u | (uint32_t)(x * 4) << 16 | (uint32_t)(y * 5) << 8 | (uint32_t)((x * 3 + y * 2) & 255); if (x > 40 && y > 30) c = x & 1 ? 0xffffffff : 0xff000000; rect((float)x, (float)y, (float)x + 1, (float)y + 1, c, 1, 0, 0, 0); }
}
// The Voodoo's sums, on whole numbers, as its specification has them.
static void voodoo(const uint8_t *c, int x, int y, bool dither, int *o) {
    static const int m[16] = { 0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5 }; int d = m[(y & 3) * 4 + (x & 3)];
    for (int i = 0; i < 3; i++) { int v = c[i]; o[i] = !dither ? v >> (i == 1 ? 2 : 3) : i == 1 ? ((v << 2) - (v >> 4) + (v >> 6) + d) >> 4 : ((v << 1) - (v >> 4) + (v >> 7) + d) >> 4; }
}
static void t_gamma(void) { uint8_t l[256]; begin("gamma"); gs_cmd(&g, GS_GAMMA, 0, 1); gs_w(&g, gs_f(1.5f)); gs_clear(&g, 0, 0xffff); grab(); render_light(l); ok(l[0] == 0 && l[255] == 255 && l[64] == 101, "pictures for the network are not as bright as on the monitor"); }
static void t_colour(void) {
    begin("the plain ramp"); ramp(); grab(); memcpy(was, px, sizeof was);
    for (int dither = 0; dither < 2; dither++) for (int out = 0; out < 3; out++) {
        static char nm[60]; snprintf(nm, sizeof nm, "16 bit, dither %d, output filter %d", dither, out); begin(nm);
        look((uint32_t)(GS_LOOK_PUT(1, GS_LOOK_16BIT) | GS_LOOK_PUT(dither, GS_LOOK_DITHER) | GS_LOOK_PUT(out, GS_LOOK_OUT))); ramp(); grab();
        for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
            static const int off[3][3][2] = { { { 0 } }, { { -1, 0 }, { 1, 0 }, { 2, 0 } }, { { 1, 0 }, { 0, 1 }, { 1, 1 } } };
            int c[3]; float f[3]; voodoo(was + (y * W + x) * 4, x, y, dither, c);
            for (int i = 0; i < 3; i++) {
                float full = i == 1 ? 63 : 31, sum = c[i]; int n = 1;
                for (int k = 0; k < 3 && out; k++) { int X = x + off[out][k][0], Y = y + off[out][k][1], q[3]; X = X < 0 ? 0 : X >= W ? W - 1 : X; Y = Y >= H ? H - 1 : Y; voodoo(was + (Y * W + X) * 4, X, Y, dither, q); if (abs(q[i] - c[i]) <= (i == 1 ? 2 : 1)) { sum += q[i]; n++; } }
                f[i] = sum / (float)n / full; }
            near4(x, y, f, 1.1f); }
    }
    begin("dithering keeps the brightness"); look((uint32_t)(GS_LOOK_PUT(1, GS_LOOK_16BIT) | GS_LOOK_PUT(1, GS_LOOK_DITHER)));
    gs_clear(&g, 0xff4a4a4a, 0xffff); grab(); { int sum = 0; for (int y = 0; y < 16; y++) for (int x = 0; x < 16; x++) sum += px[(y * W + x) * 4]; ok(abs(sum / 256 - 0x4a) <= 1, "the mean moved"); }
    begin("the game reads back its own picture, not the finished one"); static uint32_t got[2]; extern void keep_answer(const uint32_t *, uint32_t); render_answer = keep_answer; (void)got;
    look((uint32_t)(GS_LOOK_PUT(3, GS_LOOK_VIB) | GS_LOOK_PUT(1, GS_LOOK_DOUBLE))); gs_clear(&g, 0xff804020, 0xffff); gs_cmd(&g, GS_READ, 0, 2); gs_w(&g, 4 | 4 << 16); gs_w(&g, 2 | 1 << 16); run(); extern uint32_t kept_answer; ok(kept_answer == ((0x80u >> 3 << 11 | 0x40u >> 2 << 5 | 0x20u >> 3) * 0x10001u), "wrong pixels"); render_answer = NULL; grab();
}
uint32_t kept_answer; void keep_answer(const uint32_t *p, uint32_t n); void keep_answer(const uint32_t *p, uint32_t n) { kept_answer = n ? p[0] : 0; }

static void slope(float dy) { gs_cmd(&g, GS_TRIS, V_ALL | GS_P_FAN, 18); vert(0, 20, ~0u, 1, 0, 0, 0); vert(W, 20 + dy, ~0u, 1, 0, 0, 0); vert(0, 60, ~0u, 1, 0, 0, 0); gs_cmd(&g, GS_TRIS, V_ALL | GS_P_FAN, 18); vert(W, 20 + dy, ~0u, 1, 0, 0, 0); vert(W, 60, ~0u, 1, 0, 0, 0); vert(0, 60, ~0u, 1, 0, 0, 0); }
static int shades(void) { bool seen[256] = { 0 }; int n = 0; for (int i = 0; i < W * H; i++) if (!seen[px[i * 4]]) { seen[px[i * 4]] = true; n++; } return n; }
static void t_edges(int aa, bool twice, const char *name) {
    uint32_t l = (uint32_t)(GS_LOOK_PUT(aa, GS_LOOK_AA) | GS_LOOK_PUT(twice, GS_LOOK_DOUBLE)); static char nm[80];
    snprintf(nm, sizeof nm, "%s: a slope", name); begin(nm); look(l); gs_clear(&g, 0xff000000, 0xffff); slope(8); grab();
    ok(shades() >= (twice ? 3 : 4), "the edge has no shades in between");
    // How much of each column is covered must follow the line. Without smoothing it is off by up to half a pixel.
    float worst = 0; for (int x = 1; x < W - 1; x++) { float cover = 0; for (int y = 0; y < H; y++) cover += px[(y * W + x) * 4] / 255.0f; float e = fabsf(cover - (H - 20 - (x + 0.5f) * 8 / W)); if (e > worst) worst = e; }
    ok(worst < (aa == 1 ? 0.65f : 0.3f), "the edge is in the wrong place");
    for (int x = 0; x < W; x++) { want(x, 15, 0, 0); want(x, 32, 0xffffff, 0); }
}
static void t_cutout(int force) {
    static uint16_t t[64 * 64]; for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) t[y * 64 + x] = (uint16_t)(x + y / 4 < 40 ? 0xf0f0 : 0x00f0);
    begin(force == 1 ? "smooth cut-outs" : "smooth cut-outs, the other way"); look((uint32_t)GS_LOOK_PUT(2, GS_LOOK_AA)); gs_mem(&g, GS_TEXMEM, 0x8000, t, sizeof t); gs_state(&g, GS_R_TEXADDR, 0x8000); gs_state(&g, GS_R_TEXFORMAT, gs_texfmt(12, 2, 2, 3)); gs_state(&g, GS_R_TEXMODE, 3);
    gs_state(&g, GS_R_COLORCOMBINE, gs_combine(3, 8, 0, 1, 0)); gs_state(&g, GS_R_ALPHACOMBINE, gs_combine(3, 8, 0, 1, 0)); gs_state(&g, GS_R_ALPHATEST, 4 | 127 << 8); gs_clear(&g, 0xff000000, 0xffff); rect(0, 0, W, H, ~0u, 1, 0, 200, 200); grab();
    want(5, 20, 0x00ff00, 0); want(60, 20, 0, 0); ok(shades() >= 1, ""); int part = 0; for (int i = 0; i < W * H; i++) part += px[i * 4 + 1] > 20 && px[i * 4 + 1] < 235; ok(part > 10, "the edge of the cut-out is not smooth");
    begin("a cut-out that is also see-through is left alone"); look((uint32_t)GS_LOOK_PUT(2, GS_LOOK_AA)); gs_state(&g, GS_R_ALPHATEST, 4 | 1 << 8); gs_state(&g, GS_R_BLEND, gs_blend(1, 5, 4, 0)); gs_clear(&g, 0xff000000, 0xffff); full(0x80ffffff); grab(); want(9, 9, 0x808080, 1);
}
static void t_effects(void) {
    begin("a frame with nothing asked for"); look(0); ramp(); grab(); begin("no difference"); ramp(); grab(); memcpy(was, px, sizeof was); begin("look 0 changes nothing"); look(0); ramp(); grab(); ok(!memcmp(was, px, W * H * 4), "pixels differ");
    begin("motion blur"); look((uint32_t)GS_LOOK_PUT(3, GS_LOOK_BLUR)); gs_clear(&g, 0xffffffff, 0xffff); grab(); want(9, 9, 0xffffff, 0); gs_clear(&g, 0xff000000, 0xffff); grab(); want(9, 9, 0xb8b8b8, 1.6f); gs_clear(&g, 0xff000000, 0xffff); grab(); want(9, 9, 0x848484, 2.6f); for (int i = 0; i < 30; i++) { gs_clear(&g, 0xff000000, 0xffff); grab(); } ok(px[0] <= 2, "the trail never ends");
    begin("a new session has no trail"); look((uint32_t)GS_LOOK_PUT(3, GS_LOOK_BLUR)); gs_clear(&g, 0xff102030, 0xffff); grab(); want(9, 9, 0x102030, 0);
    begin("vibrance leaves greys alone"); look((uint32_t)GS_LOOK_PUT(3, GS_LOOK_VIB)); gs_clear(&g, 0xff777777, 0xffff); rect(0, 0, 20, 20, 0xffa06060, 1, 0, 0, 0); grab(); want(40, 9, 0x777777, 1); ok(px[(9 * W + 9) * 4] > 0xa8 && px[(9 * W + 9) * 4 + 1] < 0x5a, "colours are not stronger");
    begin("bloom"); look((uint32_t)GS_LOOK_PUT(3, GS_LOOK_BLOOM)); gs_clear(&g, 0xff202020, 0xffff); rect(20, 20, 28, 28, 0xffffffff, 1, 0, 0, 0); grab(); ok(px[(24 * W + 30) * 4] > 0x28, "no glow beside the light"); want(60, 4, 0x202020, 3); want(24, 24, 0xffffff, 0);
    begin("bloom leaves a dull picture alone"); look((uint32_t)GS_LOOK_PUT(3, GS_LOOK_BLOOM)); gs_clear(&g, 0xff8a94b8, 0xffff); grab(); want(20, 20, 0x8a94b8, 1);
    for (int m = 1; m <= 2; m++) { begin(m == 2 ? "depth of field, w" : "depth of field, z"); g.n = 0; gs_hello(&g, 640, 480); look((uint32_t)GS_LOOK_PUT(3, GS_LOOK_DOF)); gs_state(&g, GS_R_DEPTH, gs_depth(m, m == 2 ? 1 : 4, 1, 0)); gs_clear(&g, 0, m == 2 ? 0xffff : 0);
        for (int x = 0; x < 640; x += 4) { rect((float)x, 0, x + 4.0f, 100, x & 4 ? ~0u : 0xff000000, 1 / 512.0f, 65535 / 512.0f, 0, 0); rect((float)x, 100, x + 4.0f, 480, x & 4 ? ~0u : 0xff000000, 1 / 4.0f, 65535 / 4.0f, 0, 0); } grab();
        want(321, 300, 0, 1); want(325, 300, 0xffffff, 1); ok(abs(px[(30 * 640 + 321) * 4] - px[(30 * 640 + 325) * 4]) < 120, "what is far away is still sharp"); }
    static const struct { int style; uint32_t want; } st[] = { { 1, 0x5f5f5f }, { 2, 0x185f21 }, { 3, 0x5f420e } };
    for (int i = 0; i < 3; i++) { begin("picture styles"); look((uint32_t)GS_LOOK_PUT(st[i].style, GS_LOOK_STYLE)); gs_clear(&g, 0xff804a80, 0xffff); grab(); want(9, 9, st[i].want, 1.6f); }
    begin("cel shading"); look((uint32_t)GS_LOOK_PUT(4, GS_LOOK_STYLE)); gs_clear(&g, 0xff000000, 0xffff); for (int x = 0; x < W; x++) { uint32_t v = (uint32_t)x * 4; rect((float)x, 0, x + 1.0f, H, 0xff000000 | v * 0x10101, 1, 0, 0, 0); } rect(20, 20, 40, 30, ~0u, 1, 0, 0, 0); grab();
    { int n = 1; for (int x = 1; x < W; x++) n += px[(5 * W + x) * 4] != px[(5 * W + x - 1) * 4]; ok(n >= 3 && n <= 6, "a smooth ramp should become a few bands"); } want(20, 25, 0, 2); ok(px[(25 * W + 30) * 4] > 230, "the middle of the white square is not white");
    begin("texture filters"); static uint16_t t[2 * 64 * 64]; for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) t[y * 64 + x] = (x ^ y) & 1 ? 0xffff : 0; for (int f = 0; f < 4; f++) {
        g.n = 0; gs_hello(&g, W, H); look((uint32_t)GS_LOOK_PUT(f, GS_LOOK_FILTER)); gs_mem(&g, GS_TEXMEM, 0x10000, t, 64 * 64 * 2); gs_state(&g, GS_R_TEXADDR, 0x10000); gs_state(&g, GS_R_TEXFORMAT, gs_texfmt(10, 2, 2, 3)); gs_state(&g, GS_R_TEXMODE, f == 1 ? 3 : 0); gs_state(&g, GS_R_COLORCOMBINE, gs_combine(3, 8, 0, 1, 0));
        rect(0, 0, W, H, ~0u, 1, 0, 9.3f, 7.1f); grab(); int mid = 0; for (int i = 0; i < W * H; i++) mid += px[i * 4] > 40 && px[i * 4] < 215; ok(f < 2 ? !mid : mid > 500, f < 2 ? "blended, but should be sharp" : "sharp, but should be blended"); }
    begin("statistics"); static uint8_t o[320 * 120 * 4]; look((uint32_t)GS_LOOK_PUT(2, GS_LOOK_STATS)); gs_clear(&g, 0xff0000ff, 0xffff); grab(); glReadPixels(0, 0, 320, 120, GL_RGBA, GL_UNSIGNED_BYTE, o); { glBindFramebuffer(GL_FRAMEBUFFER, render_out_fbo()); glReadPixels(0, 0, 320, 120, GL_RGBA, GL_UNSIGNED_BYTE, o); int green = 0, black = 0; for (int i = 0; i < 320 * 120; i++) { green += o[i * 4 + 1] == 255 && o[i * 4] == 0x55; black += !o[i * 4] && !o[i * 4 + 2]; } ok(green > 60 && black > 3000, "no figures in the corner"); } want(9, 9, 0x0000ff, 0);
    { lab_t was = lab; enum { OW = 320, OH = 120 }; static uint8_t whole[OW * OH * 4];
        #define OUTPUT() (glBindFramebuffer(GL_FRAMEBUFFER, render_out_fbo()), glReadPixels(0, 0, OW, OH, GL_RGBA, GL_UNSIGNED_BYTE, whole))
        #define IS(x, y, r, gg, b) (abs(whole[((y) * OW + (x)) * 4] - (r)) < 12 && abs(whole[((y) * OW + (x)) * 4 + 1] - (gg)) < 12 && abs(whole[((y) * OW + (x)) * 4 + 2] - (b)) < 12)
        ok(post_show(0) == 0 && post_show(GS_LOOK_PUT(1, GS_LOOK_STATS)) == SHOW_FPS && post_show(GS_LOOK_PUT(2, GS_LOOK_STATS)) == SHOW_ALL, "the game's own setting is not followed");
        lab.show = 0; ok(post_show(GS_LOOK_PUT(2, GS_LOOK_STATS)) == 0, "the page cannot turn the figures off"); lab.show = SHOW_TEMP | SHOW_CPU; ok(post_show(0) == (SHOW_TEMP | SHOW_CPU), "the page cannot choose the figures");
        int sizes[2]; for (int i = 0; i < 2; i++) { int w, h; post_stats(i ? SHOW_ALL : SHOW_CPU, 0, 0, 0, &w, &h); sizes[i] = h; ok(w <= POST_STATS_W && h <= POST_STATS_H, "larger than the texture"); } ok(sizes[0] == 13 && sizes[1] == 63, "not one line for each figure");
        what = "badge"; lab.show = 0;
        for (int better = 0; better < 2; better++) for (int at = 0; at < 3; at++) {
            lab.badge = at; begin("badge"); look(better ? (uint32_t)GS_LOOK_PUT(1, GS_LOOK_BLOOM) : (uint32_t)(GS_LOOK_PUT(1, GS_LOOK_16BIT) | GS_LOOK_PUT(1, GS_LOOK_DITHER))); gs_clear(&g, 0xff0000ff, 0xffff); grab(); OUTPUT();
            int gold = 0, grey = 0, low = 0; for (int y = 0; y < OH; y++) for (int x = 0; x < OW; x++) { int a = IS(x, y, 0xe0, 0xb0, 0x4a), b = IS(x, y, 0x55, 0x58, 0x5b); gold += a; grey += b; low += (a || b) && y < OH / 2; }
            ok(at ? better ? gold > 300 && !grey : grey > 300 && !gold : !gold && !grey, better ? "ON is not shown, or not only where asked" : "OFF is not shown, or not only where asked"); if (at) ok(at == 1 ? low == gold + grey : !low, "in the wrong corner");
        }
        lab = was; }
    { char on[20][25]; what = "list of effects"; lab_t was = lab; memset(&lab, 0, sizeof lab); ok(post_effects(0, on) == 0, "something listed with all off");
        uint32_t l = GS_LOOK_PUT(2, GS_LOOK_AA) | GS_LOOK_PUT(3, GS_LOOK_DOF); lab.bump = 2; lab.ao = 3; int n = post_effects(l, on);
        ok(n == 3 && !strcmp(on[0], "4X MULTISAMPLE") && !strcmp(on[1], "DEPTH OF FIELD HIGH") && !strcmp(on[2], "BUMP MAPPING MEDIUM"), "the wrong three");      // no ambient occlusion with multisampling
        lab.detail = lab.ao = lab.bump = 2; lab.between = 1; lab.enlarge = 4; ok(post_effects((0xffffffffu & ~GS_LOOK_PUT(7, GS_LOOK_AA) & ~GS_LOOK_PUT(7, GS_LOOK_STYLE) & ~GS_LOOK_PUT(3, GS_LOOK_OUT)) | GS_LOOK_PUT(1, GS_LOOK_AA) | GS_LOOK_PUT(4, GS_LOOK_STYLE) | GS_LOOK_PUT(2, GS_LOOK_OUT), on) == 16, "not all sixteen");
        for (int i = 0; i < 16; i++) ok(strlen(on[i]) <= 24 && strspn(on[i], "0123456789ABCDEFGHIKLMNOPRSTUWVXY./%- ") == strlen(on[i]), "a letter without a picture, or too long"); lab = was; }
}
static void t_16bit(void) {                              // every value, against whole-number sums
    begin("16-bit colours"); look((uint32_t)GS_LOOK_PUT(1, GS_LOOK_16BIT));
    for (int from = 0; from < 256; from += W) { gs_clear(&g, 0xff000000, 0xffff); for (int x = 0; x < W; x++) rect((float)x, 0, x + 1.0f, H, 0xff000000 | (uint32_t)(from + x) * 0x10101, 1, 0, 0, 0); grab();
        for (int x = 0; x < W; x++) { int v = from + x; float f[3] = { (v >> 3) / 31.0f, (v >> 2) / 63.0f, (v >> 3) / 31.0f }; near4(x, 9, f, 1.0f); } }
}
// The experiments. They need to know how fast values change across the screen, which the Pi's driver has only in desktop OpenGL.
static void wall(int bump, int detail, int fog) {
    static uint16_t t[2 * 64 * 64], l[64 * 64]; uint32_t n = 0; lab.bump = bump; lab.detail = detail;
    for (int size = 64; size; size >>= 1) for (int i = 0; i < size * size; i++) { int k = size < 8 ? 15 : 9 + (i * 7 + i / size * 5) % 13; t[n++] = (uint16_t)(k << 11 | k << 6 | k); }
    for (int i = 0; i < 64 * 64; i++) { int k = 8 + i % 64 / 4; l[i] = (uint16_t)(k << 11 | k << 6 | k); }
    begin(bump && detail ? "bump mapping with detail textures" : bump ? "bump mapping" : "detail textures"); gs_clear(&g, 0xff000000, 0xffff); gs_mem(&g, GS_TEXMEM, 0x1000, l, sizeof l); gs_mem(&g, GS_TEXMEM, 0x8000, t, (n * 2 + 3) & ~3u);
    gs_state(&g, GS_R_TEXADDR, 0x1000); gs_state(&g, GS_R_TEXFORMAT, gs_texfmt(10, 2, 2, 3)); gs_state(&g, GS_R_TEXMODE, 3); gs_state(&g, GS_R_TEXADDR1, 0x8000); gs_state(&g, GS_R_TEXFORMAT1, gs_texfmt(10, 8, 2, 3)); gs_state(&g, GS_R_TEXMODE1, 3 | 1 << 4);
    gs_state(&g, GS_R_TEXCOMBINE, 3 | 1 << 8 | 1 << 16); gs_state(&g, GS_R_TEXCOMBINE1, 1 | 1 << 16); gs_state(&g, GS_R_COLORCOMBINE, gs_combine(3, 8, 0, 1, 0));
    if (fog) { static const uint32_t none[16]; gs_state(&g, GS_R_FOGMODE, 2); gs_cmd(&g, GS_FOGTABLE, 0, 16); memcpy(gs_room(&g, 16), none, 64); }
    gs_cmd(&g, GS_TRIS2, GS_V_OOW | GS_V_STF | GS_P_FAN, 24); static const float c[4][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
    for (int i = 0; i < 4; i++) { gs_w(&g, (uint32_t)GS_XY(c[i][0] * W, c[i][1] * H)); gs_w(&g, gs_f(1)); gs_w(&g, gs_f(c[i][0] * 256)); gs_w(&g, gs_f(c[i][1] * 256)); gs_w(&g, gs_f(c[i][0] * 40)); gs_w(&g, gs_f(c[i][1] * 30)); }
    grab(); lab.bump = lab.detail = 0;
}
static void t_lab(void) {
    static uint8_t off[W * H * 4]; wall(0, 0, 0); memcpy(off, px, sizeof off); ok(shades() > 8, "no wall to work on");
    for (int k = 0; k < 4; k++) { wall(k == 1 ? 0 : 3, k ? 3 : 0, k == 3);       /* bumps, detail, both, both in fog that hides nothing */ long a = 0, b = 0; int changed = 0; for (int i = 0; i < W * H; i++) { a += off[i * 4 + 1]; b += px[i * 4 + 1]; changed += abs(off[i * 4 + 1] - px[i * 4 + 1]) > 3; }
        if (k != 1) { double toward = 0; for (int y = 0; y < H; y++) for (int x = 0; x < W - 6; x++) { int o = (y * W + x) * 4 + 1; toward += (px[o] - off[o]) * (off[o] - off[o + 24]); } ok(toward > 0, "the bumps face away from the light"); }   // it is on the right, and a texel is 6 pixels
        ok(changed > W * H / 8, "changes nothing"); ok(b > a * 0.7 && b < a * 1.3, "the wall as a whole became lighter or darker"); }
    for (int on = 0; on < 2; on++) {                     // a slab just in front of a wall
        lab.ao = on ? 3 : 0; begin(on ? "ambient occlusion" : "no ambient occlusion"); gs_state(&g, GS_R_DEPTH, gs_depth(2, 1, 1, 0)); gs_clear(&g, 0xff000000, 0xffff);
        for (int i = 0; i < 10; i++) { gs_state(&g, GS_R_CONSTCOLOR, (uint32_t)i); rect(0, 0, W, H, 0xffc0c0c0, 1 / (10.0f - 0.001f * (float)i), 0, 0, 0); } rect(0, 0, 32, H, 0xffc0c0c0, 1 / 9.2f, 0, 0, 0); grab();
        if (on) ok(px[(24 * W + 34) * 4] < 0xb4, "no shade beside the slab"); else want(34, 24, 0xc0c0c0, 0);
        ok(px[(24 * W + 58) * 4] > 0xb8, "shade far from the slab"); ok(px[(24 * W + 12) * 4] > 0xb8, "shade on the slab"); }
    lab.ao = 0; begin("after the experiments"); gs_clear(&g, 0xff123456, 0xffff); grab(); want(9, 9, 0x123456, 0); ok(glGetError() == GL_NO_ERROR, "an error was raised");
}
// Night in GTA: a street that moves under a car that points down the screen, perhaps a roof in its light, and a line of text. A parked car moves with the street.
enum { A_CAR, A_BUS, A_BIKE, PARKED };
static void night(const char *game, bool on, bool roof, bool turned, int kind) {
    static uint16_t t[128 * 128]; int size = kind == A_BUS ? 128 : 64, x0 = kind == A_BIKE ? 28 : kind == A_BUS ? 44 : 12, tall = kind == A_BIKE ? 40 : size; uint32_t name[4] = { 0 }; memcpy(name, game, strlen(game)); lab.night = on; what = "night"; g.n = 0; gs_hello(&g, 256, 192);
    gs_cmd(&g, GS_NAME, 0, 4); for (int i = 0; i < 4; i++) gs_w(&g, name[i]);
    for (int i = 0; i < size * size; i++) t[i] = i % size >= x0 && i % size < size - x0 && i / size < tall ? 0xc210 : 0;
    gs_mem(&g, GS_TEXMEM, 0x2000, t, (uint32_t)(size * size * 2)); gs_state(&g, GS_R_TEXADDR, 0x2000); gs_state(&g, GS_R_TEXFORMAT, size == 128 ? gs_texfmt(11, 1, 1, 3) : gs_texfmt(11, 2, 2, 3));
    for (int k = 0; k < 20; k++) {                      // the second frame knows where the street is, some more that the car drives, and lamps take some to fade in
        float down = (float)(k - 19) * 2, with = kind == PARKED ? down : 0;
        gs_clear(&g, 0, 0xffff); gs_state(&g, GS_R_COLORCOMBINE, 1); gs_state(&g, GS_R_ALPHATEST, 7); rect(0, 0, 256, 192, 0xff808080, 1 / 320.0f, 0, 0, 0);
        for (int i = 0; i < 6 * 8; i++) { float x = (float)(i % 8 * 32), y = (float)(i / 8 * 32) + down; rect(x, y, x + 32, y + 32, 0xff808080, 1 / 320.0f, 0, 0, 0); }
        if (roof) { gs_state(&g, GS_R_CONSTCOLOR, 1); rect(40, 110, 120, 125, 0xff808080, 1 / 192.0f, 0, 0, 0); }
        gs_state(&g, GS_R_COLORCOMBINE, gs_combine(3, 8, 0, 1, 0)); gs_state(&g, GS_R_ALPHACOMBINE, gs_combine(3, 8, 0, 1, 0)); gs_state(&g, GS_R_ALPHATEST, 4 | 128 << 8);
        if (turned) { gs_cmd(&g, GS_TRIS, V_ALL | GS_P_FAN, 24); vert(48, 84, ~0u, 1, 0, 256, 0); vert(48, 20, ~0u, 1, 0, 0, 0); vert(112, 20, ~0u, 1, 0, 0, 256); vert(112, 84, ~0u, 1, 0, 256, 256); } else rect(80 - (float)size / 2, 84 - (float)size + with, 80 + (float)size / 2, 84 + with, ~0u, 1, 0, 256, 256);
        gs_cmd(&g, GS_LFB, 0, 4); gs_w(&g, 250); gs_w(&g, 2 | 1 << 16); gs_w(&g, 0); gs_w(&g, 0xffffffff); grab();
    }
    lab.night = 0;
}
#define AT(x, y) px[((y) * pw + (x)) * 4 + 1]
static void t_night(void) {
    static uint8_t day[256 * 192 * 4]; night("DEMOFX.EXE", false, true, false, A_CAR); memcpy(day, px, sizeof day); ok(pw == 256 && AT(80, 150) == 0x80, "the day is wrong");
    night("QGLIDE.EXE", true, true, false, A_CAR); ok(!memcmp(day, px, sizeof day), "it is night in another game");
    night("DEMOFX.EXE", true, false, false, A_CAR); int lit = AT(80, 150), dark = AT(210, 100); ok(dark > 10 && dark < 0x48, "the street is not dark"); ok(lit > dark + 40, "no light in front of the car"); ok(AT(20, 40) < dark + 10, "light beside the car");
    ok(AT(250, 0) == 255 && AT(251, 0) == 255, "the text is not as it was"); ok(px[(14 * 256 + 80) * 4] > px[(14 * 256 + 80) * 4 + 1] + 15, "no red light behind the car");
    night("DEMOFX.EXE", true, true, false, A_CAR); ok(AT(80, 117) < dark + 12, "light on a roof"); ok(AT(80, 160) < lit - 25, "a building casts no shadow");
    night("DEMOFX.EXE", true, false, true, A_CAR); ok(AT(170, 52) > dark + 40 && AT(80, 150) < dark + 10, "the light does not turn with the car");
    night("DEMOFX.EXE", true, false, false, PARKED); ok(AT(80, 150) < dark + 10 && AT(80, 14) < dark + 10, "a parked car has its lamps on");
    night("DEMOFX.EXE", true, false, false, A_BUS); ok(AT(80, 150) > dark + 40, "a bus has no lamps");
    night("DEMOFX.EXE", true, false, false, A_BIKE); ok(AT(80, 126) > dark + 30, "a motorbike has no lamp"); ok(AT(80, 126) < lit, "a motorbike's one lamp is as bright as a car's two");
    ok(glGetError() == GL_NO_ERROR, "an error was raised"); night("DEMOFX.EXE", false, true, false, A_CAR); ok(!memcmp(day, px, sizeof day), "it does not get light again");
}
// Tomb Raider: a striped wall, Lara's shadow on the floor in front of it, turned a quarter to the left or not, and a line of text
static int slab;                                        // 1: a thing in the beam, in front of the wall. 2: the same, but its texture is one big hole
static int shots;                                       // so many patches of a gun's fire in front of her, in the last frames
static void torch(const char *game, int on, int bump, bool shadow, bool left, bool picture) {
    static uint16_t t[64 * 64]; uint32_t name[4] = { 0 }; memcpy(name, game, strlen(game)); lab.torch = on; lab.bump = bump; what = "torch"; g.n = 0; gs_hello(&g, 256, 192);
    gs_cmd(&g, GS_NAME, 0, 4); for (int i = 0; i < 4; i++) gs_w(&g, name[i]);
    for (int i = 0; i < 64 * 64; i++) t[i] = i % 8 < 4 ? 0xa108 : 0xb18c;
    gs_mem(&g, GS_TEXMEM, 0x2000, t, sizeof t); gs_state(&g, GS_R_TEXADDR, 0x2000); gs_state(&g, GS_R_TEXFORMAT, gs_texfmt(11, 2, 2, 3)); gs_state(&g, GS_R_ALPHATEST, 7);
    static const float eight[8][2] = { { -50, 100 }, { 50, 100 }, { 100, 50 }, { 100, -50 }, { 50, -100 }, { -50, -100 }, { -100, -50 }, { -100, 50 } };
    for (int k = 0; k < 20; k++) {                      // it fades in
        gs_clear(&g, 0, 0xffff); gs_state(&g, GS_R_BLEND, 0x0404); gs_state(&g, GS_R_COLORCOMBINE, gs_combine(3, 1, 0, 1, 0)); gs_state(&g, GS_R_DEPTH, 0x12); if (picture) rect(0, 0, 256, 192, ~0u, 1, 0, 256, 256);
        gs_state(&g, GS_R_DEPTH, 0x112); gs_state(&g, GS_R_CONSTCOLOR, (uint32_t)k); rect(0, 0, 256, 192, 0xff808080, 1 / 3000.0f, 0, 256, 256);
        if (slab) { static uint16_t hole[64 * 64]; for (int i = 0; i < 64 * 64; i++) hole[i] = 0xfc1f; if (!k) gs_mem(&g, GS_TEXMEM, 0x6000, hole, sizeof hole);
            gs_state(&g, GS_R_CHROMA, 1 << 24 | 0xff00ff); if (slab == 2) gs_state(&g, GS_R_TEXADDR, 0x6000);       // the key is on for everything, as in Tomb Raider
            float s = 256 * 381 / 640.0f / 2500; rect(128 - 250 * s, 96 + 60 * s, 128 + 150 * s, 96 + 160 * s, 0xff808080, 1 / 2500.0f, 0, 256, 256); gs_state(&g, GS_R_TEXADDR, 0x2000); }
        if (shadow) { gs_state(&g, GS_R_BLEND, 0x0451); gs_state(&g, GS_R_COLORCOMBINE, 0); gs_cmd(&g, GS_TRIS, GS_V_OOW | GS_P_FAN, 16);
            for (int i = 0; i < 8; i++) { float x = left ? -eight[i][1] : eight[i][0], z = 2000 + (left ? eight[i][0] : eight[i][1]), s = 256 * 381 / 640.0f / z; gs_w(&g, (uint32_t)GS_XY(128 + x * s, 96 + 500 * s)); gs_w(&g, gs_f(1 / z)); } }
        gs_state(&g, GS_R_BLEND, 0x0404);
        for (int i = 0; i < shots && k > 16; i++) rect(118 + 12 * (float)i, 94, 124 + 12 * (float)i, 98, 0xff606060, 1 / 1900.0f, 0, 32, 32);
        gs_state(&g, GS_R_COLORCOMBINE, 1); rect(2, 2, 6, 6, 0xffc0c0c0, 1, 0, 0, 0); grab();
    }
    lab.torch = lab.bump = 0;
}
static int most(int x) { int m = 0; for (int i = x; i < x + 16; i++) if (AT(i, 96) > m) m = AT(i, 96); return m; }
static void t_torch(void) {
    static uint8_t plain[256 * 192 * 4], lit[256 * 192 * 4]; torch("TOMB.EXE", false, 0, true, false, false); memcpy(plain, px, sizeof plain); int was = most(120);
    torch("QGLIDE.EXE", true, 0, true, false, false); ok(!memcmp(plain, px, sizeof plain), "a torch in another game");
    torch("TOMB.EXE", true, 0, true, false, false); memcpy(lit, px, sizeof lit); ok(most(120) > was + 15, "no light in front of her"); ok(most(120) > most(4) + 15 && most(120) > most(236) + 15, "the light is not a beam"); ok(AT(3, 3) == 0xc0, "the text is lit");
    torch("TOMB.EXE", true, 0, true, true, false); ok(most(4) > most(236) + 5 && most(236) < was, "the light does not turn with her");
    torch("TOMB.EXE", true, 2, true, false, false); ok(memcmp(lit, px, sizeof lit), "no bumps in the torch's light"); ok(AT(3, 3) == 0xc0, "the text has bumps");
    for (int i = 0; i < 2; i++) {                       // drawn in a larger picture, the light stays where it is
        render_default_look = i ? (uint32_t)GS_LOOK_PUT(3, GS_LOOK_AA) : (uint32_t)GS_LOOK_PUT(1, GS_LOOK_DOUBLE); torch("TOMB.EXE", true, 0, true, false, false); int off = 0, s = pw / 256;
        for (int y = 40; y < 152; y += 8) for (int x = 8; x < 248; x += 8) { int a = 0, b = 0; for (int k = 0; k < 8; k++) { a += AT((x + k) * s, y * s); b += lit[(y * 256 + x + k) * 4 + 1]; } off += abs(a - b) > 80; }
        ok(!off, i ? "the light is elsewhere with the T-buffer" : "the light is elsewhere at 2x"); render_default_look = 0; }
    torch("TOMB.EXE", true, 0, false, false, false); ok(!memcmp(plain, px, 40 * 256 * 4), "a torch without Lara"); torch("TOMB.EXE", true, 0, true, false, true); ok(!memcmp(plain, px, 40 * 256 * 4), "a torch in a menu");
    torch("TOMB.EXE", 2, 0, true, false, false); int open_ = most(120), side = most(180); memcpy(lit, px, sizeof lit); ok(open_ > was + 15, "with shadows on, no light"); ok(AT(3, 3) == 0xc0, "with shadows on, the text is lit");
    slab = 1; torch("TOMB.EXE", 2, 0, true, false, false); ok(most(120) < open_ - 15, "the slab casts no shadow"); ok(abs(most(180) - side) < 4, "shadow beside the slab's");
    torch("TOMB.EXE", 1, 0, true, false, false); ok(most(120) > was + 15, "a shadow when they are off");
    slab = 2; torch("TOMB.EXE", 2, 0, true, false, false); ok(!memcmp(lit, px, sizeof lit), "a hole casts a shadow"); slab = 0;
    for (int i = 1; i < 3; i++) {                       // her guns light the wall beside the beam too
        torch("TOMB.EXE", i, 0, true, false, false); int far_ = most(60); shots = 2; torch("TOMB.EXE", i, 0, true, false, false); ok(most(60) > far_ + 6, "her guns give no light"); ok(AT(3, 3) == 0xc0, "her guns light the text");
        ok(px[(96 * 256 + 60) * 4] > px[(96 * 256 + 60) * 4 + 2] + 4, "the light of her guns is not warm"); ok(most(60) < far_ + 60, "the light of her guns is too strong");
        shots = 1; torch("TOMB.EXE", i, 0, true, false, false); ok(abs(most(60) - far_) < 3, "one grey patch is taken for a gun");
        shots = 2; torch("TOMB.EXE", i, 0, false, false, false); ok(!memcmp(plain, px, 40 * 256 * 4), "guns without Lara"); torch("TOMB.EXE", i, 0, true, false, true); ok(!memcmp(plain, px, 40 * 256 * 4), "guns in a menu");
        torch("TOMB.EXE", 0, 0, true, false, false); ok(!memcmp(plain, px, 40 * 256 * 4), "guns light things with the torch off"); shots = 0; }
    int more[2]; for (int i = 0; i < 2; i++) { slab = i; torch("TOMB.EXE", 2, 0, true, false, false); int dim = AT(108, 104); shots = 2; torch("TOMB.EXE", 2, 0, true, false, false); more[i] = AT(108, 104) - dim; shots = 0; }
    slab = 0; ok(more[0] > 6, "no light from her guns behind the slab"); ok(more[1] < more[0] / 2, "the slab casts no shadow in the light of her guns");
    torch("TOMB.EXE", 2, 0, false, false, false); ok(!memcmp(plain, px, 40 * 256 * 4), "shadows without Lara"); ok(rstats.bad == 0, "a good command was refused");
    ok(glGetError() == GL_NO_ERROR, "an error was raised");
}
// Shapes that the Pi remembers must look exactly as the same triangles do when the PC works them out. `stand`: 0 = all in view, 1 = part of it beyond the edges, 2 = part of it behind the viewer.
static uint8_t shape_xyz[30][12][3], shape_l[30][12]; static int16_t shape_st[30][12][2]; static int shape_n[30];
static void shape_model(int stand) {        // x and y from the middle of 0-255, farther away with z
    static const float size[3] = { 0.2f, 0.7f, 0.5f }; float m[16] = { size[stand], 0, 0, 0, 0, size[stand], 0, 0, 0, 0, 1 / 64.0f, 1 / 64.0f, -128 * size[stand], -128 * size[stand], stand == 2 ? -2 : 26, stand == 2 ? -1 : 27 };
    if (stand == 1) m[14] = 26.5f; gs_cmd(&g, GS_MODEL, GS_M_MATRIX, 16); for (int i = 0; i < 16; i++) gs_w(&g, gs_f(m[i])); }
static void shape_view(void) { static const float v[5] = { W / 2, W / 2, H / 2, H / 2, 1 }; gs_cmd(&g, GS_MODEL, GS_M_VIEW, 5); for (int i = 0; i < 5; i++) gs_w(&g, gs_f(v[i])); }
static void shape_send(int nr, bool fan) { int n = shape_n[nr]; gs_cmd(&g, GS_SHAPE, 0, 1 + 2 * n); gs_w(&g, (uint32_t)nr | (fan ? (uint32_t)GS_SHAPE_FAN : 0));
    for (int i = 0; i < n; i++) { const uint8_t *p = shape_xyz[nr][i]; gs_w(&g, (uint32_t)(p[0] | p[1] << 8 | p[2] << 16)); gs_w(&g, (uint32_t)(uint16_t)shape_st[nr][i][0] | (uint32_t)(uint16_t)shape_st[nr][i][1] << 16); } }
static void shape_draw(int first, int count, int flags) {
    uint8_t b[400] = { 0 }; int n = 0; for (int i = first; i < first + count; i++) { memcpy(b + n, shape_l[i], (size_t)shape_n[i]); n += shape_n[i]; }
    int d = flags & GS_SHAPES_SAME ? 0 : (n + 3) / 4; gs_cmd(&g, GS_SHAPES, flags, 1 + d); gs_w(&g, (uint32_t)first | (uint32_t)count << 16); for (int i = 0; i < d; i++) { uint32_t v; memcpy(&v, b + 4 * i, 4); gs_w(&g, v); } }
static void shape_setup(const char *n) {
    static uint8_t t[256 * 256]; for (int i = 0; i < 256 * 256; i++) t[i] = (uint8_t)(255 - ((i / 256 / 16 + i % 256 / 16) & 1) * 90 - i % 256 / 4);
    begin(n); gs_mem(&g, GS_TEXMEM, 0x10000, t, sizeof t); gs_state(&g, GS_R_TEXADDR, 0x10000); gs_state(&g, GS_R_TEXFORMAT, gs_texfmt(3, 0, 0, 3)); gs_state(&g, GS_R_TEXMODE, 0);
    gs_state(&g, GS_R_COLORCOMBINE, gs_combine(3, 1, 0, 1, 0)); gs_state(&g, GS_R_DEPTH, gs_depth(2, 1, 1, 0)); gs_clear(&g, 0xff203040, 0xffff); }
static void shape_ref(int first, int count, bool fans, int cull, int stand) {
    static const float size[3] = { 0.2f, 0.7f, 0.5f };
    for (int nr = first; nr < first + count; nr++) for (int i = 0; i + 2 < shape_n[nr]; i++) {
        int k[3] = { fans && nr & 1 ? 0 : i + (i & 1), fans && nr & 1 ? i + 1 : i + 1 - (i & 1), i + 2 }; uint32_t d[12]; float x[3], y[3];
        for (int j = 0; j < 3; j++) { const uint8_t *p = shape_xyz[nr][k[j]]; float w = 27 + p[2] / 64.0f, oow = 1 / w; uint32_t b;
            x[j] = roundf((W / 2 + (p[0] - 128) * size[stand] / w * (W / 2)) * 16) / 16; y[j] = roundf((H / 2 - (p[1] - 128) * size[stand] / w * (H / 2)) * 16) / 16;
            memcpy(&b, &oow, 4); b = GS_STEP(b) << 10; d[4 * j] = (uint32_t)((int)(x[j] * 16) & 0xffff) | (uint32_t)(int)(y[j] * 16) << 16; d[4 * j + 1] = 0xff000000u | shape_l[nr][k[j]] * 0x010101u; d[4 * j + 2] = b;
            d[4 * j + 3] = (uint32_t)(uint16_t)shape_st[nr][k[j]][0] | (uint32_t)(uint16_t)shape_st[nr][k[j]][1] << 16; }
        float area = (x[1] - x[0]) * (y[2] - y[0]) - (y[1] - y[0]) * (x[2] - x[0]); if ((cull == 1 && area < 0) || (cull == 2 && area > 0)) continue;
        gs_cmd(&g, GS_TRIS, GS_V_COLOR | GS_V_OOW | GS_V_ST16, 12); for (int j = 0; j < 12; j++) gs_w(&g, d[j]);
    } }
static int differ(const uint8_t *a, const uint8_t *b, int most) { int n = 0; for (int i = 0; i < W * H * 4; i += 4) if (abs(a[i] - b[i]) > most || abs(a[i + 1] - b[i + 1]) > most || abs(a[i + 2] - b[i + 2]) > most) n++; return n; }
static void t_shapes(void) {
    static uint8_t want_[W * H * 4]; uint32_t bad = rstats.bad;
    for (int nr = 0; nr < 30; nr++) { int c[3] = { rand() % 160 + 48, rand() % 160 + 48, rand() % 256 }; shape_n[nr] = 3 + rand() % 10; for (int i = 0; i < shape_n[nr]; i++) { shape_l[nr][i] = (uint8_t)rand(); for (int k = 0; k < 3; k++) shape_xyz[nr][i][k] = (uint8_t)(c[k] + rand() % 90 - 45); for (int k = 0; k < 2; k++) shape_st[nr][i][k] = (int16_t)(rand() % 4096); } }
    for (int stand = 0; stand < 2; stand++) for (int cull = 0; cull < 3; cull++) for (int fans = 0; fans < 2; fans++) {
        static char nm[60]; snprintf(nm, sizeof nm, "shapes %s, cull %d%s", stand ? "over the edges" : "in view", cull, fans ? ", fans" : "");
        shape_setup(nm); shape_ref(0, 30, fans, cull, stand); grab(); memcpy(want_, px, sizeof want_);
        shape_setup(nm); shape_view(); shape_model(stand); for (int i = 0; i < 30; i++) shape_send(i, fans && i & 1); shape_draw(0, 12, cull); shape_draw(12, 18, cull); grab();
        /* cut at the edge, a triangle has other corners, rounded to 1/16: a few pixels on its other edges may go either way */
        int n = differ(want_, px, stand ? 6 : 0); if (n > (stand ? W * H / 25 : 0)) printf("  %d pixels\n", n); ok(n <= (stand ? W * H / 25 : 0), "not as the PC's triangles"); ok(differ(want_, px, 255) == 0 && px[(24 * W + 32) * 4] != 0, "nothing drawn");
        gs_clear(&g, 0xff203040, 0xffff); shape_draw(0, 30, cull | GS_SHAPES_SAME); static uint8_t first[W * H * 4]; memcpy(first, px, sizeof first); grab(); ok(!memcmp(first, px, sizeof first), "not the same when drawn again without the light");
        gs_clear(&g, 0xff203040, 0xffff); shape_l[4][1] ^= 255; shape_draw(0, 30, 3); grab(); ok(px[(24 * W + 32) * 4] == 0x20 && px[(24 * W + 32) * 4 + 2] == 0x40, "drawn, though it was not to be");
        gs_clear(&g, 0xff203040, 0xffff); shape_draw(0, 30, cull | GS_SHAPES_SAME); grab(); memcpy(first, px, sizeof first); gs_clear(&g, 0xff203040, 0xffff); shape_draw(0, 30, cull); grab(); ok(!memcmp(first, px, sizeof first), "light that was only kept is lost");
    }
    // A floor from before the viewer to behind: seen up to the horizon line that its far end reaches, and nothing above it
    static const uint8_t floor_[4][3] = { { 0, 126, 0 }, { 255, 126, 0 }, { 0, 126, 255 }, { 255, 126, 255 } }; shape_setup("a shape partly behind the viewer"); memcpy(shape_xyz[0], floor_, sizeof floor_); shape_n[0] = 4;
    for (int i = 0; i < 4; i++) { shape_l[0][i] = 200; shape_st[0][i][0] = shape_st[0][i][1] = 0; }
    shape_view(); shape_model(2); shape_send(0, false); shape_draw(0, 1, 0); grab();
    { int seen = 0, above = 0; for (int yy = 0; yy < H; yy++) for (int x = 0; x < W; x++) { bool d = px[(yy * W + x) * 4] != 0x20; if (yy > H - 3 && d) seen++; if (yy < H / 2 + 7 && d) above++; }
      ok(above == 0, "seen above the horizon"); ok(seen == 2 * W, "holes right in front of the viewer"); }
    rstats.bad = bad; begin("shapes that make no sense"); shape_send(0, false); shape_send(2, false); run(); ok(rstats.bad == ++bad, "a number was left out"); shape_draw(1, 1, 0); run(); ok(rstats.bad == ++bad, "an unknown one");
    gs_cmd(&g, GS_SHAPES, 0, 1); gs_w(&g, 1u << 16); run(); ok(rstats.bad == ++bad, "no light"); gs_cmd(&g, GS_SHAPES, 4, 1); gs_w(&g, 0); run(); ok(rstats.bad == ++bad, "none at all"); gs_cmd(&g, GS_MODEL, 20, 2); gs_w(&g, 0); gs_w(&g, 0); run(); ok(rstats.bad == ++bad, "too many values");
    gs_cmd(&g, GS_SHAPE, 0, 5); for (int i = 0; i < 5; i++) gs_w(&g, i ? 0 : 1); run(); ok(rstats.bad == ++bad, "two corners"); shape_view(); gs_cmd(&g, GS_MODEL, GS_M_MATRIX, 16); for (int i = 0; i < 16; i++) gs_w(&g, i & 1 ? 0x7fc00000u : 0x7f7fffffu); shape_draw(0, 1, 0); grab(); ok(rstats.bad == bad, "a wild matrix");
    begin("a new game knows no shapes"); shape_draw(0, 1, 0); run(); ok(rstats.bad == ++bad, "still there"); rstats.bad = 0;
}
static unsigned test_fbo;
static void everything(unsigned fbo) {
    t_cover(); t_combine(); t_formats(); t_perspective();
    if (!(render_default_look & GS_LOOK_PUT(1, GS_LOOK_DOUBLE))) t_aspect_mips();   /* at 2x a sharper level is right */ t_tests(); t_fixed_depth(); t_blend(); t_fog(); t_memory(); t_reopen(); t_lfb(fbo); t_copy();
}

int main(void) {
    unsigned fbo; setvbuf(stdout, NULL, _IONBF, 0);
    if (!offscreen_open(320, 120, &fbo) || !render_init(320, 120, fbo, NULL)) return 2;
    test_fbo = fbo;
    t_strips(); t_sizes(); everything(fbo); t_gamma(); t_colour(); t_16bit(); t_effects(); t_edges(1, false, "FXAA"); t_edges(0, true, "2x"); t_edges(3, false, "T-buffer");
    what = "GL"; ok(glGetError() == GL_NO_ERROR, "an error was raised"); ok(rstats.bad == 0 && rstats.unknown == 0, "a good command was refused");
    t_from_w(); t_stream(); rstats.bad = rstats.unknown = 0;
    // Everything again, with the picture drawn in each of the other ways. Shapes with whole-pixel edges must come out the same.
    static const struct { const char *name; uint32_t look; int force; } ways[] = {
        { "drawn at 2x", (uint32_t)GS_LOOK_PUT(1, GS_LOOK_DOUBLE), 0 }, { "with the T-buffer", (uint32_t)GS_LOOK_PUT(3, GS_LOOK_AA), 0 },
        { "with 4 samples in ES", (uint32_t)GS_LOOK_PUT(2, GS_LOOK_AA), 1 }, { "with 4 samples in OpenGL", (uint32_t)GS_LOOK_PUT(2, GS_LOOK_AA), 2 } };
    for (unsigned i = 0; i < sizeof ways / sizeof *ways; i++) {
        int f0 = fails, c0 = checks; render_default_look = ways[i].look; output_force_samples = ways[i].force;
        if (ways[i].force) { bool fresh; unsigned f = 0; if (!output_can_sample(ways[i].force)) { printf("  %s: not on this GPU, skipped\n", ways[i].name); continue; } (void)fresh; (void)f; t_edges(2, false, ways[i].name); t_cutout(ways[i].force); }
        four = ways[i].force; everything(test_fbo); four = false;
        what = ways[i].name; ok(glGetError() == GL_NO_ERROR, "an error was raised"); ok(rstats.bad == 0 && rstats.unknown == 0, "a good command was refused");
        printf("  %s: %d checks, %d failed\n", ways[i].name, checks - c0, fails - f0);
    }
    render_default_look = 0; output_force_samples = 0; t_shapes(); t_lab(); t_night(); t_torch();
    printf("render: %s, %d checks, %d failed, %u shaders\n", fails ? "FAILED" : "ok", checks, fails, rstats.shaders);
    return fails != 0;
}
