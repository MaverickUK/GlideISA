// The experiments' sums, without a GPU: a frame between two others, and enlarged textures.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "lab.h"
static int checks, bad;
#define OK(c) do { checks++; if (!(c)) { bad++; if (bad < 20) printf("line %d: %s\n", __LINE__, #c); } } while (0)
static float rnd(float a, float b) { return a + (b - a) * (float)rand() / (float)RAND_MAX; }
static float world[300][3], st[300][4];
// The camera turned by yaw and moved to x, z; thing: how far the last 20 triangles have moved by themselves
static void view(frame_t *f, float yaw, float x, float z, float thing) {
    f->nb = 2; f->b = calloc(2, sizeof *f->b); f->nv = 300; f->v = calloc(300, sizeof *f->v);
    f->b[0] = (batch_t){ .first = 0, .n = 240, .mode = 4 }; f->b[0].reg[17] = 99; f->b[0].reg[2] = 3; f->b[1] = (batch_t){ .first = 240, .n = 60, .mode = 4 }; f->b[1].reg[13] = 7;
    for (int i = 0; i < 300; i++) {
        float wx = world[i][0] - x + (i >= 240 ? thing : 0), wy = world[i][1], wz = world[i][2] - z, c = cosf(yaw), s = sinf(yaw), vx = wx * c - wz * s, w = wx * s + wz * c; vert_t *v = &f->v[i];
        v->oow = v->fogw = 1 / w; v->x = roundf((320 + 300 * vx / w) * 16) / 16; v->y = roundf((210 + 290 * wy / w) * 16) / 16; v->z = 1 - v->oow; v->s = st[i][0] / w; v->t = st[i][1] / w; v->s1 = i < 240 ? st[i][2] / w : 0; v->t1 = i < 240 ? st[i][3] / w : 0;
    }
}
static void done(frame_t *f) { free(f->b); free(f->v); }
int main(void) {
    for (int i = 0; i < 300; i++) { world[i][0] = rnd(-150, 150); world[i][1] = rnd(-90, 90); world[i][2] = rnd(200, 600); for (int k = 0; k < 4; k++) st[i][k] = roundf(rnd(0, 4) * 4096) / 4096; }
    for (int turn = 0; turn < 6; turn++) {               // any lens, any middle of the screen: between_make is not told
        frame_t a, b, m; float y = 0.03f * (float)(turn - 2), x = 4.0f * (float)turn, z = 5; view(&a, 0, 0, 0, 0); view(&b, y, x, z, 8); view(&m, y / 2, x / 2, z / 2, 4);
        vert_t out[300], old[300]; between_t r = between_make(&a, &b, out, old); double worst = 0, sum = 0; OK(r.good); OK(r.matched == 100); OK(r.error < 0.5f);
        for (int i = 0; i < 300; i++) { double e = hypot(out[i].x - m.v[i].x, out[i].y - m.v[i].y), e2 = hypot(old[i].x - m.v[i].x, old[i].y - m.v[i].y); if (e > worst) worst = e; sum += e; if (i < 240) OK(e2 < 1.0); OK(fabsf(out[i].oow / m.v[i].oow - 1) < 0.02f); OK(fabsf(out[i].s / out[i].oow - st[i][0]) < 0.002f); }
        OK(worst < 1.2); OK(sum / 300 < 0.4); done(&a); done(&b); done(&m);
    }
    frame_t a, b; view(&a, 0, 0, 0, 0); view(&b, 0, 0, 0, 0); for (int i = 0; i < 300; i++) b.v[i].s += b.v[i].oow * 0.3f; vert_t o[300], p[300]; OK(!between_make(&a, &b, o, p).good); done(&a); done(&b);      // nothing to go by: say so
    static uint32_t in[64 * 32], out[256 * 128];
    for (int i = 0; i < 64 * 32; i++) in[i] = 0x80c04020; enlarge(in, 64, 32, 4, true, true, out); for (int i = 0; i < 256 * 128; i++) OK(out[i] == 0x80c04020);
    for (int i = 0; i < 64 * 32; i++) in[i] = (i % 64 + i / 64) % 32 < 16 ? 0xffffffff : 0xff000000;                 // a slanting edge must not become steps
    enlarge(in, 64, 32, 4, true, true, out); int grey = 0; for (int i = 0; i < 256 * 128; i++) { int v = out[i] & 255; grey += v > 40 && v < 215; OK((out[i] >> 24) == 255); } OK(grey > 256 * 128 / 40);
    uint64_t id = picture_id(in, 64, 32); in[5] ^= 1; OK(picture_id(in, 64, 32) != id);
    OK(pam_save("/tmp/test_lab.pam", in, 64, 32)); int w, h; uint32_t *l = pam_load("/tmp/test_lab.pam", &w, &h); OK(l && w == 64 && h == 32 && !memcmp(l, in, sizeof in)); free(l); remove("/tmp/test_lab.pam");
    static uint32_t some[3][64 * 32]; int left = 3, tries = 0;                     // in the background: the same pictures, a little later
    for (int k = 0; k < 3; k++) { for (int i = 0; i < 64 * 32; i++) some[k][i] = (uint32_t)rand(); OK(!enlarge_later((uint64_t)k + 1, some[k], 64, 32, 2)); OK(!enlarge_later((uint64_t)k + 1, some[k], 64, 32, 2)); }
    while (left && tries++ < 6000) { uint64_t d = enlarge_tick(); if (!d) { usleep(10000); continue; } left--; OK(d >= 1 && d <= 3); enlarge(some[d - 1], 64, 32, 2, true, true, out);
        for (int twice = 0; twice < 2; twice++) { uint32_t *r = enlarge_later(d, some[d - 1], 64, 32, 2); OK(r && !memcmp(r, out, 128 * 64 * 4)); free(r); } }
    OK(!left); OK(!enlarge_tick());
    for (int i = 0; i < 700; i++) { uint32_t p = (uint32_t)i, *q; uint32_t one[64]; for (int k = 0; k < 64; k++) one[k] = p * 77; free(enlarge_later((uint64_t)i + 100, one, 8, 8, 2)); for (tries = 0; !enlarge_tick() && tries < 5000; tries++) usleep(100); OK(tries < 5000); OK((q = enlarge_later((uint64_t)i + 100, one, 8, 8, 2)) && q[5] == p * 77); free(q); }      // more than there are places for
    printf("experiments: %s, %d checks, %d failed\n", bad ? "FAILED" : "ok", checks, bad); return bad > 0;
}
