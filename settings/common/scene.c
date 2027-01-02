#include "scene.h"
#include "glide_stream.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#define W SCENE_W
#define H SCENE_H_
typedef unsigned char u8;
#define STEP (1.55f / W)

/* ------------------------------------------------------------------ textures, with every smaller level */
typedef struct { int n, levels; u8 *at[6]; } tex_t;
static tex_t tex[3];
static float grain(int x, int y) { long h = (long)x * 7919L + (long)y * 104729L; h = (h ^ (h >> 7)) * 31337L; return (float)((h >> 8) & 255) / 255.0f; }
static u8 to8(float v) { return (u8)(v <= 0 ? 0 : v >= 1 ? 255 : (int)(v * 255 + 0.5f)); }
static void put(u8 *p, float r, float g, float b, float k) { p[0] = to8(r * k); p[1] = to8(g * k); p[2] = to8(b * k); }
static int make_tex(tex_t *t, int n, int kind) {
    int x, y, c, l;
    t->n = n;
    for (l = 0; n; l++, n /= 2) {
        u8 *p = t->at[l] = malloc((size_t)n * n * 3), *q = l ? t->at[l - 1] : 0;
        if (!p) return 0;
        for (y = 0; y < n; y++) for (x = 0; x < n; x++) {
            u8 *d = p + (y * n + x) * 3;
            if (l) { int w = n * 2; for (c = 0; c < 3; c++) d[c] = (u8)((q[(2 * y * w + 2 * x) * 3 + c] + q[(2 * y * w + 2 * x + 1) * 3 + c] + q[((2 * y + 1) * w + 2 * x) * 3 + c] + q[((2 * y + 1) * w + 2 * x + 1) * 3 + c] + 2) / 4); }
            else if (kind == 0) { float k = (0.86f + 0.14f * grain(x, y)) * (x % 16 == 0 || y % 16 == 0 ? 0.55f : 1); if ((x / 16) ^ (y / 16)) put(d, 0.86f, 0.83f, 0.7f, k); else put(d, 0.1f, 0.42f, 0.26f, k); }
            else if (kind == 1) { int e = x < 2 || y < 2 || x > 13 || y > 13 || abs(x - y) < 2; put(d, 0.8f, 0.56f, 0.24f, (0.75f + 0.25f * grain(x, y / 2)) * (e ? 1.15f : y % 4 == 0 ? 0.45f : 0.75f)); }
            else { int o = y / 4 & 1 ? 4 : 0; float k = 0.8f + 0.2f * grain(x + 9, y); if (y % 4 == 0 || (x + o) % 8 == 0) put(d, 0.6f, 0.58f, 0.52f, k); else put(d, 0.68f, 0.24f, 0.17f, k); }
        }
    }
    t->levels = l;
    return 1;
}

/* ------------------------------------------------------------------ state */
static u8 *raw[H], *trail[H], *out[H];             /* raw: R, G, B, distance */
static u8 *glow, *glow2;
#define GW (W / 4)
#define GH (H / 4)
static unsigned long look; static int gamma10 = -1;
static u8 bright[256];
static float now = 4.25f;
static int phase, row, frames, have_trail, shown;  /* phase: 0 = tracing, 1 = glow, 2 = finishing, 3 = done */
#define LOOK(f) GS_LOOK_GET_(look, f)
#define TRACED (GS_LOOK_PUT(7, GS_LOOK_AA) | GS_LOOK_PUT(3, GS_LOOK_SIZE) | GS_LOOK_PUT(3, GS_LOOK_FILTER) | GS_LOOK_PUT(3, GS_LOOK_SHARP))

int scene_open(void) {
    int y;
    if (!make_tex(&tex[0], 32, 0) || !make_tex(&tex[1], 16, 1) || !make_tex(&tex[2], 16, 2)) return 0;
    for (y = 0; y < H; y++) { if (!(raw[y] = malloc(W * 4)) || !(trail[y] = malloc(W * 3)) || !(out[y] = malloc(W * 3))) return 0; memset(out[y], 0, W * 3); }
    glow = malloc(GW * GH * 3); glow2 = malloc(GW * GH * 3);
    phase = 3;
    return glow && glow2;
}
static void restart(void) { phase = 0; row = 0; }
void scene_set(unsigned long l, int g) {
    unsigned long old = look; int i, blur;
    if (l == look && g == gamma10) return;
    look = l;
    if (g != gamma10) { gamma10 = g; for (i = 0; i < 256; i++) bright[i] = g ? to8((float)pow(i / 255.0, 13.0 / g)) : (u8)i; }
    blur = LOOK(GS_LOOK_BLUR) != 0;
    if (!shown || (old ^ l) & TRACED || (blur && !have_trail)) { have_trail = 0; frames = blur ? 4 : 0; restart(); }
    else if (phase) { if (!blur) have_trail = 0; phase = 1; row = 0; }          /* what was traced will do */
}
void scene_step(void) { if (phase == 3) { now += 0.09f; frames = 0; restart(); } }
int scene_progress(void) { return phase >= 3 ? 100 : phase == 0 ? (int)((long)(row + (LOOK(GS_LOOK_BLUR) ? 4 - frames : 0) * H) * 90 / ((LOOK(GS_LOOK_BLUR) ? 5 : 1) * (long)H)) : 95; }
const u8 *scene_row(int y) { return out[y]; }

/* ------------------------------------------------------------------ rays */
typedef struct { float x, y, z, w, h, k, c, s; int id; } box_t;
static box_t crate = { -0.62f, 0.55f, 1.1f, 0.55f, 0.55f, 1 / 1.1f, 1, 0, 10 }, pillar = { 1.25f, 0.95f, 2.2f, 0.3f, 0.95f, 1 / 0.9f, 1, 0, 20 };
static float lamp_x, lamp_y, h_t, h_u, h_v, h_n, h_dy;
static int h_id;
static void aim(float t) {
    crate.c = (float)cos(t * 0.45); crate.s = (float)sin(t * 0.45); pillar.c = 0.8253f; pillar.s = 0.5646f;
    lamp_x = (float)sin(t * 1.5) * 2; lamp_y = 1.95f + (float)sin(t * 2.3) * 0.25f;
}
#define ABS(a) ((a) < 0 ? -(a) : (a))
static void hit_box(const box_t *b, float dx, float dy) {
    float px = -b->x, py = 1.05f - b->y, pz = -2.1f - b->z, ox = px * b->c - pz * b->s, oz = px * b->s + pz * b->c, rx = dx * b->c - b->s, rz = dx * b->s + b->c, n = -1e9f, f = 1e9f, a, z, i; int face = 0;
    if (ABS(rx) > 1e-6f) { i = 1 / rx; a = (-b->w - ox) * i; z = (b->w - ox) * i; if (rx > 0) { n = a; f = z; } else { n = z; f = a; face = 1; } } else if (ABS(ox) > b->w) return;
    if (ABS(dy) > 1e-6f) { i = 1 / dy; a = (-b->h - py) * i; z = (b->h - py) * i; if (dy < 0) { i = a; a = z; z = i; } if (a > n) { n = a; face = 2; } if (z < f) f = z; } else if (ABS(py) > b->h) return;
    if (n > f) return;
    if (ABS(rz) > 1e-6f) { i = 1 / rz; a = (-b->w - oz) * i; z = (b->w - oz) * i; if (rz < 0) { i = a; a = z; z = i; } if (a > n) { n = a; face = rz > 0 ? 3 : 4; } if (z < f) f = z; } else if (ABS(oz) > b->w) return;
    if (n > f || n < 0 || n > h_t) return;
    h_t = n; h_id = b->id + face; ox += rx * n; py += dy * n; oz += rz * n;
    if (face < 2) { h_u = oz; h_v = -py; h_n = ABS(rx); } else if (face == 2) { h_u = ox; h_v = oz; h_n = ABS(dy); } else { h_u = ox; h_v = -py; h_n = ABS(rz); }
    h_u = (h_u + b->w) * b->k; h_v = (h_v + b->h) * b->k;
}
static void trace(float x, float y) {
    float dx = (x - W / 2) * STEP, dy = (H / 2 - y) * STEP - 0.13f, ly = lamp_y - 1.05f, q, p, ex, ey, ez;
    h_id = 0; h_t = 1e9f; h_dy = dy;
    if (dy < -0.004f) { h_t = -1.05f / dy; h_id = 1; h_u = dx * h_t * 0.5f; h_v = (h_t - 2.1f) * 0.5f; h_n = -dy; }
    if (dx < 0.12f) hit_box(&crate, dx, dy);
    if (dx > 0.12f) hit_box(&pillar, dx, dy);
    q = dx * dx + dy * dy + 1; p = (dx * lamp_x + dy * ly + 4.4f) / q;
    if (p < h_t) { ex = dx * p - lamp_x; ey = dy * p - ly; ez = p - 4.4f; if (ex * ex + ey * ey + ez * ez < 0.045f) { h_t = p; h_id = 2; } }
}
static int down(float v) { int i = (int)v; return v < i ? i - 1 : i; }
static void texel(const tex_t *t, int l, float u, float v, float *o) {         /* four neighbours, blended */
    int n = t->n >> l, m = n - 1, x0, y0, c; const u8 *p = t->at[l], *a, *b, *d, *e; float fx, fy;
    u = u * n - 0.5f; v = v * n - 0.5f; x0 = down(u); y0 = down(v); fx = u - x0; fy = v - y0;
    a = p + ((y0 & m) * n + (x0 & m)) * 3; b = p + ((y0 & m) * n + ((x0 + 1) & m)) * 3; d = p + (((y0 + 1) & m) * n + (x0 & m)) * 3; e = p + (((y0 + 1) & m) * n + ((x0 + 1) & m)) * 3;
    for (c = 0; c < 3; c++) { float top = a[c] + (b[c] - a[c]) * fx, low = d[c] + (e[c] - d[c]) * fx; o[c] = top + (low - top) * fy; }
}
static void sample(const tex_t *t, float u, float v, float lod, float *o) {
    int c, l, top = t->levels - 1, f = (int)LOOK(GS_LOOK_FILTER);
    if (lod < 0) lod = 0;
    if (lod > top) lod = (float)top;
    if (f == 1) { const u8 *p; int n; l = (int)(lod + 0.5f); n = t->n >> l; p = t->at[l] + ((down(v * n) & (n - 1)) * n + (down(u * n) & (n - 1))) * 3; for (c = 0; c < 3; c++) o[c] = p[c]; return; }
    if (f != 3) { texel(t, (int)(lod + 0.5f), u, v, o); return; }
    l = (int)lod; lod -= l; texel(t, l, u, v, o);
    if (lod > 0.02f && l < top) { float q[3]; texel(t, l + 1, u, v, q); for (c = 0; c < 3; c++) o[c] += (q[c] - o[c]) * lod; }
}
static float shadow(const box_t *b, float r, float k) {
    float x = h_u * 2 - b->x, z = h_v * 2 - b->z, d = x * x + z * z;
    if (d > 2.5f) return 1;
    d = ((float)sqrt(d) - r) * k; if (d < 0) d = 0;
    d = 0.45f + 0.55f * d; return d > 1 ? 1 : d;
}
static float log2_(float v) { return (float)(log(v) * 1.442695); }
static void shade(float *o, float px) {            /* px: a pixel's width, in screen pixels */
    static const float side[5] = { 0.72f, 0.8f, 1.15f, 1.0f, 0.65f }, far_[3] = { 158, 102, 92 };
    int c, t; float k, f, dens;
    if (h_id == 2) { o[0] = 255; o[1] = 237; o[2] = 158; return; }
    if (!h_id) { static const float up_[3] = { 18, 26, 77 }; k = h_dy * 1.9f + 0.02f; if (k < 0) k = 0; if (k > 1) k = 1; k = (float)pow(k, 0.7); for (c = 0; c < 3; c++) o[c] = far_[c] + (up_[c] - far_[c]) * k; return; }
    t = h_id == 1 ? 0 : h_id < 20 ? 1 : 2; dens = t == 0 ? 16 : t == 1 ? 16 / 1.1f : 16 / 0.9f;
    sample(&tex[t], h_u, h_v, log2_(h_t * STEP * px * dens / (float)sqrt(h_n > 0.02f ? h_n : 0.02f)) - 0.6f * LOOK(GS_LOOK_SHARP), o);
    k = h_id == 1 ? 0.85f * shadow(&crate, 0.55f, 2.2f) * shadow(&pillar, 0.25f, 2.6f) : side[h_id % 10]; f = (float)exp(-h_t * 0.075); k *= f; f = 1 - f;
    for (c = 0; c < 3; c++) o[c] = o[c] * k + far_[c] * f;
}
static u8 clip8(float v) { return (u8)(v <= 0 ? 0 : v >= 255 ? 255 : (int)(v + 0.5f)); }
static u8 distance(void) { float l = h_t > 60 ? 6 : log2_(h_t); return (u8)(l <= 0 ? 0 : (int)(l * 40)); }
static void trace_row(int y) {
    static const float in[4][2] = { { 0.375f, 0.125f }, { 0.875f, 0.375f }, { 0.125f, 0.625f }, { 0.625f, 0.875f } }, pixel[4] = { 1, 0.8f, 0.625f, 0.5f };      /* how much finer the textures are */
    int aa = (int)LOOK(GS_LOOK_AA), size = aa != 3 ? (int)LOOK(GS_LOOK_SIZE) : 0, big = size ? 2 : 1, n = aa == 3 ? 4 : big * big, x, i, k, c; u8 *d = raw[y]; const float px = pixel[size];
    for (x = 0; x < W; x++, d += 4) {
        float s[3], o[3], fx, fy; s[0] = s[1] = s[2] = 0;
        for (i = 0; i < n; i++) {
            if (aa == 2) {                          /* four points, but the texture only once for each surface */
                int id[4], seen = 0, j; float col[4][3];
                for (k = 0; k < 4; k++) {
                    trace(x + ((i % big) + in[k][0]) / big, y + ((i / big) + in[k][1]) / big);
                    for (j = 0; j < seen && id[j] != h_id; j++) {}
                    if (j == seen) { id[seen++] = h_id; shade(col[j], px); }
                    for (c = 0; c < 3; c++) s[c] += col[j][c] * 0.25f;
                }
                continue;
            }
            if (aa == 3) { fx = in[i][0]; fy = in[i][1]; } else { fx = ((i % big) + 0.5f) / big; fy = ((i / big) + 0.5f) / big; }
            trace(x + fx, y + fy); shade(o, px);
            for (c = 0; c < 3; c++) s[c] += o[c];
        }
        for (c = 0; c < 3; c++) d[c] = clip8(s[c] / n);
        d[3] = distance();
    }
}

/* ------------------------------------------------------------------ finishing, as pi/src/post.c does it */
static const u8 *at(int x, int y) { if (x < 0) x = 0; if (x >= W) x = W - 1; if (y < 0) y = 0; if (y >= H) y = H - 1; return raw[y] + x * 4; }
static void between(float x, float y, float *o) { int x0 = down(x), y0 = down(y), c; float fx = x - x0, fy = y - y0; const u8 *a = at(x0, y0), *b = at(x0 + 1, y0), *d = at(x0, y0 + 1), *e = at(x0 + 1, y0 + 1);
    for (c = 0; c < 3; c++) o[c] = (a[c] * (1 - fx) + b[c] * fx) * (1 - fy) + (d[c] * (1 - fx) + e[c] * fx) * fy; }
static float luma8(const u8 *p) { return p[0] * 0.299f + p[1] * 0.587f + p[2] * 0.114f; }
static float luma(const float *p) { return p[0] * 0.299f + p[1] * 0.587f + p[2] * 0.114f; }
static void fxaa(int x, int y, float *o) {
    float a = luma8(at(x - 1, y - 1)), b = luma8(at(x + 1, y - 1)), d = luma8(at(x - 1, y + 1)), e = luma8(at(x + 1, y + 1)), m = luma(o), lo = m, hi = m, dx, dy, k, l, n1[3], n2[3], f1[3], f2[3]; int c;
    if (a < lo) lo = a; if (b < lo) lo = b; if (d < lo) lo = d; if (e < lo) lo = e;
    if (a > hi) hi = a; if (b > hi) hi = b; if (d > hi) hi = d; if (e > hi) hi = e;
    if (hi - lo <= 10 || hi - lo <= hi * 0.125f) return;
    dx = (d + e) - (a + b); dy = (a + d) - (b + e); k = (ABS(dx) < ABS(dy) ? ABS(dx) : ABS(dy)) + (a + b + d + e) * 0.03125f + 2; dx /= k; dy /= k;
    if (dx < -8) dx = -8; if (dx > 8) dx = 8; if (dy < -8) dy = -8; if (dy > 8) dy = 8;
    between(x - dx * 0.16667f, y - dy * 0.16667f, n1); between(x + dx * 0.16667f, y + dy * 0.16667f, n2); between(x - dx * 0.5f, y - dy * 0.5f, f1); between(x + dx * 0.5f, y + dy * 0.5f, f2);
    for (c = 0; c < 3; c++) { n1[c] = (n1[c] + n2[c]) / 2; f1[c] = n1[c] / 2 + (f1[c] + f2[c]) / 4; }
    l = luma(f1); for (c = 0; c < 3; c++) o[c] = l < lo || l > hi ? n1[c] : f1[c];
}
static float spread(int d) { float r = ABS(d - 55) / 40.0f - 0.3f; static const float k[4] = { 0, 1.0f, 1.8f, 2.8f }; return (r < 0 ? 0 : r > 3 ? 3 : r) * k[LOOK(GS_LOOK_DOF)] * 0.8f; }      /* 55: the crate */
static void defocus(int x, int y, float *o) {
    static const float ring[12][2] = { { 0.24f, 0 }, { -0.28f, 0.25f }, { 0.04f, -0.47f }, { 0.34f, 0.44f }, { -0.61f, -0.11f }, { 0.58f, -0.37f }, { -0.19f, 0.72f }, { -0.36f, -0.71f }, { 0.78f, 0.29f }, { -0.84f, 0.32f }, { 0.41f, -0.85f }, { 0.31f, 0.93f } };
    float r = spread(at(x, y)[3]); int i, c, n = 1;
    if (r <= 0.4f) return;
    for (i = 0; i < 12; i++) { const u8 *p = at(x + down(ring[i][0] * r + 0.5f), y + down(ring[i][1] * r + 0.5f)); if (spread(p[3]) < r * 0.35f) continue; for (c = 0; c < 3; c++) o[c] += p[c]; n++; }
    for (c = 0; c < 3; c++) o[c] /= n;
}
static void make_glow(void) {
    int x, y, i, c, pass;
    for (y = 0; y < GH; y++) for (x = 0; x < GW; x++) {
        float s[3], hi, lo, k; s[0] = s[1] = s[2] = 0;
        for (i = 0; i < 4; i++) { const u8 *p = at(x * 4 + (i & 1) * 2 + 1, y * 4 + (i >> 1) * 2 + 1); for (c = 0; c < 3; c++) s[c] += p[c] / 4.0f; }
        hi = s[0] > s[1] ? s[0] : s[1]; if (s[2] > hi) hi = s[2]; lo = s[0] < s[1] ? s[0] : s[1]; if (s[2] < lo) lo = s[2];
        k = ((hi * 0.6f + lo * 0.4f) / 255 - 0.7f) * 3.3f; k = k < 0 ? 0 : k > 1 ? 1 : k;
        for (c = 0; c < 3; c++) glow[(y * GW + x) * 3 + c] = clip8(s[c] * k);
    }
    for (pass = 0; pass < 2; pass++) {
        u8 *from = pass ? glow2 : glow, *to = pass ? glow : glow2;
        for (y = 0; y < GH; y++) for (x = 0; x < GW; x++) for (c = 0; c < 3; c++) {
            float s = from[(y * GW + x) * 3 + c] * 0.18f;
            for (i = 1; i < 6; i++) { float k = 0.16f - i * 0.026f; int d = i, a = (pass ? y : x) - d, b = (pass ? y : x) + d, m = (pass ? GH : GW) - 1; if (a < 0) a = 0; if (b > m) b = m;
                s += k * (from[(pass ? a * GW + x : y * GW + a) * 3 + c] + from[(pass ? b * GW + x : y * GW + b) * 3 + c]); }
            to[(y * GW + x) * 3 + c] = clip8(s);
        }
    }
}
/* A Voodoo's 16 bits, from the finished 24. */
static void voodoo(const u8 *c, int x, int y, int *o) {
    static const u8 m[16] = { 0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5 }; int d = m[(y & 3) * 4 + (x & 3)], i;
    for (i = 0; i < 3; i++) { int v = c[i]; o[i] = !LOOK(GS_LOOK_DITHER) ? v >> (i == 1 ? 2 : 3) : i == 1 ? ((v << 2) - (v >> 4) + (v >> 6) + d) >> 4 : ((v << 1) - (v >> 4) + (v >> 7) + d) >> 4; }
}
/* VGA, EGA and CGA: as old_card() in the Pi's post.c. The nearest colours are looked for as they are needed: a slow PC would wait for all 32768. */
static u8 old_pal[256][3], old_near[32768], old_known[32768], old_lift[256]; static int old_n, old_style;
static void old_colours(int style) {
    static const u8 cga[4][3] = { { 0, 0, 0 }, { 85, 255, 255 }, { 255, 85, 255 }, { 255, 255, 255 } }; int n = 0, c, h, k, s;
    if (style == 7) { memcpy(old_pal, cga, sizeof cga); n = 4; }
    else if (style == 6) { for (; n < 16; n++) for (c = 0; c < 3; c++) old_pal[n][c] = (u8)((n >> (2 - c) & 1) * 170 + (n >> 3) * 85); old_pal[6][1] = 85; }
    else {
        for (; n < 16; n++) old_pal[n][0] = old_pal[n][1] = old_pal[n][2] = (u8)((n * 63 + 7) / 15 * 255 / 63);
        for (h = 0; h < 12; h++) for (s = 0; s < 2; s++) for (k = 1; k <= 10; k++, n++) for (c = 0; c < 3; c++) {
            float top = (float)pow(k / 10.0, 1.35), full = (float)fabs(fmod(h / 2.0 + c * 4 + 3, 6) - 3) - 1; full = full < 0 ? 0 : full > 1 ? 1 : full;
            old_pal[n][c] = (u8)((int)(top * (1 - (s ? 0.9f : 0.35f) * (1 - full)) * 63 + 0.5f) * 255 / 63);
        }
    }
    for (k = 0; k < 256; k++) old_lift[k] = (u8)(255 * pow(k / 255.0, style == 5 ? 0.9 : 0.55) + 0.5);
    memset(old_known, 0, sizeof old_known); old_n = n; old_style = style;
}
static void old_row(int y, int style) {
    static const u8 m[16] = { 0, 12, 3, 15, 8, 4, 11, 7, 2, 14, 1, 13, 10, 6, 9, 5 };
    int cell = style == 5 ? 1 : 2, x, c, k, even = style == 5 ? 2 : 0; float dots = style == 5 ? 15.3f : style == 6 ? 89.0f : 153.0f, strong = style == 5 ? 1.1f : 3.5f;
    if (style != old_style) old_colours(style);
    for (x = 0; x < W; x++) {
        int X = x / cell, Y = y / cell, v[3], at = 0; const u8 *t = trail[Y * cell] + X * cell * 3; float in[3], l, d = (m[(Y & 3) * 4 + (X & 3)] / 15.0f - 0.5f) * dots;
        for (c = 0; c < 3; c++) in[c] = t[c];
        l = luma(in); for (c = 0; c < 3; c++) { v[c] = (clip8(old_lift[clip8(l + (in[c] - l) * strong)] + d) * 31 + 127) / 255; at = at << 5 | v[c]; }
        if (!old_known[at]) {
            long least = 0x7fffffffL;
            for (k = 0; k < old_n; k++) {
                long r = v[0] * 255 / 31 - old_pal[k][0], g = v[1] * 255 / 31 - old_pal[k][1], b = v[2] * 255 / 31 - old_pal[k][2], q = (r * 77 + g * 150 + b * 29) / 256, far_ = 2 * r * r + 3 * g * g + 2 * b * b + even * q * q;
                if (far_ < least) { least = far_; old_near[at] = (u8)k; }
            }
            old_known[at] = 1;
        }
        for (c = 0; c < 3; c++) out[y][x * 3 + c] = bright[old_pal[old_near[at]][c]];
    }
}
static void mix_row(int y) {                       /* raw to trail: everything but the 16 bits */
    static const float keep[4] = { 0, 0.35f, 0.55f, 0.72f }, shine[4] = { 0, 0.8f, 1.4f, 2.4f };
    int x, c, bloom = (int)LOOK(GS_LOOK_BLOOM), vib = (int)LOOK(GS_LOOK_VIB), style = (int)LOOK(GS_LOOK_STYLE); float k = have_trail ? keep[LOOK(GS_LOOK_BLUR)] : 0; u8 *t = trail[y];
    for (x = 0; x < W; x++, t += 3) {
        const u8 *p = raw[y] + x * 4; float o[3], l; o[0] = p[0]; o[1] = p[1]; o[2] = p[2];
        if (LOOK(GS_LOOK_AA) == 1) fxaa(x, y, o);
        if (LOOK(GS_LOOK_DOF)) defocus(x, y, o);
        if (bloom) {
            float gx = (x - 1.5f) / 4, gy = (y - 1.5f) / 4, fx, fy; int x0 = down(gx), y0 = down(gy), x1 = x0 + 1, y1 = y0 + 1; fx = gx - x0; fy = gy - y0;
            if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x1 >= GW) x1 = GW - 1; if (y1 >= GH) y1 = GH - 1;
            for (c = 0; c < 3; c++) o[c] += shine[bloom] * ((glow[(y0 * GW + x0) * 3 + c] * (1 - fx) + glow[(y0 * GW + x1) * 3 + c] * fx) * (1 - fy) + (glow[(y1 * GW + x0) * 3 + c] * (1 - fx) + glow[(y1 * GW + x1) * 3 + c] * fx) * fy);
            for (c = 0; c < 3; c++) if (o[c] > 255) o[c] = 255;
        }
        if (vib) { l = luma(o); for (c = 0; c < 3; c++) o[c] = l + (o[c] - l) * (1 + 0.3f * vib); }
        if (style == 4) {
            const u8 *n = at(x, y - 1), *s = at(x, y + 1), *w = at(x - 1, y), *e = at(x + 1, y); float gx = luma8(e) - luma8(w), gy = luma8(s) - luma8(n), ink = ((float)sqrt(gx * gx + gy * gy) - 41) / 46, hi, band;
            ink = ink < 0 ? 0 : ink > 1 ? 1 : ink; if (abs(e[3] - w[3]) > 30 || abs(s[3] - n[3]) > 30) ink = 1;
            for (c = 0; c < 3; c++) o[c] = (o[c] * 2 + n[c] + s[c] + w[c] + e[c]) / 6;
            hi = o[0] > o[1] ? o[0] : o[1]; if (o[2] > hi) hi = o[2];
            band = ((int)(hi / 64) + 0.75f) * 64; if (band > 255) band = 255; l = luma(o); if (hi < 5) hi = 5;
            for (c = 0; c < 3; c++) { float v = l + (o[c] - l) * 1.35f; v = v < 0 ? 0 : v > 255 ? 255 : v; o[c] = v * band / hi; if (o[c] > 255) o[c] = 255; o[c] *= 1 - ink; }
        } else if (style && style < 4) { static const float tint[4][3] = { { 0 }, { 1, 1, 1 }, { 0.25f, 1, 0.35f }, { 1, 0.7f, 0.15f } }; l = luma(o); for (c = 0; c < 3; c++) o[c] = l * tint[style][c]; }
        for (c = 0; c < 3; c++) t[c] = clip8(k > 0 ? o[c] + (t[c] - o[c]) * k : o[c]);
    }
}
static void finish_row(int y) {                    /* trail to out */
    static const signed char near_[3][3][2] = { { { 0, 0 } }, { { -1, 0 }, { 1, 0 }, { 2, 0 } }, { { 1, 0 }, { 0, 1 }, { 1, 1 } } };
    int x, i, k, filter = (int)LOOK(GS_LOOK_OUT); u8 *o = out[y];
    if (LOOK(GS_LOOK_STYLE) >= 5) { old_row(y, (int)LOOK(GS_LOOK_STYLE)); return; }
    for (x = 0; x < W; x++, o += 3) {
        const u8 *t = trail[y] + x * 3; int c[3], q[3];
        if (!LOOK(GS_LOOK_16BIT)) { for (i = 0; i < 3; i++) o[i] = bright[t[i]]; continue; }
        voodoo(t, x, y, c);
        { int sum[3], n[3]; for (i = 0; i < 3; i++) { sum[i] = c[i]; n[i] = 1; }
          for (k = 0; k < 3 && filter; k++) { int X = x + near_[filter][k][0], Y = y + near_[filter][k][1]; if (X < 0) X = 0; if (X >= W) X = W - 1; if (Y >= H) Y = H - 1;
              voodoo(trail[Y] + X * 3, X, Y, q); for (i = 0; i < 3; i++) if (abs(q[i] - c[i]) <= (i == 1 ? 2 : 1)) { sum[i] += q[i]; n[i]++; } }
          for (i = 0; i < 3; i++) o[i] = bright[(int)((long)sum[i] * 255 / ((long)n[i] * (i == 1 ? 63 : 31)))]; }
    }
}

int scene_work(void) {
    int y, x;
    switch (phase) {
    case 0:
        if (!row) aim(now - frames * 0.09f);
        y = row; trace_row(y);
        if (++row == H) { row = 0; phase = 1; }
        if (shown) return -2;
        for (x = 0; x < W; x++) { out[y][x * 3] = raw[y][x * 4]; out[y][x * 3 + 1] = raw[y][x * 4 + 1]; out[y][x * 3 + 2] = raw[y][x * 4 + 2]; }     /* the very first picture appears as it is made */
        return y;
    case 1: if (LOOK(GS_LOOK_BLOOM)) make_glow(); phase = 2; row = 0; return -2;
    case 2:
        /* The output filter looks one row down, so the rows are mixed one ahead. */
        if (!row) mix_row(0);
        if (row + 1 < H) mix_row(row + 1);
        y = row; if (!frames) finish_row(y);
        if (++row < H) return frames ? -2 : y;
        have_trail = LOOK(GS_LOOK_BLUR) != 0; shown = 1;
        if (frames) { frames--; restart(); return -2; }
        phase = 3; return y;
    }
    return -1;
}
