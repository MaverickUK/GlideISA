// A test scene in the style of a Glide game: w-buffer, mipmaps, table fog, blending, 4444 and paletted textures.
#include "demo.h"
#include <math.h>
#define W 640
#define H 480
enum { T_FLOOR = 0, T_CRATE = 0x40000, T_GLOW = 0x60000, T_LOGO = 0x70000 };
typedef struct { float x, y, z; } v3;
typedef struct { float x, y, z, s, t; uint32_t c; } cv;     // camera space
static float cam_y = 1.6f, focal = 420;

static uint32_t mix(float r, float g, float b, float a) {
    int q[4]; float f[4] = { r, g, b, a };
    for (int i = 0; i < 4; i++) q[i] = f[i] < 0 ? 0 : f[i] > 1 ? 255 : (int)(f[i] * 255);
    return (uint32_t)q[3] << 24 | (uint32_t)q[0] << 16 | (uint32_t)q[1] << 8 | (uint32_t)q[2];
}
static float noise(int x, int y) { uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u; h = (h ^ h >> 13) * 1274126177u; return (h >> 16 & 255) / 255.0f; }

static uint16_t to565(float r, float g, float b) { return (uint16_t)((int)(r * 31) << 11 | (int)(g * 63) << 5 | (int)(b * 31)); }
static void floor_tex(gs_t *g) {                             // RGB565, every level
    static uint16_t t[2 * 256 * 256]; uint32_t n = 0;
    for (int size = 256; size >= 1; size >>= 1) {
        for (int y = 0; y < size; y++) for (int x = 0; x < size; x++) {
            float u = (x + 0.5f) / size, v = (y + 0.5f) / size, k = 0.75f + 0.25f * noise(x * 256 / size, y * 256 / size);
            float gu = fmodf(u * 2, 1), gv = fmodf(v * 2, 1), edge = 0.035f;
            int dark = ((int)(u * 2) + (int)(v * 2)) & 1;
            if (size <= 8) t[n++] = to565(0.34f, 0.36f, 0.42f);
            else if (gu < edge || gv < edge) t[n++] = to565(0.12f, 0.12f, 0.14f);
            else t[n++] = dark ? to565(0.24f * k, 0.28f * k, 0.40f * k) : to565(0.56f * k, 0.54f * k, 0.52f * k);
        }
        n = (n + 1) & ~1u;
    }
    gs_mem(g, GS_TEXMEM, T_FLOOR, t, n * 2);
}
static void crate_tex(gs_t *g) {                             // P_8, every level
    static uint8_t t[2 * 128 * 128]; uint32_t n = 0;
    gs_cmd(g, GS_PALETTE, 0, 256);
    for (int i = 0; i < 256; i++) gs_w(g, mix(i / 255.0f, i / 255.0f * 0.68f, i / 255.0f * 0.38f, 0));
    for (int size = 128; size >= 1; size >>= 1) {
        for (int y = 0; y < size; y++) for (int x = 0; x < size; x++) {
            float u = (x + 0.5f) / size, v = (y + 0.5f) / size, l = 0.55f + 0.12f * noise(x * 128 / size, y * 128 / size / 9);
            float e = fminf(fminf(u, 1 - u), fminf(v, 1 - v)), d = fminf(fabsf(u - v), fabsf(u + v - 1));
            if (fmodf(v * 5, 1) < 0.07f) l *= 0.55f;
            if (d < 0.07f) l = 0.78f; else if (d < 0.09f) l *= 0.5f;
            if (e < 0.10f) l = 0.88f; else if (e < 0.125f) l *= 0.45f;
            t[n++] = (uint8_t)(l * 255);
        }
        n = (n + 3) & ~3u;
    }
    gs_mem(g, GS_TEXMEM, T_CRATE, t, n);
}
static void glow_tex(gs_t *g) {                              // ARGB4444, 64x64, one level
    static uint16_t t[64 * 64];
    for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) {
        float dx = (x - 31.5f) / 32, dy = (y - 31.5f) / 32, a = 1 - sqrtf(dx * dx + dy * dy);
        a = a < 0 ? 0 : a * a;
        t[y * 64 + x] = (uint16_t)((int)(a * 15) << 12 | 0xfff);
    }
    gs_mem(g, GS_TEXMEM, T_GLOW, t, sizeof t);
}

static uint8_t fog_entry(int i) { float w = powf(2, 3 + (float)(i >> 2)) / (float)(8 - (i & 3)), f = 1 - expf(-w * 0.055f); return (uint8_t)(f * 255); }

void demo_setup(gs_t *g) {
    gs_hello(g, W, H);
    floor_tex(g); crate_tex(g); glow_tex(g);
    uint8_t fog[64];
    for (int i = 0; i < 64; i++) fog[i] = fog_entry(i);
    gs_cmd(g, GS_FOGTABLE, 0, 16); memcpy(gs_room(g, 16), fog, 64);
}

static uint32_t *put(uint32_t *p, const cv *v) {             // xy, colour, 1/w, packed st: 16 bytes
    float w = 1 / v->z;
    *p++ = (uint32_t)GS_XY(W / 2 + v->x * focal * w, H * 0.42f - v->y * focal * w);
    *p++ = v->c; *p++ = gs_f(w);
    *p++ = ((uint32_t)(int)(v->s * 16) & 0xffff) | (uint32_t)(int)(v->t * 16) << 16;
    return p;
}
#define FMT (GS_V_COLOR | GS_V_OOW | GS_V_ST16)
static void poly(gs_t *g, const cv *in, int n) {             // near clip, then a fan
    cv o[10]; int m = 0; const float near = 1.6f;
    for (int i = 0; i < n; i++) {
        const cv *a = &in[i], *b = &in[(i + 1) % n];
        if (a->z >= near) o[m++] = *a;
        if ((a->z >= near) != (b->z >= near)) {
            float k = (near - a->z) / (b->z - a->z);
            o[m] = *a; o[m].x += (b->x - a->x) * k; o[m].y += (b->y - a->y) * k; o[m].z = near;
            o[m].s += (b->s - a->s) * k; o[m].t += (b->t - a->t) * k; m++;
        }
    }
    float x0 = 1e9f, x1 = -1e9f;                            // skip what is far off to the side: xy is 12.4
    for (int i = 0; i < m; i++) { float x = o[i].x * focal / o[i].z; if (x < x0) x0 = x; if (x > x1) x1 = x; if (fabsf(x) > 1600 || fabsf(o[i].y * focal / o[i].z) > 1500) return; }
    if (m < 3 || x1 < -W / 2 || x0 > W / 2) return;
    gs_cmd(g, GS_TRIS, FMT | GS_P_FAN, m * 4);
    uint32_t *p = gs_room(g, (size_t)m * 4);
    for (int i = 0; i < m; i++) p = put(p, &o[i]);
}

static void texture(gs_t *g, uint32_t addr, uint32_t fmt, uint32_t mode) {
    gs_cmd(g, GS_STATE, GS_R_TEXADDR, 3); gs_w(g, addr); gs_w(g, fmt); gs_w(g, mode);
}

void demo_frame(gs_t *g, int frame) {
    float t = frame / 60.0f, ang = t * 0.35f, ca = cosf(ang), sa = sinf(ang);
    const uint32_t sky = 0xff8a93b8;
    gs_state(g, GS_R_DEPTH, gs_depth(2, 1, 1, 0));           // w-buffer, less, write
    gs_state(g, GS_R_BLEND, gs_blend(4, 0, 4, 0));
    gs_clear(g, sky, 0xffff);
    gs_state(g, GS_R_COLORCOMBINE, gs_combine(3, 1, 0, 1, 0)); // texture x vertex colour
    gs_cmd(g, GS_STATE, GS_R_FOGMODE, 2); gs_w(g, 2); gs_w(g, sky);
    texture(g, T_FLOOR, gs_texfmt(0xa, 8, 0, 3), 3 | 1 << 4);
    for (int j = -10; j < 10; j++) for (int i = -10; i < 10; i++) {
        static const int q[4][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
        cv v[4];
        for (int k = 0; k < 4; k++) {
            float x = (i + q[k][0]) * 2.0f, z = (j + q[k][1]) * 2.0f, d = sqrtf(x * x + z * z);
            v[k] = (cv){ x * ca - z * sa, -cam_y, x * sa + z * ca + 9, q[k][0] * 256.0f, q[k][1] * 256.0f, mix(1.15f - d * 0.03f, 1.1f - d * 0.03f, 1.0f - d * 0.02f, 1) };
        }
        poly(g, v, 4);
    }
    texture(g, T_CRATE, gs_texfmt(0x5, 8, 1, 3), 3 | 1 << 4 | 3 << 2);
    static const int face[6][4] = { { 0, 1, 3, 2 }, { 5, 4, 6, 7 }, { 4, 0, 2, 6 }, { 1, 5, 7, 3 }, { 2, 3, 7, 6 }, { 4, 5, 1, 0 } };
    static const float light[6] = { 0.72f, 0.72f, 0.5f, 0.92f, 1.0f, 0.3f };
    for (int n = 0; n < 7; n++) {
        float r = n ? 4.6f : 0, a = n * 1.0472f, s = n ? 0.75f : 1.15f, spin = n ? t * (0.5f + n * 0.13f) : -t * 0.8f, y = n ? 0.75f : 1.5f + 0.25f * sinf(t * 2);
        float cx = r * cosf(a), cz = r * sinf(a), c1 = cosf(spin), s1 = sinf(spin);
        v3 p[8];
        for (int i = 0; i < 8; i++) {
            float x = (i & 1 ? s : -s), yy = (i & 2 ? s : -s), z = (i & 4 ? s : -s);
            float wx = cx + x * c1 - z * s1, wz = cz + x * s1 + z * c1;
            p[i] = (v3){ wx * ca - wz * sa, y + yy - cam_y, wx * sa + wz * ca + 9 };
        }
        for (int f = 0; f < 6; f++) {
            static const float st[4][2] = { { 0, 256 }, { 256, 256 }, { 256, 0 }, { 0, 0 } };
            cv v[4]; float k = light[f];
            for (int i = 0; i < 4; i++) { v3 q = p[face[f][i]]; v[i] = (cv){ q.x, q.y, q.z, st[i][0], st[i][1], mix(k, k, k, 1) }; }
            poly(g, v, 4);
        }
    }
    // Additive glows: tested against the depth buffer but not written to it.
    gs_state(g, GS_R_DEPTH, gs_depth(2, 1, 0, 0));
    gs_state(g, GS_R_BLEND, gs_blend(1, 4, 4, 0));
    gs_state(g, GS_R_ALPHACOMBINE, gs_combine(3, 8, 0, 1, 0));
    gs_state(g, GS_R_FOGMODE, 0);
    texture(g, T_GLOW, gs_texfmt(0xc, 2, 2, 3), 3 | 3 << 2);
    for (int n = 0; n < 24; n++) {
        float a = n * 0.2618f + t * 1.3f, r = 2.4f, x = r * cosf(a), z = r * sinf(a), y = 1.5f + 0.8f * sinf(a * 3 + t), s = 0.28f;
        float vx = x * ca - z * sa, vy = y - cam_y, vz = x * sa + z * ca + 9;
        uint32_t c = mix(0.5f + 0.5f * cosf(n * 0.52f), 0.5f + 0.5f * cosf(n * 0.52f + 2.1f), 0.5f + 0.5f * cosf(n * 0.52f + 4.2f), 1);
        cv v[4] = { { vx - s, vy - s, vz, 0, 0, c }, { vx + s, vy - s, vz, 256, 0, c }, { vx + s, vy + s, vz, 256, 256, c }, { vx - s, vy + s, vz, 0, 256, c } };
        poly(g, v, 4);
    }
    gs_state(g, GS_R_ALPHACOMBINE, gs_combine(1, 0, 0, 0, 0));
    gs_swap(g, 1);
}

void bench_frame(gs_t *g, int kind, int amount, int frame) {
    gs_state(g, GS_R_DEPTH, gs_depth(2, 1, 1, 0));
    gs_state(g, GS_R_BLEND, gs_blend(4, 0, 4, 0));
    gs_clear(g, 0xff202028, 0xffff);
    gs_state(g, GS_R_COLORCOMBINE, gs_combine(3, 1, 0, 1, 0));
    gs_cmd(g, GS_STATE, GS_R_FOGMODE, 2); gs_w(g, 2); gs_w(g, 0xff8a93b8);
    if (kind == BENCH_UPLOAD) {                              // amount = 256x256 RGB565 textures changed per frame
        static uint16_t t[256 * 256];
        for (int i = 0; i < 65536; i++) t[i] = (uint16_t)(i + frame * 77);
        for (int k = 0; k < amount; k++) gs_mem(g, GS_TEXMEM, 0x100000 + (uint32_t)k * 0x20000, t, sizeof t);
    }
    texture(g, T_FLOOR, gs_texfmt(0xa, 8, 0, 3), 3 | 1 << 4);
    if (kind == BENCH_TRIS) {                                // separate triangles covering the screen about twice
        int cols = (int)sqrtf(amount / 2.0f * 1.33f) + 1, rows = amount / 2 / cols + 1, left = amount;
        float cw = (float)W / cols * 1.41f, ch = (float)H / rows * 1.41f;
        while (left > 0) {
            int n = left > 5000 ? 5000 : left;
            gs_cmd(g, GS_TRIS, FMT, n * 12);
            for (int i = 0; i < n; i++) {
                int q = (amount - left + i), cell = q / 2, x = cell % cols, y = cell / cols, odd = q & 1;
                float px = x * (float)W / cols + sinf(frame * 0.05f) * 3, py = y * (float)H / rows, w = 0.05f + 0.9f * noise(cell, 3);
                static const float c[2][3][2] = { { { 0, 0 }, { 1, 0 }, { 0, 1 } }, { { 1, 0 }, { 1, 1 }, { 0, 1 } } };
                uint32_t *p = gs_room(g, 12);
                for (int k = 0; k < 3; k++) {
                    *p++ = (uint32_t)GS_XY(px + c[odd][k][0] * cw, py + c[odd][k][1] * ch); *p++ = 0xffc0c0c0 + (uint32_t)(k * 0x101010); *p++ = gs_f(w);
                    *p++ = (uint32_t)(c[odd][k][0] * 128 * 16) | (uint32_t)(c[odd][k][1] * 128 * 16) << 16;
                }
            }
            left -= n;
        }
    } else {
        if (kind == BENCH_FILL) { gs_state(g, GS_R_BLEND, gs_blend(1, 5, 4, 0)); gs_state(g, GS_R_DEPTH, gs_depth(0, 7, 0, 0)); }
        for (int k = 0; k < amount; k++) {                   // whole-screen quads
            if (kind == BENCH_UPLOAD) texture(g, 0x100000 + (uint32_t)k * 0x20000, gs_texfmt(0xa, 0, 0, 3), 3);
            gs_cmd(g, GS_TRIS, FMT | GS_P_STRIP, 16);
            static const float c[4][2] = { { 0, 0 }, { 1, 0 }, { 0, 1 }, { 1, 1 } };
            for (int i = 0; i < 4; i++) { gs_w(g, (uint32_t)GS_XY(c[i][0] * W, c[i][1] * H)); gs_w(g, 0x80ffffffu); gs_w(g, gs_f(0.5f));
                gs_w(g, (uint32_t)(c[i][0] * 640 * 16) | (uint32_t)(c[i][1] * 480 * 16) << 16); }
        }
    }
    gs_swap(g, 0);
}
