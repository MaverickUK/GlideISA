// A frame half-way between two others, made from their triangles and not from their pictures.
// A Glide game sends corners as x, y and 1/w. (x w, y w, w) is then the corner in space, seen from the camera, up to the shape of the lens.
// Between two frames, everything that stands still is moved by one and the same affine map, whatever the lens is. We find it from corners
// that are in both frames (they have the same place on the same texture), take its square root, and move everything by that.
// Things that move by themselves are matched corner by corner, and put half-way.
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "lab.h"
typedef struct { uint32_t key; int first, next; } tri_t;
static int q(float v) { return (int)floorf(v * 4096 + 0.5f); }
static uint32_t mixin(uint32_t h, uint32_t v) { h = (h ^ v) * 0x9E3779B1u; return h ^ h >> 15; }
static uint32_t tri_key(const batch_t *b, const vert_t *v) {
    uint32_t h = mixin(b->reg[13], b->reg[14] & 0x7ff0f);
    // The driver moves large s and t by whole repeats, not the same in every frame: so counted from the first corner's repeat.
    int s0 = q(v[0].s / v[0].oow) & ~4095, t0 = q(v[0].t / v[0].oow) & ~4095;
    for (int i = 0; i < 3; i++) { h = mixin(h, (uint32_t)(q(v[i].s / v[i].oow) - s0)); h = mixin(h, (uint32_t)(q(v[i].t / v[i].oow) - t0)); if (b->reg[17]) { h = mixin(h, (uint32_t)q(v[i].s1 / v[i].oow)); h = mixin(h, (uint32_t)q(v[i].t1 / v[i].oow)); } }
    return h;
}
typedef struct { double x, y, w; } pt_t;
typedef struct { double x, y, w; } seen_t;               // the same corner on the screen, with its distance
typedef struct { pt_t p, o; double w; } pair_t;          // a corner in this frame and in the last, and how much it counts
static pt_t space(const vert_t *v) { double w = 1.0 / v->oow; return (pt_t){ (v->x - 320) / 320 * w, (v->y - 240) / 320 * w, w }; }
static double off(const double m[4][4], pt_t b, pt_t a, float *px) {        // how far a is from where the map puts b, in pixels
    double x = m[0][0] * b.x + m[0][1] * b.y + m[0][2] * b.w + m[0][3], y = m[1][0] * b.x + m[1][1] * b.y + m[1][2] * b.w + m[1][3], w = m[2][0] * b.x + m[2][1] * b.y + m[2][2] * b.w + m[2][3];
    if (w < 1e-3) return 1e9;
    double dx = (x / w - a.x / a.w) * 320, dy = (y / w - a.y / a.w) * 320, dz = (w - a.w) / a.w * 200; if (px) *px = (float)sqrt(dx * dx + dy * dy); return sqrt(dx * dx + dy * dy + dz * dz);
}
static pt_t moved(const double m[4][4], pt_t p) { return (pt_t){ m[0][0] * p.x + m[0][1] * p.y + m[0][2] * p.w + m[0][3], m[1][0] * p.x + m[1][1] * p.y + m[1][2] * p.w + m[1][3], m[2][0] * p.x + m[2][1] * p.y + m[2][2] * p.w + m[2][3] }; }
static seen_t seen(pt_t p) { return (seen_t){ p.x / p.w, p.y / p.w, p.w }; }
// off() for corners already on the screen. Anything over the limit may come back as 1e9: most candidates go at the first line.
static double gap(const seen_t *b, const seen_t *a, double limit) {
    if (b->w < 1e-3) return 1e9;
    double dx = (b->x - a->x) * 320; if (dx > limit || dx < -limit) return 1e9;
    double dy = (b->y - a->y) * 320; if (dy > limit || dy < -limit) return 1e9;
    double dz = (b->w - a->w) / a->w * 200; return sqrt(dx * dx + dy * dy + dz * dz);
}
static bool solve(double a[4][7]) {                      // 4 unknowns, 3 right hand sides
    for (int i = 0; i < 4; i++) {
        int p = i; for (int r = i + 1; r < 4; r++) if (fabs(a[r][i]) > fabs(a[p][i])) p = r;
        if (fabs(a[p][i]) < 1e-9) return false;
        for (int c = 0; c < 7; c++) { double t = a[i][c]; a[i][c] = a[p][c]; a[p][c] = t; }
        for (int r = 0; r < 4; r++) if (r != i) { double k = a[r][i] / a[i][i]; for (int c = i; c < 7; c++) a[r][c] -= k * a[i][c]; }
    }
    return true;
}
static bool invert(const double m[4][4], double o[4][4]) {
    double a[4][8]; for (int i = 0; i < 4; i++) for (int j = 0; j < 8; j++) a[i][j] = j < 4 ? m[i][j] : j - 4 == i;
    for (int i = 0; i < 4; i++) { int p = i; for (int r = i + 1; r < 4; r++) if (fabs(a[r][i]) > fabs(a[p][i])) p = r; if (fabs(a[p][i]) < 1e-12) return false;
        for (int c = 0; c < 8; c++) { double t = a[i][c]; a[i][c] = a[p][c]; a[p][c] = t; } double d = a[i][i]; for (int c = 0; c < 8; c++) a[i][c] /= d;
        for (int r = 0; r < 4; r++) if (r != i) { double k = a[r][i]; for (int c = 0; c < 8; c++) a[r][c] -= k * a[i][c]; } }
    for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) o[i][j] = a[i][j + 4];
    return true;
}
static bool root(const double m[4][4], double y[4][4]) {  // Denman and Beavers
    double z[4][4] = { { 1, 0, 0, 0 }, { 0, 1, 0, 0 }, { 0, 0, 1, 0 }, { 0, 0, 0, 1 } }, yi[4][4], zi[4][4]; memcpy(y, m, sizeof z);
    for (int k = 0; k < 12; k++) { if (!invert((const double (*)[4])y, yi) || !invert((const double (*)[4])z, zi)) return false; for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) { y[i][j] = (y[i][j] + zi[i][j]) / 2; z[i][j] = (z[i][j] + yi[i][j]) / 2; } }
    return isfinite(y[0][0]) && fabs(y[0][0] - 1) < 0.6;
}
#define HASH 16384
static bool is_wall(const batch_t *b) { return b->reg[17] && (b->reg[2] & 0xf07) > 1; }       // two textures: the world, not a thing in it
static void put(vert_t *v, pt_t p, pt_t o) {
    float k = (float)(p.w / o.w); v->x = (float)(o.x / o.w * 320 + 320); v->y = (float)(o.y / o.w * 320 + 240);
    v->oow *= k; v->fogw *= k; v->s *= k; v->t *= k; v->s1 *= k; v->t1 *= k; v->z = 1 - (1 - v->z) * k; if (v->z < 0) v->z = 0;
}
between_t between_make(const frame_t *a, const frame_t *b, vert_t *out, vert_t *out_a) {
    static tri_t *at; static int room; static int head[HASH]; static int *match; static int mroom;
    static pt_t *pa, *pb; static seen_t *sa; static int aroom, broom; static pair_t *pair;         // every corner in space, worked out once
    between_t r = { 0 }; int na = 0;
    if (room < a->nv / 3 + 1) at = realloc(at, (size_t)(room = a->nv / 3 + 1000) * sizeof *at);
    if (mroom < b->nv / 3 + 1) match = realloc(match, (size_t)(mroom = b->nv / 3 + 1000) * sizeof *match);
    if (aroom < a->nv) pa = realloc(pa, (size_t)(aroom = a->nv + 3000) * sizeof *pa), sa = realloc(sa, (size_t)aroom * sizeof *sa);
    if (broom < b->nv) { pb = realloc(pb, (size_t)(broom = b->nv + 3000) * sizeof *pb); pair = realloc(pair, (size_t)broom * sizeof *pair); }
    for (int i = 0; i < a->nb; i++) if (!a->b[i].flat) for (int k = a->b[i].first; k < a->b[i].first + a->b[i].n; k++) { pa[k] = space(&a->v[k]); sa[k] = seen(pa[k]); }
    for (int i = 0; i < b->nb; i++) if (!b->b[i].flat) for (int k = b->b[i].first; k < b->b[i].first + b->b[i].n; k++) pb[k] = space(&b->v[k]);
    memset(head, -1, sizeof head); memcpy(out, b->v, (size_t)b->nv * sizeof *out);
    for (int i = 0; i < a->nb; i++) if (!a->b[i].flat && a->b[i].mode == 4) for (int k = 0; k + 2 < a->b[i].n; k += 3) {
        const vert_t *v = a->v + a->b[i].first + k; uint32_t h = tri_key(&a->b[i], v);
        at[na] = (tri_t){ h, a->b[i].first + k, head[h % HASH] }; head[h % HASH] = na++;
    }
    double m[4][4] = { { 1, 0, 0, 0 }, { 0, 1, 0, 0 }, { 0, 0, 1, 0 }, { 0, 0, 0, 1 } }, half[4][4], back[4][4]; bool have = false;
  for (int round = 0; round < 2; round++) {
    // The triangle of the other frame with the same corners on the same texture. If there are several, the one nearest to where the
    // camera's movement would have put it, which is only known the second time.
    r.tris = r.matched = 0;
    for (int i = 0; i < b->nb; i++) for (int k = 0; k + 2 < b->b[i].n; k += 3) {
        int f = b->b[i].first + k; match[f / 3] = -1; if (b->b[i].flat || b->b[i].mode != 4) continue;
        const vert_t *v = b->v + f; uint32_t h = tri_key(&b->b[i], v); double best = round ? 90 : 200; r.tris++;
        bool gun = v[0].oow > 1 / 40.0f; seen_t there[3], here[3];               // the player's gun goes along with the camera
        for (int c = 0; c < 3; c++) { there[c] = seen(moved((const double (*)[4])m, pb[f + c])); here[c] = seen(pb[f + c]); }
        for (int t = head[h % HASH]; t >= 0; t = at[t].next) if (at[t].key == h) {
            double d = 0, d2 = 0; const seen_t *o = &sa[at[t].first];
            for (int c = 0; c < 3 && d < best; c++) { double e = gap(&there[c], &o[c], best); if (e > d) d = e; }
            if (gun) { for (int c = 0; c < 3 && d2 * 0.4 < best; c++) { double e = gap(&here[c], &o[c], best * 2.6); if (e > d2) d2 = e; } if (d2 * 0.4 < d) d = d2 * 0.4; }
            if (d < best) { best = d; match[f / 3] = at[t].first; }
        }
        r.matched += match[f / 3] >= 0;
    }
    // The map that takes this frame's corners to the last one's. Corners that do not fit count for less each time round: they move by themselves.
    int pairs = 0;
    for (int i = 0; i < b->nb; i++) if (!b->b[i].flat) { bool wall = is_wall(&b->b[i]); for (int k = 0; k < b->b[i].n; k++) {
        int f = b->b[i].first + k, g = match[f / 3]; if (g < 0) continue;
        double w = 1 / (pb[f].w * pb[f].w + 1); if (!wall) w *= 0.02;            // walls count for much more
        pair[pairs++] = (pair_t){ pb[f], pa[g + k % 3], w };
    } }
    // The camera's movement is only 12 numbers: a share of the corners, from all over the scene, tells as much as all of them.
    int some = pairs / 1500 + 1; if (some % 3 == 0) some++;        // not always the same corner of a triangle
    for (int pass = 0; pass < 8; pass++) {
        double n[4][7] = { { 0 } }; int used = 0;
        for (int i = 0; i < pairs; i += some) {
            pt_t p = pair[i].p, o = pair[i].o; double w = pair[i].w;
            if (have) { double e = off((const double (*)[4])m, p, o, NULL), c = pass < 4 ? 8 : 1.5; w *= 1 / (1 + e * e * e * e / (c * c * c * c)); if (e < c) used++; } 
            double c[7] = { p.x, p.y, p.w, 1, o.x, o.y, o.w }; for (int x = 0; x < 4; x++) for (int y = x; y < 7; y++) n[x][y] += c[x] * c[y] * w;
        }
        for (int x = 0; x < 4; x++) { for (int y = 0; y < x; y++) n[x][y] = n[y][x]; n[x][x] *= 1 + 1e-9; }
        if (!solve(n)) break;
        for (int x = 0; x < 3; x++) for (int y = 0; y < 4; y++) m[x][y] = n[y][4 + x] / n[y][y];
        have = true; r.used = used;
    }
    if (!have) return r;
  }
    if (!have || r.used < 30 || !root((const double (*)[4])m, half) || !invert((const double (*)[4])half, back)) return r;
    r.good = true; double sum = 0; int cnt = 0;
    // Where each corner goes. Things that move by themselves come first: they show their loose corners the way.
    static struct { float x, y, w; double dx, dy, dw; } way[4000];
    for (int from = 0, to; from < b->nb; from = to) {
        for (to = from + 1; to < b->nb && !b->b[from].flat && !b->b[to].flat && b->b[to].reg[13] == b->b[from].reg[13] && b->b[to].reg[17] == b->b[from].reg[17]; to++) {}       // batches with one texture: one thing
        if (b->b[from].flat) continue;
        int nway = 0; bool wall = is_wall(&b->b[from]);
        for (int pass = 0; pass < 2; pass++) for (int i = from; i < to; i++) for (int k = 0; k + 2 < b->b[i].n; k += 3) {
            int f = b->b[i].first + k, g = match[f / 3]; if ((g < 0) != pass) continue;
            pt_t p[3], o[3]; bool gone = false; double worst = 0;
            for (int j = 0; j < 3; j++) { p[j] = pb[f + j]; o[j] = moved((const double (*)[4])half, p[j]); if (g >= 0) { double e = off((const double (*)[4])m, p[j], pa[g + j], NULL); if (e > worst) worst = e; } }
            bool moves = worst > 1.5;
            if (g >= 0 && !moves) { sum += worst; cnt++; }
            r.moving += moves;
            for (int j = 0; j < 3; j++) {
                if (moves) { pt_t e = pa[g + j]; o[j] = (pt_t){ (p[j].x + e.x) / 2, (p[j].y + e.y) / 2, (p[j].w + e.w) / 2 }; }
                else if (g < 0 && !wall && nway) {       // as the nearest corner of the same thing that was found again
                    double best = 1e18; int n = 0; for (int q = 0; q < nway; q++) { double dx = way[q].x - p[j].x, d = dx * dx; if (d >= best) continue; double dy = way[q].y - p[j].y; d += dy * dy; if (d >= best) continue; double dw = way[q].w - p[j].w; d += dw * dw; if (d < best) { best = d; n = q; } }
                    if (best < p[j].w * p[j].w) { o[j].x += way[n].dx; o[j].y += way[n].dy; o[j].w += way[n].dw; }
                }
                if (g >= 0 && !wall && nway < 4000) { pt_t c = moved((const double (*)[4])half, p[j]); way[nway].x = (float)p[j].x; way[nway].y = (float)p[j].y; way[nway].w = (float)p[j].w; way[nway].dx = o[j].x - c.x; way[nway].dy = o[j].y - c.y; way[nway++].dw = o[j].w - c.w; }
                if (o[j].w < 0.5) gone = true;
            }
            if (gone) { out[f] = out[f + 1] = out[f + 2]; continue; }           // behind the camera: draw nothing
            for (int j = 0; j < 3; j++) put(&out[f + j], p[j], o[j]);
        }
    }
    // The last frame's world, moved on by half: seen only past the edges of this frame's.
    memcpy(out_a, a->v, (size_t)a->nv * sizeof *out_a);
    for (int i = 0; i < a->nb; i++) if (!a->b[i].flat) for (int k = 0; k + 2 < a->b[i].n; k += 3) {
        int f = a->b[i].first + k; const vert_t *c = &a->v[f];
        if (!is_wall(&a->b[i]) && (memcmp(c[0].c, c[1].c, 4) || memcmp(c[0].c, c[2].c, 4))) { out_a[f] = out_a[f + 1] = out_a[f + 2]; continue; }         // shaded: a monster or a gun
        pt_t p[3], o[3]; bool gone = false; for (int j = 0; j < 3; j++) { p[j] = pa[f + j]; o[j] = moved((const double (*)[4])back, p[j]); gone |= o[j].w < 0.5; }
        if (gone) { out_a[f] = out_a[f + 1] = out_a[f + 2]; continue; }
        for (int j = 0; j < 3; j++) { put(&out_a[f + j], p[j], o[j]); out_a[f + j].z = 1 - (1 - out_a[f + j].z) * 0.985f; }       // a little behind this frame's copy of the same wall
    }
    r.error = cnt ? (float)(sum / cnt) : 0;
    return r;
}
