// doomsim: how Doom could look on the Glide ISA card. A simulation, not a driver.
// Doom's own engine (id's released source, by way of doomgeneric) plays a recorded demo. Its software picture is kept to compare with. What the Pi would draw
// is drawn here with OpenGL ES 2, as on the Pi: the level as real 3D, with lamps, fireballs and gunfire that light the room and cast shadows.
//   doomsim -iwad doom.wad -live                  on the monitor, in real time: Doom's own loop of title pictures and demos
//   doomsim -iwad doom.wad -timedemo demo1 -lit 1 -from 100 -to 200 -out /tmp/f      -> /tmp/f_00100.ppm (ours) and /tmp/o_00100.ppm (the original)
// GPL-2.0-or-later, as it becomes part of Doom.
#include <GLES2/gl2.h>
#include <math.h>
#include <time.h>
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#undef true
#undef false
#include "doomstat.h"
#include "d_player.h"
#include "info.h"
#include "m_argv.h"
#include "p_local.h"
#include "r_local.h"
#include "w_wad.h"
#include "z_zone.h"
#include "i_video.h"
#include "doomgeneric.h"
#include "tune.h"
_Bool offscreen_open(int w, int h, unsigned *fbo); _Bool kms_open(int a, int b, int *w, int *h); void kms_present(int n); void *output_proc(const char *n);
extern int skyflatnum, skytexture, numflats, leveltime;
#define W 640
#define H 480
#define VH 403                                           // the 3D picture, above the status bar: 168 of 200 lines
#define NL 8
#define FACE 128                                         // a shadow picture: six of these for each light
#define MOST 6                                           // lights on one surface: the strongest. The page chooses how many, 3 to start with
#define F(x) ((float)(x) / 65536.0f)
typedef struct { float x, y, z; } v3;
static v3 V(float x, float y, float z) { return (v3){ x, y, z }; }
static v3 add(v3 a, v3 b, float k) { return V(a.x + b.x * k, a.y + b.y * k, a.z + b.z * k); }
static float dot(v3 a, v3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

// ------------------------------------------------------------ textures
typedef struct { GLuint id, bump; int w, h, left, top; float glow; } tex_t;
static tex_t *walls, *flats, *pics; static uint32_t pal[256]; static int nwall;
static char (*wallname)[9];
static int smooth_;
static GLuint upload(const uint32_t *px, int w, int h, int clamp) {
    GLuint t; glGenTextures(1, &t); glBindTexture(GL_TEXTURE_2D, t); glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    if (!clamp) glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, smooth_ ? GL_LINEAR : GL_NEAREST); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, clamp ? GL_LINEAR : GL_NEAREST_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, clamp ? GL_CLAMP_TO_EDGE : GL_REPEAT); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, clamp ? GL_CLAMP_TO_EDGE : GL_REPEAT); return t;
}
static GLuint bumps(const uint32_t *px, int w, int h) {                 // how the brightness changes across and down, worked out once instead of at every pixel
    uint32_t *o = malloc((size_t)(w * h) * 4); float *l = malloc((size_t)(w * h) * sizeof *l);
    for (int i = 0; i < w * h; i++) l[i] = ((float)(px[i] & 255) * .3f + (float)(px[i] >> 8 & 255) * .59f + (float)(px[i] >> 16 & 255) * .11f) / 255;
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { float a = l[y * w + (x + 1) % w] - l[y * w + (x + w - 1) % w], b = l[(y + 1) % h * w + x] - l[(y + h - 1) % h * w + x]; o[y * w + x] = 0xff000000u | (uint32_t)(128.5f + a * 127) | (uint32_t)(128.5f + b * 127) << 8; }
    GLuint t = upload(o, w, h, 0); free(o); free(l); return t;
}
static short s16(const byte *p) { return (short)(p[0] | p[1] << 8); }
static int s32(const byte *p) { return (int)((unsigned)p[0] | (unsigned)p[1] << 8 | (unsigned)p[2] << 16 | (unsigned)p[3] << 24); }
static void patch_into(uint32_t *px, int w, int h, const byte *p, int ox, int oy) {
    int pw = s16(p);
    for (int x = 0; x < pw; x++) {
        if (x + ox < 0 || x + ox >= w) continue;
        for (const byte *c = p + s32(p + 8 + x * 4); *c != 255; c += c[1] + 4) for (int y = 0; y < c[1]; y++) { int Y = c[0] + y + oy; if (Y >= 0 && Y < h) px[Y * w + x + ox] = pal[c[3 + y]]; }
    }
}
static tex_t *pic(int lump) {
    tex_t *t = &pics[lump]; if (t->id) return t;
    const byte *p = W_CacheLumpNum(lump, PU_CACHE); t->w = s16(p); t->h = s16(p + 2); t->left = s16(p + 4); t->top = s16(p + 6);
    uint32_t *px = calloc((size_t)(t->w * t->h), 4); patch_into(px, t->w, t->h, p, 0, 0); t->id = upload(px, t->w, t->h, 1); free(px); return t;
}
static void load_names(void) {
    const byte *pl = W_CacheLumpName("PLAYPAL", PU_CACHE); for (int i = 0; i < 256; i++) pal[i] = 0xff000000u | (uint32_t)pl[i * 3] | (uint32_t)pl[i * 3 + 1] << 8 | (uint32_t)pl[i * 3 + 2] << 16;
    pics = calloc(numlumps, sizeof *pics); flats = calloc(4096, sizeof *flats); walls = calloc(4096, sizeof *walls); wallname = calloc(4096, 9);
}
static int starts(const char *s, const char *list) { for (const char *p = list; *p;) { size_t n = strcspn(p, " "); if (!strncasecmp(s, p, n)) return 1; p += n; while (*p == ' ') p++; } return 0; }
static tex_t *wall(int n) {
    n = texturetranslation[n]; tex_t *t = &walls[n]; if (t->id) return t;
    const byte *d = W_CacheLumpName("TEXTURE1", PU_STATIC), *pn = W_CacheLumpName("PNAMES", PU_STATIC); int k = n, c = s32(d);
    if (k >= c) { k -= c; d = W_CacheLumpName("TEXTURE2", PU_STATIC); }
    d += s32(d + 4 + k * 4); memcpy(wallname[n], d, 8); t->w = s16(d + 12); t->h = s16(d + 14);
    uint32_t *px = calloc((size_t)(t->w * t->h), 4); int np = s16(d + 20);
    for (int i = 0; i < np; i++) { const byte *m = d + 22 + i * 10; char nm[9] = { 0 }; memcpy(nm, pn + 4 + s16(m + 4) * 8, 8); patch_into(px, t->w, t->h, W_CacheLumpName(nm, PU_CACHE), s16(m), s16(m + 2)); }
    t->glow = starts(wallname[n], "LITE FIRE") ? 1 : starts(wallname[n], "COMP PLANET SW1 SW2 EXIT") ? 0.5f : 0; t->id = upload(px, t->w, t->h, 0); t->bump = bumps(px, t->w, t->h); free(px); return t;
}
#define LAMPS "TLITE CEIL1_2 CEIL1_3 GRNLITE FLAT2 FLAT17 FLAT22 CEIL3_4 CEIL3_6 FLOOR1_7"
#define POOLS "NUKAGE LAVA SLIME"
static const char *flatname(int n) { static char s[9]; memcpy(s, lumpinfo[firstflat + n].name, 8); return s; }
static int is_lamp(int n) { const char *s = flatname(n); return starts(s, LAMPS) && !(starts(s, "FLAT2") && s[5] && strncasecmp(s, "FLAT22", 6)); }
static tex_t *flat(int n) {
    n = flattranslation[n]; tex_t *t = &flats[n]; if (t->id) return t;
    const byte *p = W_CacheLumpNum(firstflat + n, PU_CACHE); uint32_t px[4096]; for (int i = 0; i < 4096; i++) px[i] = pal[p[i]];
    t->w = t->h = 64; t->glow = is_lamp(n) ? 1 : starts(flatname(n), POOLS) ? 2 : 0; t->id = upload(px, 64, 64, 0); t->bump = bumps(px, 64, 64); return t;
}

// ------------------------------------------------------------ the level's floors, cut from its BSP tree
typedef struct { int first, n; } poly_t; static poly_t *polys; static float (*pts)[2]; static int npts, mpts;
static int cut(float (*p)[2], int n, float x, float y, float dx, float dy, float (*o)[2]) {        // keeps what is to the right of the line
    int k = 0;
    for (int i = 0; i < n; i++) {
        float *a = p[i], *b = p[(i + 1) % n], da = (a[0] - x) * dy - (a[1] - y) * dx, db = (b[0] - x) * dy - (b[1] - y) * dx;
        if (da >= 0) { o[k][0] = a[0]; o[k++][1] = a[1]; }
        if ((da > 0 && db < 0) || (da < 0 && db > 0)) { float t = da / (da - db); o[k][0] = a[0] + (b[0] - a[0]) * t; o[k++][1] = a[1] + (b[1] - a[1]) * t; }
    }
    return k;
}
static void carve(int nr, float (*p)[2], int n) {
    float a[128][2], b[128][2];
    if (n < 3 || n > 100) return;
    if (nr & NF_SUBSECTOR) {
        int s = nr == -1 ? 0 : nr & ~NF_SUBSECTOR; subsector_t *ss = &subsectors[s]; memcpy(a, p, sizeof(float[2]) * (size_t)n);
        for (int i = 0; i < ss->numlines; i++) { seg_t *g = &segs[ss->firstline + i]; float x = F(g->v1->x), y = F(g->v1->y); int k = cut(a, n, x, y, F(g->v2->x) - x, F(g->v2->y) - y, b); if (k < 3) continue; n = k; memcpy(a, b, sizeof(float[2]) * (size_t)n); }
        if (npts + n > mpts) pts = realloc(pts, sizeof *pts * (size_t)(mpts = (mpts + n) * 2));
        polys[s] = (poly_t){ npts, n }; memcpy(pts + npts, a, sizeof(float[2]) * (size_t)n); npts += n; return;
    }
    node_t *d = &nodes[nr]; float x = F(d->x), y = F(d->y), dx = F(d->dx), dy = F(d->dy);
    int k = cut(p, n, x, y, dx, dy, a); carve(d->children[0], a, k); k = cut(p, n, x, y, -dx, -dy, b); carve(d->children[1], b, k);
}

// ------------------------------------------------------------ lights
typedef struct { v3 at, rgb; float reach; const void *key; const mobj_t *own; int now; sector_t *by; int sort; } light_t;
static light_t fixed_[2048], all[4096]; static int nfixed, nall;
static struct { light_t l; float w; int on; } slot[NL];
static int sort_;                                       // the kind of light to add next, for the page
static void light(light_t *a, int *n, int max, v3 at, v3 rgb, float k, float reach, const void *key, const mobj_t *own, int now, sector_t *by) { if (*n < max) a[(*n)++] = (light_t){ at, V(rgb.x * k, rgb.y * k, rgb.z * k), reach, key, own, now, by, sort_ }; }
static void find_fixed(void) {
    nfixed = 0;
    typedef struct { float x, y, a; } cell; static cell c[64][64];
    for (int s = 0; s < numsectors; s++) for (int up = 0; up < 2; up++) {
        int f = up ? sectors[s].ceilingpic : sectors[s].floorpic, lamp = is_lamp(f), pool = !up && starts(flatname(f), POOLS); if (f == skyflatnum || !(lamp || pool)) continue;
        memset(c, 0, sizeof c); float size = pool ? 224 : 160;
        for (int i = 0; i < numsubsectors; i++) if (subsectors[i].sector == &sectors[s]) {
            float (*p)[2] = pts + polys[i].first;
            for (int k = 1; k + 1 < polys[i].n; k++) {
                float a = fabsf((p[k][0] - p[0][0]) * (p[k + 1][1] - p[0][1]) - (p[k + 1][0] - p[0][0]) * (p[k][1] - p[0][1])) / 2, x = (p[0][0] + p[k][0] + p[k + 1][0]) / 3, y = (p[0][1] + p[k][1] + p[k + 1][1]) / 3;
                cell *q = &c[(int)floorf(x / size) & 63][(int)floorf(y / size) & 63]; q->x += x * a; q->y += y * a; q->a += a;
            }
        }
        for (int i = 0; i < 4096; i++) { cell *q = &c[i / 64][i % 64]; if (q->a < 200) continue;
            float k = sqrtf(q->a) / 64; if (k > 1.6f) k = 1.6f;
            sort_ = pool ? K_POOL : K_LAMP; light(fixed_, &nfixed, 2048, V(q->x / q->a, q->y / q->a, up ? -8 : 8), pool ? (starts(flatname(f), "LAVA") ? V(1, 0.3f, 0.06f) : V(0.22f, 1, 0.14f)) : starts(flatname(f), "GRNLITE") ? V(.3f, 1, .4f) : V(1, 0.95f, 0.82f), (pool ? 0.9f : 1.9f) * k, pool ? 260 : 420, &fixed_[nfixed], NULL, 0, &sectors[s]); }
    }
    for (int i = 0; i < numlines; i++) for (int b = 0; b < 2; b++) { line_t *l = &lines[i]; if (l->sidenum[b] < 0) continue; side_t *d = &sides[l->sidenum[b]]; float len = hypotf(F(l->dx), F(l->dy));
        if (!d->midtexture || len > 200 || !starts((wall(d->midtexture), wallname[texturetranslation[d->midtexture]]), "LITE")) continue;
        float s = b ? -1 : 1, nx = F(l->dy) / len * s, ny = -F(l->dx) / len * s; const char *nm = wallname[texturetranslation[d->midtexture]];
        sort_ = K_LAMP; light(fixed_, &nfixed, 2048, V(F(l->v1->x) + F(l->dx) / 2 + nx * 10, F(l->v1->y) + F(l->dy) / 2 + ny * 10, 0), starts(nm, "LITEBLU") ? V(.35f, .5f, 1) : starts(nm, "LITERED") ? V(1, .2f, .1f) : V(1, .95f, .85f), 1.1f * sqrtf(len / 32), 320, &fixed_[nfixed], NULL, 2, d->sector); }
}
static void thing_light(mobj_t *m) {
    static const struct { int spr, from, to; float r, g, b, k, reach, up; } T[] = {
        { SPR_COLU, 0, 9, 1, .9f, .6f, 1.7f, 340, 42 }, { SPR_TLMP, 0, 9, .8f, .9f, 1, 1.8f, 360, 66 }, { SPR_TLP2, 0, 9, .8f, .9f, 1, 1.5f, 300, 48 }, { SPR_CAND, 0, 9, 1, .7f, .35f, .5f, 130, 14 }, { SPR_CBRA, 0, 9, 1, .7f, .35f, 1.5f, 320, 54 },
        { SPR_TBLU, 0, 9, .25f, .4f, 1, 2, 340, 80 }, { SPR_TGRN, 0, 9, .25f, 1, .3f, 1.8f, 340, 80 }, { SPR_TRED, 0, 9, 1, .32f, .12f, 2, 340, 80 }, { SPR_SMBT, 0, 9, .25f, .4f, 1, 1.6f, 280, 52 }, { SPR_SMGT, 0, 9, .25f, 1, .3f, 1.5f, 280, 52 }, { SPR_SMRT, 0, 9, 1, .32f, .12f, 1.6f, 280, 52 },
        { SPR_FCAN, 0, 9, 1, .55f, .2f, 1.8f, 340, 46 }, { SPR_CEYE, 0, 9, .3f, 1, .25f, .7f, 200, 40 }, { SPR_FSKU, 0, 9, 1, .5f, .2f, 1.3f, 280, 30 }, { SPR_BAL1, 0, 9, 1, .45f, .12f, 2.2f, 330, 6 }, { SPR_BAL2, 0, 9, .9f, .3f, .7f, 2.2f, 330, 6 }, { SPR_BAL7, 0, 9, .3f, 1, .25f, 2.2f, 330, 6 },
        { SPR_MISL, 0, 0, 1, .7f, .35f, 2, 300, 4 }, { SPR_MISL, 1, 3, 1, .6f, .22f, 5.5f, 560, 10 }, { SPR_BEXP, 2, 4, 1, .55f, .18f, 5.5f, 560, 24 }, { SPR_PLSS, 0, 9, .35f, .5f, 1, 1.8f, 280, 6 }, { SPR_PLSE, 0, 9, .35f, .5f, 1, 2, 280, 6 }, { SPR_BFS1, 0, 9, .3f, 1, .3f, 4, 560, 6 }, { SPR_BFE1, 0, 9, .3f, 1, .3f, 6, 760, 6 },
        { SPR_TFOG, 0, 9, .3f, 1, .4f, 1.8f, 320, 30 }, { SPR_SOUL, 0, 9, .35f, .45f, 1, 1, 220, 24 }, { SPR_MEGA, 0, 9, .7f, .6f, .8f, 1, 220, 24 }, { SPR_PINV, 0, 9, .4f, 1, .4f, 1, 220, 24 }, { SPR_BON1, 0, 9, .3f, .4f, 1, .22f, 80, 8 }, { SPR_BKEY, 1, 1, .3f, .4f, 1, .7f, 140, 10 }, { SPR_RKEY, 1, 1, 1, .2f, .15f, .7f, 140, 10 }, { SPR_YKEY, 1, 1, 1, .9f, .2f, .7f, 140, 10 },
        { SPR_SKUL, 0, 9, 1, .5f, .15f, 1.2f, 240, 30 }, { SPR_POSS, 5, 5, 1, .8f, .45f, 2.6f, 340, 36 }, { SPR_SPOS, 5, 5, 1, .8f, .45f, 3, 360, 36 }, { SPR_BAR1, 0, 9, .3f, 1, .2f, .28f, 110, 34 }, { SPR_PUFF, 0, 0, 1, .8f, .4f, .8f, 110, 0 } };
    int fr = m->frame & FF_FRAMEMASK;
    for (unsigned i = 0; i < sizeof T / sizeof *T; i++) if (T[i].spr == (int)m->sprite && fr >= T[i].from && fr <= T[i].to) {
        float k = T[i].k; int quick = (m->flags & (MF_MISSILE)) || T[i].k > 2.1f || m->sprite == SPR_PUFF;
        if (m->type >= MT_MISC29 && !quick && m->sprite != SPR_TLMP && m->sprite != SPR_TLP2 && m->sprite != SPR_COLU) k *= 0.9f + 0.1f * sinf((float)leveltime * 0.9f + (float)(m->x >> 18)) + 0.06f * sinf((float)leveltime * 2.3f);
        sort_ = i < 3 ? K_LAMP : i < 14 ? K_TORCH : i < 25 || i == 32 ? K_FIRE : i < 32 || i == 35 ? K_ITEM : K_GUN;      // by the order of the table
        light(all, &nall, 4096, V(F(m->x), F(m->y), F(m->z) + T[i].up), V(T[i].r, T[i].g, T[i].b), k, T[i].reach, m, m, quick, NULL); return; }
}
static v3 eye, fwd, side; static float ca, sa;
static int drawn_lights;
static void pick_lights(void) {
    nall = 0;
    for (int i = 0; i < nfixed; i++) { light_t l = fixed_[i]; float b = (float)l.by->lightlevel / 255; l.at.z += l.now == 2 ? (F(l.by->floorheight) + F(l.by->ceilingheight)) / 2 : l.at.z < 0 ? F(l.by->ceilingheight) : F(l.by->floorheight); l.now = 0; l.rgb = V(l.rgb.x * b, l.rgb.y * b, l.rgb.z * b); all[nall++] = l; }
    for (thinker_t *t = thinkercap.next; t != &thinkercap; t = t->next) if (t->function.acp1 == (actionf_p1)P_MobjThinker) thing_light((mobj_t *)t);
    player_t *p = &players[displayplayer]; static const int key = 0;
    sort_ = K_GUN; if (p->extralight) light(all, &nall, 4096, add(add(eye, fwd, 26), V(0, 0, 1), -10), V(1, .78f, .42f), 1.7f * (float)p->extralight, 420, &key, p->mo, 1, NULL);
    for (int i = 0; i < nall; i++) { v3 *c = &all[i].rgb; float k = tune[T_KINDS] >> all[i].sort & 1 ? (float)tune[T_BRIGHT] / 100 : 0, grey = (c->x + c->y + c->z) / 3, q = (float)tune[T_COLOUR] / 100;
        *c = V(fmaxf(grey + (c->x - grey) * q, 0) * k, fmaxf(grey + (c->y - grey) * q, 0) * k, fmaxf(grey + (c->z - grey) * q, 0) * k); }
    static float score[4096]; static char want[4096]; memset(want, 0, sizeof want);
    for (int i = 0; i < nall; i++) { v3 d = add(all[i].at, eye, -1); float a = dot(d, fwd), b = fabsf(dot(d, side)), r = all[i].reach, off = fmaxf(-a, (b - a) * 0.707f), l = sqrtf(dot(d, d)); score[i] = off > r * 0.8f ? 0 : fmaxf(all[i].rgb.x, all[i].rgb.y) * r / (l + 90) * (all[i].now ? 4 : 1); }
    for (int k = 0; k < NL; k++) { int b = -1; for (int i = 0; i < nall; i++) if (!want[i] && score[i] > 0.02f && (b < 0 || score[i] > score[b])) b = i; if (b >= 0) want[b] = 1; }
    for (int s = 0; s < NL; s++) { int f = -1; if (slot[s].w > 0 || slot[s].on) for (int i = 0; i < nall; i++) if (all[i].key == slot[s].l.key) { f = i; break; }
        slot[s].on = f >= 0 && want[f]; if (f >= 0) { slot[s].l = all[f]; want[f] = 0; } else if (slot[s].w > 0) slot[s].w -= 0.34f;
        slot[s].w = f < 0 ? fmaxf(slot[s].w, 0) : slot[s].on ? fminf(slot[s].w + 0.12f, 1) : fmaxf(slot[s].w - 0.12f, 0); }
    for (int i = 0; i < nall; i++) if (want[i]) { int s = -1; for (int k = 0; k < NL; k++) if (slot[k].w <= 0) { s = k; break; }
        if (s < 0 && all[i].now) for (int k = 0; k < NL; k++) if (!slot[k].l.now && (s < 0 || slot[k].w < slot[s].w)) s = k;
        if (s >= 0) { slot[s].l = all[i]; slot[s].on = 1; slot[s].w = all[i].now ? 1 : 0.12f; } }
}

// ------------------------------------------------------------ what is drawn this frame
typedef struct { float p[3], uv[2], n[3], e[4]; } vtx_t;   // e: the room's light, glow, height above the floor, and below the ceiling
typedef struct { tex_t *t; int first, n, kind; v3 lo, hi, mid, nrm; const mobj_t *own; float glow; } draw_t;     // kind: 0 solid, 1 with holes, 2 a thing, 3 sky, 4 a thing nearly not there
static vtx_t *vx; static int nvx, mvx; static draw_t *dr; static int ndr, mdr;
static void begin(tex_t *t, int kind) { if (ndr == mdr) dr = realloc(dr, sizeof *dr * (size_t)(mdr = mdr * 2 + 256)); dr[ndr++] = (draw_t){ t, nvx, 0, kind, V(1e9f, 1e9f, 1e9f), V(-1e9f, -1e9f, -1e9f), V(0, 0, 0), V(0, 0, 0), NULL, 0 }; }
static void put(v3 p, float u, float v, v3 n, float l, float glow, float lo, float hi) {
    if (nvx == mvx) vx = realloc(vx, sizeof *vx * (size_t)(mvx = mvx * 2 + 4096));
    vx[nvx++] = (vtx_t){ { p.x, p.y, p.z }, { u, v }, { n.x, n.y, n.z }, { l, glow, p.z - lo, hi - p.z } }; draw_t *d = &dr[ndr - 1]; d->n++; d->nrm = n;
    d->lo = V(fminf(d->lo.x, p.x), fminf(d->lo.y, p.y), fminf(d->lo.z, p.z)); d->hi = V(fmaxf(d->hi.x, p.x), fmaxf(d->hi.y, p.y), fmaxf(d->hi.z, p.z));
}
static void quad(tex_t *t, int kind, line_t *l, int back, float z0, float z1, float vtop, float ou, sector_t *s, float lo, float hi) {        // vtop: the height where the texture starts
    if (z1 <= z0) return;
    vertex_t *a = back ? l->v2 : l->v1, *b = back ? l->v1 : l->v2; float ax = F(a->x), ay = F(a->y), bx = F(b->x), by = F(b->y), len = hypotf(bx - ax, by - ay); if (len < 0.01f) return;
    v3 n = V((by - ay) / len, -(bx - ax) / len, 0); float u0 = ou / (float)t->w, u1 = (ou + len) / (float)t->w, v0 = (vtop - z1) / (float)t->h, v1 = (vtop - z0) / (float)t->h;
    float L = (float)s->lightlevel + (ay == by ? -16 : ax == bx ? 16 : 0); begin(t, kind); v3 q[4] = { V(ax, ay, z1), V(bx, by, z1), V(bx, by, z0), V(ax, ay, z0) }; float uu[4] = { u0, u1, u1, u0 }, vv[4] = { v0, v0, v1, v1 };
    static const int o[6] = { 0, 1, 2, 0, 2, 3 }; for (int i = 0; i < 6; i++) put(q[o[i]], uu[o[i]], vv[o[i]], n, L, t->glow, lo, hi);
}
static int (*of_line)[2][2], *of_floor;                 // the first draw and how many, for each side of each line; and the first of two, for each floor
static void build(void) {
    nvx = ndr = 0; static tex_t sky;
    for (int i = 0; i < numlines; i++) for (int b = 0; b < 2; b++) {
        line_t *l = &lines[i]; of_line[i][b][0] = ndr; of_line[i][b][1] = 0; if (l->sidenum[b] < 0) continue;
        side_t *d = &sides[l->sidenum[b]]; sector_t *f = b ? l->backsector : l->frontsector, *k = b ? l->frontsector : l->backsector; if (!f) continue;
        float fl = F(f->floorheight), ce = F(f->ceilingheight), u = F(d->textureoffset), r = F(d->rowoffset);
        if (!k) { if (d->midtexture) { tex_t *t = wall(d->midtexture); quad(t, 0, l, b, fl, ce, (l->flags & ML_DONTPEGBOTTOM ? fl + (float)t->h : ce) + r, u, f, fl, ce); } of_line[i][b][1] = ndr - of_line[i][b][0]; continue; }
        float kf = F(k->floorheight), kc = F(k->ceilingheight); int skies = f->ceilingpic == skyflatnum && k->ceilingpic == skyflatnum;
        if (kc < ce) { if (skies) quad(&sky, 3, l, b, kc, ce, ce, 0, f, fl, ce); else if (d->toptexture) { tex_t *t = wall(d->toptexture); quad(t, 0, l, b, fmaxf(kc, fl), ce, (l->flags & ML_DONTPEGTOP ? ce : kc + (float)t->h) + r, u, f, -1e3f, ce); }
            else if (k->ceilingpic != skyflatnum) quad(flat(k->ceilingpic), 0, l, b, fmaxf(kc, fl), ce, ce, 0, k, -1e3f, 1e4f); }      // no picture there: Doom lets the next ceiling run up over it
        if (kf > fl && d->bottomtexture) { tex_t *t = wall(d->bottomtexture); quad(t, 0, l, b, fl, fminf(kf, ce), (l->flags & ML_DONTPEGBOTTOM ? ce : kf) + r, u, f, fl, 1e4f); }
        if (d->midtexture) { tex_t *t = wall(d->midtexture); float lo = fmaxf(fl, kf), hi = fminf(ce, kc), top = l->flags & ML_DONTPEGBOTTOM ? lo + (float)t->h + r : hi + r; quad(t, 1, l, b, fmaxf(lo, top - (float)t->h), fminf(hi, top), top, u, f, -1e3f, 1e4f); }
        of_line[i][b][1] = ndr - of_line[i][b][0];
    }
    for (int i = 0; i < numsubsectors; i++) {
        sector_t *s = subsectors[i].sector; float (*p)[2] = pts + polys[i].first; int n = polys[i].n; of_floor[i] = ndr;
        for (int up = 0; up < 2; up++) {
            int f = up ? s->ceilingpic : s->floorpic, is_sky = f == skyflatnum; tex_t *t = is_sky ? &sky : flat(f); float z = F(up ? s->ceilingheight : s->floorheight); begin(t, is_sky ? 3 : 0); v3 nn = V(0, 0, up ? -1 : 1);
            for (int k = 1; k + 1 < n; k++) { int o[3] = { 0, k, k + 1 }; for (int j = 0; j < 3; j++) put(V(p[o[j]][0], p[o[j]][1], z), p[o[j]][0] / 64, -p[o[j]][1] / 64, nn, (float)s->lightlevel, t->glow, -1e3f, 1e4f); }
        }
    }
}
static void thing(mobj_t *m, v3 from, v3 away, int kind) {                   // a flat picture that faces "from"
    spriteframe_t *f = &sprites[m->sprite].spriteframes[m->frame & FF_FRAMEMASK]; int r = 0;
    if (f->rotate) { angle_t a = (angle_t)(int64_t)(atan2(F(m->y) - from.y, F(m->x) - from.x) / (2 * M_PI) * 4294967296.0); r = (int)((a - m->angle + (unsigned)(ANG45 / 2) * 9) >> 29); }
    tex_t *t = pic(firstspritelump + f->lump[r]); int flip = f->flip[r]; float x = F(m->x), y = F(m->y), z = F(m->z), l = hypotf(away.x, away.y); v3 s = V(away.y / l, -away.x / l, 0);
    float a = -(float)t->left, b = a + (float)t->w, top = z + (float)t->top, bot = top - (float)t->h; int full = (m->frame & FF_FULLBRIGHT) != 0;
    if (bot < z && !(m->flags & MF_MISSILE) && z <= F(m->floorz) + 1) { top += z - bot; bot = z; }                     // feet on the floor, not in it
    begin(t, kind); draw_t *d = &dr[ndr - 1]; d->own = m; d->mid = V(x, y, z); d->glow = full; float L = (float)m->subsector->sector->lightlevel;
    v3 q[4] = { V(x + s.x * a, y + s.y * a, top), V(x + s.x * b, y + s.y * b, top), V(x + s.x * b, y + s.y * b, bot), V(x + s.x * a, y + s.y * a, bot) }; float u0 = (float)flip, u1 = 1 - u0, uu[4] = { u0, u1, u1, u0 }, vv[4] = { 0, 0, 1, 1 };
    static const int o[6] = { 0, 1, 2, 0, 2, 3 }; for (int i = 0; i < 6; i++) put(q[o[i]], uu[o[i]], vv[o[i]], V(-away.x / l, -away.y / l, 0), L, (float)full, z, 1e4f);
}

// ------------------------------------------------------------ shaders
static GLuint shader(const char *vs, const char *fs) {
    GLuint p = glCreateProgram(); const char *src[2] = { vs, fs };
    for (int i = 0; i < 2; i++) { GLuint s = glCreateShader(i ? GL_FRAGMENT_SHADER : GL_VERTEX_SHADER); glShaderSource(s, 1, &src[i], NULL); glCompileShader(s); GLint ok; glGetShaderiv(s, GL_COMPILE_STATUS, &ok); if (!ok) { char b[2000]; glGetShaderInfoLog(s, 2000, NULL, b); fprintf(stderr, "%s\n%s", i ? "fragment" : "vertex", b); exit(1); } glAttachShader(p, s); }
    static const char *const a[4] = { "a_p", "a_uv", "a_n", "a_e" }; for (unsigned i = 0; i < 4; i++) glBindAttribLocation(p, i, a[i]);
    glLinkProgram(p); GLint ok; glGetProgramiv(p, GL_LINK_STATUS, &ok); if (!ok) { char b[2000]; glGetProgramInfoLog(p, 2000, NULL, b); fprintf(stderr, "link %s", b); exit(1); } return p;
}
#define PREC "precision highp float;\n"
static const char vs_main[] = PREC "attribute vec3 a_p, a_n; attribute vec2 a_uv; attribute vec4 a_e; uniform mat4 u_m; varying vec3 v_p, v_n; varying vec2 v_uv; varying vec4 v_e;\n"
    "void main() { v_p = a_p; v_n = a_n; v_uv = a_uv; v_e = a_e; gl_Position = u_m * vec4(a_p, 1.0); }\n";
// Compiled once for each number of lights (N) and kind of surface (KIND: 0 solid, 1 with holes, 2 a thing), so that no pixel pays for what does not reach it
static const char fs_main[] = "varying vec3 v_p, v_n; varying vec2 v_uv; varying vec4 v_e; uniform sampler2D u_tex, u_shade, u_bump, u_light; uniform vec3 u_eye, u_fwd; uniform vec4 u_mid, u_fx; uniform float u_lit, u_res;\n"      // u_fx: shadows, bumps, shine, and the light in the room
    "#if N > 0\nuniform vec4 u_at[N], u_rgb[N];\n"
    "float shade(vec3 q, float row) {\n vec3 a = abs(q); float z, f; vec2 p;\n"
    " if (a.z >= a.x && a.z >= a.y) { z = a.z; f = q.z > 0.0 ? 4.0 : 5.0; p = q.xy; } else if (a.x >= a.y) { z = a.x; f = q.x > 0.0 ? 0.0 : 1.0; p = q.yz; } else { z = a.y; f = q.y > 0.0 ? 2.0 : 3.0; p = q.xz; }\n"
    " p = clamp((p / z * 0.5 + 0.5) * 128.0, 1.0, 127.0) - 0.5; vec2 g = fract(p); p = floor(p) + 0.5 + vec2(f, row) * 128.0; float d = 1024.0 / 1022.0 - 2048.0 / 1022.0 / z; vec2 k = vec2(1.0 / 768.0, 1.0 / 1024.0);\n"
    " vec4 e = step(d, vec4(texture2D(u_shade, p * k).r, texture2D(u_shade, (p + vec2(1, 0)) * k).r, texture2D(u_shade, (p + vec2(0, 1)) * k).r, texture2D(u_shade, (p + vec2(1, 1)) * k).r));\n"
    " return mix(mix(e.x, e.y, g.x), mix(e.z, e.w, g.x), g.y); }\n#endif\n"
    "void main() {\n vec4 t = texture2D(u_tex, v_uv);\n#if KIND > 0\n if (t.a < 0.5) discard;\n#endif\n"
    " float z = dot(v_p - u_eye, u_fwd), num = floor(clamp(v_e.x + 0.5, 0.0, 255.0) / 16.0), lev = clamp((15.0 - num) * 4.0 - min(47.0, 2560.0 / max(z, 1.0)) * 0.5, 0.0, 31.0), b = 1.0 - lev / 32.0;\n"
    "#if KIND > 1\n float full = u_mid.w;\n#else\n float full = 0.0;\n#endif\n#ifndef LIGHT\n"
    " if (u_lit < 0.5) { gl_FragColor = vec4(t.rgb * max(b, full), 1.0); return; }\n"
    " vec3 al = t.rgb * t.rgb; float lum = dot(t.rgb, vec3(0.3, 0.59, 0.11)), glow;\n"
    "#if KIND > 1\n vec3 sum = vec3(0.72, 0.72, 0.80) * b * b * u_fx.w; glow = full * (0.5 + 1.3 * lum);\n#else\n"
    " vec3 sum = vec3(0.72, 0.72, 0.80) * u_fx.w * b * b * (1.0 - 0.45 * exp(-max(v_e.z, 0.0) / 14.0)) * (1.0 - 0.35 * exp(-max(v_e.w, 0.0) / 14.0)); glow = v_e.y > 1.5 ? 0.55 + lum : v_e.y * smoothstep(0.45, 0.85, lum) * 1.8;\n#endif\n"
    "#else\n vec3 sum = vec3(0.0);\n#endif\n vec3 shine = vec3(0.0);\n#if N > 0\n"
    "#if KIND < 2\n vec3 n = v_n, E = normalize(u_eye - v_p), T = abs(n.z) > 0.5 ? vec3(1, 0, 0) : vec3(-n.y, n.x, 0), B = abs(n.z) > 0.5 ? vec3(0, -1, 0) : vec3(0, 0, -1);\n"
    " vec2 g = (texture2D(u_bump, v_uv).rg * 255.0 - 128.0) / 127.0; n = normalize(n - (T * g.x + B * g.y) * 1.7 * u_fx.y * clamp(1.3 - z / 500.0, 0.0, 1.0));\n vec3 P = v_p;\n#else\n vec3 P = vec3(u_mid.xy, v_p.z);\n#endif\n"
    " for (int i = 0; i < N; i++) { vec3 d = u_at[i].xyz - P; float r = length(d), x = r / u_at[i].w, k; if (x < 1.0) { vec3 l = d / r;\n"
    "#if KIND > 1\n  k = 0.55 + 0.3 * dot(v_n, l);\n#else\n  k = max(dot(n, l), 0.0) * step(0.0, dot(v_n, l));\n#endif\n"
    "  if (k > 0.0) { x = 1.0 - x * x; k *= x * x / (1.0 + r * r / 5200.0);\n"
    "#if KIND > 1\n  vec3 q = P + vec3(normalize(d.xy + 0.001), 0.0) * min(26.0, r * 0.8);\n#else\n  vec3 q = v_p + v_n * (1.0 + r * 0.035) + l;\n#endif\n"
    "  if (u_fx.x > 0.5) k *= shade(q - u_at[i].xyz, u_rgb[i].w); sum += u_rgb[i].rgb * k;\n"
    "#if KIND < 2\n  shine += u_fx.z * u_rgb[i].rgb * k * pow(max(dot(n, normalize(l + E)), 0.0), 28.0);\n#endif\n } } }\n#endif\n"
    "#ifdef LIGHT\n gl_FragColor = vec4(sqrt(sum * 0.25), sqrt(max(shine.r, max(shine.g, shine.b)) * 0.5)); }\n#else\n"
    "#if KIND < 2\n vec4 L = texture2D(u_light, gl_FragCoord.xy * u_res * vec2(1.0 / 640.0, 1.0 / 480.0)); L *= L; sum += L.rgb * 4.0; shine = L.a * 2.0 * L.rgb / max(max(L.r, max(L.g, L.b)), 0.001);\n#endif\n"
    " gl_FragColor = vec4(sqrt((al * (sum + glow) + shine * (0.05 + 0.5 * al)) * 0.25), 1.0); }\n#endif\n";                 // a quarter as bright, so that there is room above white
static const char vs_shade[] = PREC "attribute vec3 a_p; attribute vec2 a_uv; uniform vec3 u_at, u_x, u_y, u_z; varying vec2 v_uv;\n"
    "void main() { vec3 q = a_p - u_at; float z = dot(q, u_z); v_uv = a_uv; gl_Position = vec4(dot(q, u_x), dot(q, u_y), z * 1026.0 / 1022.0 - 4096.0 / 1022.0, z); }\n";
static const char fs_shade[] = PREC "varying vec2 v_uv; uniform sampler2D u_tex; uniform float u_holes; void main() { if (u_holes > 0.5 && texture2D(u_tex, v_uv).a < 0.5) discard; gl_FragColor = vec4(1.0); }\n";
static const char fs_sky[] = PREC "uniform sampler2D u_tex; uniform float u_turn, u_lit, u_res; uniform vec2 u_at; void main() { vec2 p = (gl_FragCoord.xy - u_at) * u_res; float a = atan((p.x - 320.0) / 320.0); vec3 c = texture2D(u_tex, vec2((a - u_turn) * 0.63662, ((403.0 - p.y) / 2.4 + 16.0) / 128.0)).rgb;\n"
    " gl_FragColor = vec4(u_lit > 0.5 ? c * 0.42 : c, 1.0); }\n";
static const char vs_flat[] = PREC "attribute vec3 a_p; attribute vec2 a_uv; varying vec2 v_uv; void main() { v_uv = a_uv; gl_Position = vec4(a_p, 1.0); }\n";
static const char fs_flat[] = PREC "varying vec2 v_uv; uniform sampler2D u_tex; uniform vec4 u_mul; uniform float u_root; void main() { vec4 t = texture2D(u_tex, v_uv); if (t.a < 0.5) discard; gl_FragColor = vec4(u_root > 0.5 ? sqrt(t.rgb * t.rgb * u_mul.rgb * 0.25) : t.rgb * u_mul.rgb, 1.0); }\n";
static const char fs_bright[] = PREC "varying vec2 v_uv; uniform sampler2D u_tex; uniform vec2 u_px; void main() { vec3 s = vec3(0.0); for (int i = 0; i < 4; i++) { vec2 o = vec2(mod(float(i), 2.0), floor(float(i) * 0.5)) * 2.0 - 1.0; vec3 c = texture2D(u_tex, v_uv + o * u_px).rgb; c = c * c * 4.0; s += max(c - 0.55, 0.0); } gl_FragColor = vec4(sqrt(s * 0.25 * 0.25), 1.0); }\n";
static const char fs_blur[] = PREC "varying vec2 v_uv; uniform sampler2D u_tex; uniform vec2 u_px; void main() { vec3 s = vec3(0.0); float w = 0.0; for (int i = -7; i <= 7; i++) { float k = exp(-float(i * i) / 18.0); vec3 c = texture2D(u_tex, v_uv + u_px * float(i)).rgb; s += c * c * k; w += k; } gl_FragColor = vec4(sqrt(s / w), 1.0); }\n";
static const char fs_over[] = PREC "varying vec2 v_uv; uniform sampler2D u_tex; uniform vec4 u_style; void main() { vec4 t = texture2D(u_tex, v_uv); if (t.a < 0.5) discard; gl_FragColor = vec4(mix(t.rgb, dot(t.rgb, vec3(0.3, 0.59, 0.11)) * u_style.rgb, u_style.a), 1.0); }\n";
static const char fs_last[] = PREC "varying vec2 v_uv; uniform sampler2D u_tex, u_shade; uniform vec4 u_mul, u_style; uniform float u_inv, u_lit, u_res, u_glow; void main() { vec3 c = texture2D(u_tex, v_uv).rgb; vec2 p = v_uv * u_res, q = p - 0.5;\n"
    " if (u_lit > 0.5) { vec3 g = texture2D(u_shade, p).rgb; c = c * c * 4.0 + g * g * 4.0 * 0.55 * u_glow; c = c * (1.0 + c * 0.12) / (1.0 + c * 0.55); c *= 1.0 - dot(q, q) * 0.35; c = sqrt(c); }\n"
    " if (u_inv > 0.5) c = vec3(1.0 - min(dot(c, vec3(0.3, 0.59, 0.11)) * 1.3, 1.0)); c = mix(c, u_mul.rgb, u_mul.a); gl_FragColor = vec4(mix(c, dot(c, vec3(0.3, 0.59, 0.11)) * u_style.rgb, u_style.a), 1.0); }\n";
static GLuint target(int w, int h, int depth, GLuint *tex, GLuint *dt) {
    GLuint f; glGenFramebuffers(1, &f); glBindFramebuffer(GL_FRAMEBUFFER, f); glGenTextures(1, tex); glBindTexture(GL_TEXTURE_2D, *tex); glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, *tex, 0);
    if (depth) { glGenTextures(1, dt); glBindTexture(GL_TEXTURE_2D, *dt); glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT, w, h, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, NULL); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, *dt, 0); }
    if (depth == 2) { glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0); if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, *tex, 0); }      // shadows need no colour
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) { fprintf(stderr, "no target %dx%d\n", w, h); exit(1); } return f;
}
static GLuint Ps, Pk, Po, Pf, Pb, Pl, Pe, fscene, tscene, dscene, fshade, tshade, dshade, fsmall[2], tsmall[2], flight, tlight, dlight, fout; static int lit = 1;
#define U(p, n) glGetUniformLocation(p, n)
static void attribs(const vtx_t *v) { const float *f = (const float *)v; glVertexAttribPointer(0, 3, GL_FLOAT, 0, sizeof *v, f); glVertexAttribPointer(1, 2, GL_FLOAT, 0, sizeof *v, f + 3); glVertexAttribPointer(2, 3, GL_FLOAT, 0, sizeof *v, f + 5); glVertexAttribPointer(3, 4, GL_FLOAT, 0, sizeof *v, f + 8); for (unsigned i = 0; i < 4; i++) glEnableVertexAttribArray(i); }
static void rect(float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1) { vtx_t q[4] = { { { x0, y0, 0 }, { u0, v0 }, { 0 }, { 0 } }, { { x1, y0, 0 }, { u1, v0 }, { 0 }, { 0 } }, { { x0, y1, 0 }, { u0, v1 }, { 0 }, { 0 } }, { { x1, y1, 0 }, { u1, v1 }, { 0 }, { 0 } } }; attribs(q); glDrawArrays(GL_TRIANGLE_STRIP, 0, 4); }
static void tex0(int unit, GLuint t) { glActiveTexture(GL_TEXTURE0 + (GLenum)unit); glBindTexture(GL_TEXTURE_2D, t); glActiveTexture(GL_TEXTURE0); }
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec * 1e3 + (double)t.tv_nsec / 1e6; }
static double spent[8], mark_; static int timing;      // 0 the game, 1 the scene, 2 shadows, 3 walls and things, 4 sky and weapon, 5 the last steps
static void took(int k) { if (timing > 1) glFinish(); double t = now(); spent[k] += t - mark_; mark_ = t; }

// ------------------------------------------------------------ which walls and floors can be seen: Doom's own way, from front to back, until every column is full
static int *seen, nseen, mseen; static int frame_, *line_at[2]; static char full_[W]; static int left_; static int *room;
static void see(int d) { if (nseen == mseen) seen = realloc(seen, sizeof *seen * (size_t)(mseen = mseen * 2 + 1024)); seen[nseen++] = d; }
static int span(float (*p)[2], int n, int solid, int *a, int *b) {                 // the columns that a shape covers
    float lo = 1e9f, hi = -1e9f; int in = 0;
    for (int i = 0; i < n; i++) {
        float *u = p[i], *v = p[(i + 1) % n], uz = (u[0] - eye.x) * fwd.x + (u[1] - eye.y) * fwd.y, vz = (v[0] - eye.x) * fwd.x + (v[1] - eye.y) * fwd.y, ux = (u[0] - eye.x) * side.x + (u[1] - eye.y) * side.y, vx_ = (v[0] - eye.x) * side.x + (v[1] - eye.y) * side.y;
        if (uz >= 1) { float c = ux / uz; lo = fminf(lo, c); hi = fmaxf(hi, c); in = 1; }
        if ((uz >= 1) != (vz >= 1)) { float t = (1 - uz) / (vz - uz), c = ux + (vx_ - ux) * t; lo = fminf(lo, c); hi = fmaxf(hi, c); in = 1; }
    }
    if (!in || lo > 1 || hi < -1) return 0;
    lo = (fmaxf(lo, -1) + 1) * W / 2; hi = (fminf(hi, 1) + 1) * W / 2; *a = solid ? (int)ceilf(lo) : (int)floorf(lo) - 1; *b = solid ? (int)floorf(hi) : (int)ceilf(hi) + 1; if (*a < 0) *a = 0; if (*b > W) *b = W; return *a < *b;
}
static void walk(int nr) {
    if (!left_) return;
    if (!(nr & NF_SUBSECTOR)) { node_t *d = &nodes[nr]; int s = (eye.x - F(d->x)) * F(d->dy) - (eye.y - F(d->y)) * F(d->dx) < 0; walk(d->children[s]); walk(d->children[!s]); return; }
    int s = nr == -1 ? 0 : nr & ~NF_SUBSECTOR, a, b, ok = 0; subsector_t *ss = &subsectors[s];
    if (polys[s].n < 3) ok = 1; else if (span(pts + polys[s].first, polys[s].n, 0, &a, &b)) for (int i = a; i < b && !ok; i++) ok = !full_[i];
    if (!ok) return;
    see(of_floor[s]); see(of_floor[s] + 1); room[ss->sector - sectors] = frame_;
    for (int i = 0; i < ss->numlines; i++) {
        seg_t *g = &segs[ss->firstline + i]; line_t *l = g->linedef; int n = (int)(l - lines), k = g->sidedef != &sides[l->sidenum[0]];
        float p[2][2] = { { F(g->v1->x), F(g->v1->y) }, { F(g->v2->x), F(g->v2->y) } }; if ((eye.x - p[0][0]) * (p[1][1] - p[0][1]) - (eye.y - p[0][1]) * (p[1][0] - p[0][0]) <= 0) continue;
        if (line_at[k][n] != frame_) { line_at[k][n] = frame_; for (int j = 0; j < of_line[n][k][1]; j++) see(of_line[n][k][0] + j); }
        sector_t *f = g->frontsector, *e = g->backsector; if (e && e->ceilingheight > f->floorheight && e->floorheight < f->ceilingheight && e->ceilingheight > e->floorheight) continue;
        if (span(p, 2, 1, &a, &b)) for (int j = a; j < b; j++) if (!full_[j]) { full_[j] = 1; left_--; }
    }
}

// ------------------------------------------------------------ drawing many pieces in one call
static GLushort *ix; static int nix, mix; static int ncalls;
static void index_draw(const draw_t *d) {
    if (d->first + d->n > 65535) return;
    if (nix + d->n > mix) ix = realloc(ix, sizeof *ix * (size_t)(mix = (mix + d->n) * 2));
    for (int i = 0; i < d->n; i++) ix[nix++] = (GLushort)(d->first + i);
}
static void flush_index(void) { if (nix) { glDrawElements(GL_TRIANGLES, nix, GL_UNSIGNED_SHORT, ix); ncalls++; } nix = 0; }
static GLuint vbo; static void (*discard)(GLenum, GLsizei, const GLenum *);
static void drop_depth(void) { static const GLenum d = GL_DEPTH_ATTACHMENT; if (discard) discard(GL_FRAMEBUFFER, 1, &d); }

// A shadow picture is drawn again only where something in it has changed
static unsigned face_sig[NL][6]; static const void *face_key[NL]; static int nfaces;
static struct { int a, b; } cast[NL];                   // the things that can cast a shadow from each light, as draws
static unsigned mixup(unsigned h, unsigned v) { return (h ^ v) * 16777619u; }
static unsigned bits(float f) { unsigned u; memcpy(&u, &f, 4); return u; }
static void casters(mobj_t **m, int nm) {
    for (int i = 0; i < NL; i++) { cast[i].a = ndr; light_t *l = &slot[i].l; float r = l->reach;
        if (slot[i].w > 0) for (int k = 0; k < nm; k++) { v3 d = V(F(m[k]->x) - l->at.x, F(m[k]->y) - l->at.y, F(m[k]->z) - l->at.z); if (m[k] == l->own || dot(d, d) > r * r || hypotf(d.x, d.y) < 14 || m[k]->frame & FF_FULLBRIGHT) continue; thing(m[k], l->at, d, 2); }
        cast[i].b = ndr; }
}
static int out_of(const draw_t *d, v3 at, float r) { return d->lo.x > at.x + r || d->hi.x < at.x - r || d->lo.y > at.y + r || d->hi.y < at.y - r || d->lo.z > at.z + r || d->hi.z < at.z - r; }
static int off_face(const draw_t *d, v3 at, int f) {    // wholly outside this side of the cube?
    float a[3] = { d->lo.x - at.x, d->lo.y - at.y, d->lo.z - at.z }, b[3] = { d->hi.x - at.x, d->hi.y - at.y, d->hi.z - at.z }; int k = f / 2, s = f & 1; float far = s ? -a[k] : b[k]; if (far <= 0) return 1;
    for (int j = 0; j < 3; j++) if (j != k && (a[j] > far || b[j] < -far)) return 1;
    return 0;
}
// Shadows follow what moves, but not all in the same frame: a few sides at a time, in turn. A light that moves keeps its last place until its turn comes
#define SIDES 4
static v3 drawn_at[NL];
static void shadows(int level) {
    static const float ax[6][9] = { { 0,1,0, 0,0,1, 1,0,0 }, { 0,1,0, 0,0,1, -1,0,0 }, { 1,0,0, 0,0,1, 0,1,0 }, { 1,0,0, 0,0,1, 0,-1,0 }, { 1,0,0, 0,1,0, 0,0,1 }, { 1,0,0, 0,1,0, 0,0,-1 } };
    static GLint ua, ux, uy, uz, uh; static int *near_, mn; if (mn < ndr) near_ = realloc(near_, sizeof *near_ * (size_t)(mn = ndr * 2)); if (!ux) { ua = U(Ps, "u_at"); ux = U(Ps, "u_x"); uy = U(Ps, "u_y"); uz = U(Ps, "u_z"); uh = U(Ps, "u_holes"); }
    glUseProgram(Ps); glUniform1i(U(Ps, "u_tex"), 0); glEnable(GL_DEPTH_TEST); glDisable(GL_BLEND); glBindFramebuffer(GL_FRAMEBUFFER, fshade); glEnable(GL_SCISSOR_TEST);
    static int turn; int left = SIDES; turn++;
    for (int o = 0; o < NL; o++) {
        int i = (o + turn) % NL; if (slot[i].w <= 0) continue;
        light_t *l = &slot[i].l; int fresh = face_key[i] != l->key, moved = !fresh && memcmp(&l->at, &drawn_at[i], sizeof l->at);
        if (moved && left < SIDES) { l->at = drawn_at[i]; moved = 0; }
        if (moved || fresh) drawn_at[i] = l->at;
        int nn = 0, any = 0; for (int k = 0; k < level; k++) if (dr[k].kind != 3 && !out_of(&dr[k], l->at, l->reach)) near_[nn++] = k;
        for (int k = cast[i].a; k < cast[i].b; k++) near_[nn++] = k;
        for (int f = 0; f < 6; f++) {
            unsigned h = mixup(mixup(mixup(2166136261u, bits(l->at.x)), bits(l->at.y)), bits(l->at.z)); nix = 0; int nh = 0; static int holes[4096];
            for (int k = 0; k < nn; k++) { draw_t *d = &dr[near_[k]]; if (off_face(d, l->at, f)) continue;
                if (d->own) h = mixup(mixup(mixup(mixup(h, d->t->id), bits(d->lo.x)), bits(d->lo.y)), bits(d->lo.z)); else h = mixup(mixup(mixup(h, (unsigned)near_[k]), bits(d->lo.z)), bits(d->hi.z));
                if (d->kind) { if (nh < 4096) holes[nh++] = near_[k]; } else index_draw(d); }
            if (!fresh && (face_sig[i][f] == h || (!moved && left <= 0))) { nix = 0; continue; }
            left--;
            face_sig[i][f] = h; any = 1; nfaces++;
            glViewport(f * FACE, i * FACE, FACE, FACE); glScissor(f * FACE, i * FACE, FACE, FACE); glClear(GL_DEPTH_BUFFER_BIT);
            glUniform3f(ua, l->at.x, l->at.y, l->at.z); glUniform3fv(ux, 1, ax[f]); glUniform3fv(uy, 1, ax[f] + 3); glUniform3fv(uz, 1, ax[f] + 6);
            glUniform1f(uh, 0); flush_index(); glUniform1f(uh, 1); for (int k = 0; k < nh; k++) { tex0(0, dr[holes[k]].t->id); index_draw(&dr[holes[k]]); flush_index(); }
        }
        face_key[i] = l->key; if (any) glFlush();                     // one light at a time, so that the GPU loads and stores only that light's strip
    }
    glDisable(GL_SCISSOR_TEST);
}

// ------------------------------------------------------------ the main picture
typedef struct { GLuint p; GLint m, eye, fwd, lit, at, rgb, mid, fx, res; int frame; } prog_t; static prog_t progs[MOST + 1][5];      // kinds 3 and 4: the light alone, on a solid surface and on one with holes
static prog_t *program(int n, int kind) {
    prog_t *g = &progs[n][kind]; if (g->p) return g;
    static char src[9000]; snprintf(src, sizeof src, PREC "#define N %d\n#define KIND %d\n%s%s", n, kind % 3, kind > 2 ? "#define LIGHT\n" : "", fs_main); g->p = shader(vs_main, src); glUseProgram(g->p); glUniform1i(U(g->p, "u_tex"), 0); glUniform1i(U(g->p, "u_shade"), 1); glUniform1i(U(g->p, "u_bump"), 2); glUniform1i(U(g->p, "u_light"), 3);
    g->m = U(g->p, "u_m"); g->eye = U(g->p, "u_eye"); g->fwd = U(g->p, "u_fwd"); g->lit = U(g->p, "u_lit"); g->at = U(g->p, "u_at"); g->rgb = U(g->p, "u_rgb"); g->mid = U(g->p, "u_mid"); g->fx = U(g->p, "u_fx"); g->res = U(g->p, "u_res"); g->frame = -1; return g;
}
static float mtx[16]; static int res_ = 1;               // 2: drawn at half the size each way
static void use(int mask, int kind) {                   // the program for these lights, with everything it needs
    static GLuint on; static int was; int n = 0; float at[NL][4], rgb[NL][4];
    for (int i = 0; i < NL; i++) if (mask >> i & 1) { light_t *l = &slot[i].l; float w = slot[i].w; at[n][0] = l->at.x; at[n][1] = l->at.y; at[n][2] = l->at.z; at[n][3] = l->reach; rgb[n][0] = l->rgb.x * w; rgb[n][1] = l->rgb.y * w; rgb[n][2] = l->rgb.z * w; rgb[n++][3] = (float)i; }
    prog_t *g = program(n, kind); glUseProgram(g->p);
    if (g->frame != frame_) { g->frame = frame_; glUniformMatrix4fv(g->m, 1, 0, mtx); glUniform3f(g->eye, eye.x, eye.y, eye.z); glUniform3f(g->fwd, fwd.x, fwd.y, 0); glUniform1f(g->lit, (float)lit); glUniform1f(g->res, (float)res_); glUniform4f(g->fx, (float)tune[T_SHADOWS], (float)tune[T_BUMP] / 100, (float)tune[T_SHINE] / 100, (float)tune[T_ROOM] / 100); }
    if (n) { glUniform4fv(g->at, n, at[0]); glUniform4fv(g->rgb, n, rgb[0]); } on = g->p; was = mask;
}
static int reached(const draw_t *d) {                   // the lights that can reach it, as bits
    int m = 0, n = 0; float power[NL]; if (!lit) return 0;
    for (int i = 0; i < NL; i++) { light_t *l = &slot[i].l; if (slot[i].w <= 0) continue;
        float x = fmaxf(fmaxf(d->lo.x - l->at.x, l->at.x - d->hi.x), 0), y = fmaxf(fmaxf(d->lo.y - l->at.y, l->at.y - d->hi.y), 0), z = fmaxf(fmaxf(d->lo.z - l->at.z, l->at.z - d->hi.z), 0); if (x * x + y * y + z * z >= l->reach * l->reach) continue;
        if (!d->own) { const float *q = vx[d->first].p; if ((l->at.x - q[0]) * d->nrm.x + (l->at.y - q[1]) * d->nrm.y + (l->at.z - q[2]) * d->nrm.z <= 0) continue; }
        float e = fmaxf(l->rgb.x, fmaxf(l->rgb.y, l->rgb.z)) * slot[i].w, q = (x * x + y * y + z * z) / (l->reach * l->reach); power[i] = e * (1 - q) * (1 - q) / (1 + q * l->reach * l->reach / 5200); m |= 1 << i; n++; }
    for (; n > tune[T_MOST] + 1; n--) { int b = -1; for (int i = 0; i < NL; i++) if (m >> i & 1 && (b < 0 || power[i] < power[b])) b = i; m &= ~(1 << b); }
    return m;
}

static void style(GLuint p) { static const float c[4][4] = { { 0, 0, 0, 0 }, { 1, 1, 1, 1 }, { .25f, 1.15f, .35f, 1 }, { 1.2f, .75f, .15f, 1 } }; glUniform4fv(U(p, "u_style"), 1, c[tune[T_STYLE] & 3]); }

// Doom's own flat picture on top: the status bar and messages, or all of a title picture
#define KEY 251                                         // what the 3D view is filled with, and is seen through
static GLuint tover; static int keyed;
static void overlay(int over) {
    static byte was[320 * 200]; static int made, was_over; static uint32_t px[320 * 200]; int top = !over ? 0 : keyed ? 0 : 168;
    if (!made || was_over != over + 2 * top || memcmp(was, I_VideoBuffer, sizeof was)) {
        memcpy(was, I_VideoBuffer, sizeof was); was_over = over + 2 * top; for (int i = 0; i < 64000; i++) px[i] = i < top * 320 || (i < 168 * 320 && I_VideoBuffer[i] == KEY && keyed) ? 0 : pal[I_VideoBuffer[i]];
        if (!made++) { tover = upload(px, 320, 200, 1); } else { tex0(0, tover); glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 320, 200, GL_RGBA, GL_UNSIGNED_BYTE, px); } }
    glDisable(GL_BLEND); glDisable(GL_DEPTH_TEST); glUseProgram(Po); glUniform1i(U(Po, "u_tex"), 0); style(Po); tex0(0, tover); 
    static int rows; if (!over || !keyed) rows = over ? 0 : 168; else { rows = 0; for (int y = 0; y < 168; y++) for (int x = 0; x < 320; x += 4) if (memcmp(I_VideoBuffer + y * 320 + x, "\xfb\xfb\xfb\xfb", 4)) { rows = y + 1; break; } }
    float a = 1 - rows / 100.0f; rect(-1, -1, 1, -.68f, 0, 1, 1, .84f); if (rows) rect(-1, a, 1, 1, 0, rows / 200.0f, 1, 0);
}
static void draw(void) {
    player_t *p = &players[displayplayer]; static mobj_t *m[4096]; int nm = 0; took(0); frame_++; ncalls = nfaces = 0;
    build(); int level = ndr; nseen = 0; memset(full_, 0, sizeof full_); left_ = W; walk(numnodes - 1);
    for (thinker_t *t = thinkercap.next; t != &thinkercap; t = t->next) if (t->function.acp1 == (actionf_p1)P_MobjThinker && nm < 4096) { mobj_t *o = (mobj_t *)t; if (!(o->flags & MF_NOSECTOR)) m[nm++] = o; }
    for (int i = 0; i < nm; i++) { if (m[i] == p->mo || room[m[i]->subsector->sector - sectors] != frame_) continue; v3 d = V(F(m[i]->x) - eye.x, F(m[i]->y) - eye.y, 0); float z = dot(d, fwd); if (z < 4 || fabsf(dot(d, side)) > z + 64) continue; thing(m[i], eye, fwd, m[i]->flags & MF_SHADOW ? 4 : 2); }
    int things = ndr; if (lit && tune[T_SHADOWS]) casters(m, nm);
    if (!vbo) glGenBuffers(1, &vbo); glBindBuffer(GL_ARRAY_BUFFER, vbo); glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof *vx * nvx, vx, GL_STREAM_DRAW); attribs(NULL);
    took(1);
    drawn_lights = 0; for (int i = 0; i < NL; i++) drawn_lights += slot[i].w > 0;
    if (lit && tune[T_SHADOWS]) shadows(level);
    took(2);
    glEnable(GL_DEPTH_TEST); tex0(1, dshade);
    // 90 degrees wide, and pixels 1.2 times as high as wide, as on a 1993 monitor
    float n = 3, f = 12000, sx = 1, sy = 384 / (VH / 2.0f), A = (f + n) / (f - n), B = -2 * f * n / (f - n), e0 = -dot(side, eye), e1 = -eye.z, e2 = -dot(fwd, eye);
    float mt[16] = { side.x * sx, 0, fwd.x * A, fwd.x, side.y * sx, 0, fwd.y * A, fwd.y, 0, sy, 0, 0, e0 * sx, e1 * sy, e2 * A + B, e2 }; memcpy(mtx, mt, sizeof mtx);
    // the same picture and the same lights: one call. Nearest first, so that what is behind costs little
    static struct { tex_t *t; int mask, kind; } grp[2048]; static int *of, mo; int ng = 0; if (mo < nseen) of = realloc(of, sizeof *of * (size_t)(mo = nseen * 2)); glDisable(GL_BLEND);
    for (int i = 0; i < nseen; i++) { draw_t *d = &dr[seen[i]]; of[i] = -1; if (d->kind == 3 || !d->n) continue; int k = reached(d), g = 0; while (g < ng && (grp[g].t != d->t || grp[g].mask != k || grp[g].kind != d->kind)) g++; if (g == 2048) g = 2047; else if (g == ng) { grp[g].t = d->t; grp[g].mask = k; grp[g].kind = d->kind; ng++; } of[i] = g; }
    if (lit) {                                           // what the lights add to walls and floors, at half the size: it is smooth, and costs the most
        glBindFramebuffer(GL_FRAMEBUFFER, flight); glViewport(0, (H - VH) / 2, W / 2, VH / 2 + 1); glClearColor(0, 0, 0, 0); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT); tex0(3, 0);
        for (int kind = 0; kind < 2; kind++) for (int g = 0; g < ng; g++) { if (grp[g].kind != kind) continue; nix = 0; for (int i = 0; i < nseen; i++) if (of[i] == g) index_draw(&dr[seen[i]]); use(grp[g].mask, kind + 3); tex0(0, grp[g].t->id); tex0(2, grp[g].t->bump); flush_index(); }
        drop_depth(); took(7); }
    glBindFramebuffer(GL_FRAMEBUFFER, fscene); glViewport(0, (H - VH) / res_, W / res_, (VH + res_ - 1) / res_); glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT); tex0(3, tlight);
    for (int kind = 0; kind < 2; kind++) for (int g = 0; g < ng; g++) { if (grp[g].kind != kind) continue; nix = 0; for (int i = 0; i < nseen; i++) if (of[i] == g) index_draw(&dr[seen[i]]); use(0, kind); tex0(0, grp[g].t->id); flush_index(); }
    for (int kind = 2; kind < 5; kind += 2) for (int i = level; i < things; i++) { draw_t *d = &dr[i]; if (d->kind != kind) continue;
        if (kind == 4) { glEnable(GL_BLEND); glBlendColor(0, 0, 0, 0.3f); glBlendFunc(GL_CONSTANT_ALPHA, GL_ONE_MINUS_CONSTANT_ALPHA); }
        int k = reached(d), c = 0; for (int j = 0; j < NL; j++) c += k >> j & 1; use(k, 2); tex0(0, d->t->id); glUniform4f(progs[c][2].mid, d->mid.x, d->mid.y, d->mid.z, d->glow); nix = 0; index_draw(d); flush_index(); }
    took(3);
    glDisable(GL_BLEND); glUseProgram(Pk); glUniformMatrix4fv(U(Pk, "u_m"), 1, 0, mtx); glUniform1i(U(Pk, "u_tex"), 0); glUniform1f(U(Pk, "u_turn"), atan2f(sa, ca)); glUniform1f(U(Pk, "u_lit"), (float)lit); glUniform2f(U(Pk, "u_at"), 0, (H - VH) / res_); glUniform1f(U(Pk, "u_res"), (float)res_); tex0(0, wall(skytexture)->id); nix = 0; for (int i = 0; i < nseen; i++) if (dr[seen[i]].kind == 3) index_draw(&dr[seen[i]]);
    flush_index(); glBindBuffer(GL_ARRAY_BUFFER, 0);
    // the weapon: lit by what falls on the player
    glDisable(GL_DEPTH_TEST); glUseProgram(Pf); glUniform1i(U(Pf, "u_tex"), 0); glUniform1f(U(Pf, "u_root"), (float)lit);
    float lv = (float)(p->mo->subsector->sector->lightlevel / 16), b = 1 - fminf(31, fmaxf(0, (15 - lv) * 4 - 23)) / 32; v3 c = V(b, b, b);
    if (lit) { float a = (float)tune[T_ROOM] / 100; c = V(.72f * b * b * a, .72f * b * b * a, .8f * b * b * a); for (int i = 0; i < NL; i++) { v3 d = add(add(eye, fwd, 14), slot[i].l.at, -1); float r = sqrtf(dot(d, d)), x = r / slot[i].l.reach; if (slot[i].w > 0 && x < 1 && slot[i].l.own != p->mo) { x = (1 - x * x) * (1 - x * x) / (1 + r * r / 5200) * slot[i].w * 0.5f; c = add(c, slot[i].l.rgb, x); } } if (p->extralight) c = add(c, V(1, .78f, .42f), .5f); }
    for (int i = 0; i < NUMPSPRITES; i++) { pspdef_t *s = &p->psprites[i]; if (!s->state) continue; spriteframe_t *sf = &sprites[s->state->sprite].spriteframes[s->state->frame & FF_FRAMEMASK]; tex_t *t = pic(firstspritelump + sf->lump[0]); int full = (s->state->frame & FF_FULLBRIGHT) != 0;
        float x = F(s->sx) - (float)t->left, y = F(s->sy) - (float)t->top - 16, x0 = x / 160 - 1, x1 = (x + (float)t->w) / 160 - 1, y0 = 1 - y / 84, y1 = 1 - (y + (float)t->h) / 84; if (full) glUniform4f(U(Pf, "u_mul"), 1 + lit * .8f, 1 + lit * .8f, 1 + lit * .8f, 1); else glUniform4f(U(Pf, "u_mul"), c.x, c.y, c.z, 1); tex0(0, t->id); rect(x0, y0, x1, y1, 0, 0, 1, 1); }
    drop_depth(); took(4);
    // light that spills over, then the finished picture
    if (lit && tune[T_BLOOM]) { glViewport(0, 0, W / 4, H / 4); glBindFramebuffer(GL_FRAMEBUFFER, fsmall[0]); glUseProgram(Pb); glUniform2f(U(Pb, "u_px"), 1.0f / W, 1.0f / H); tex0(0, tscene); rect(-1, -1, 1, 1, 0, 0, 1.0f / res_, 1.0f / res_); glUseProgram(Pl);
        for (int i = 0; i < 2; i++) { float w = 2; glBindFramebuffer(GL_FRAMEBUFFER, fsmall[1 - (i & 1)]); tex0(0, tsmall[i & 1]); glUniform2f(U(Pl, "u_px"), i & 1 ? 0 : w * 4 / W, i & 1 ? w * 4 / H : 0); rect(-1, -1, 1, 1, 0, 0, 1, 1); } }
    glBindFramebuffer(GL_FRAMEBUFFER, fout); glViewport(0, 0, W, H); float red = fminf((float)p->damagecount / 100, .5f), gold = fminf((float)p->bonuscount / 60, .15f);
    glUseProgram(Pe); glUniform1i(U(Pe, "u_tex"), 0); glUniform1i(U(Pe, "u_shade"), 1); glUniform1f(U(Pe, "u_inv"), p->fixedcolormap == 32); glUniform1f(U(Pe, "u_lit"), (float)lit); glUniform1f(U(Pe, "u_res"), (float)res_); glUniform1f(U(Pe, "u_glow"), (float)tune[T_BLOOM] / 100); style(Pe);
    tex0(1, tsmall[0]); glUniform4f(U(Pe, "u_mul"), red > 0 ? .9f : .84f, red > 0 ? 0 : .73f, red > 0 ? 0 : .27f, red > 0 ? red : gold);
    tex0(0, tscene); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, res_ > 1 ? GL_NEAREST : GL_LINEAR); glViewport(0, H - VH, W, VH); rect(-1, -1, 1, 1, 0, (float)((H - VH) / res_) / H, 1.0f / res_, 1.0f / res_); glViewport(0, 0, W, H);
    if (lit) tex0(1, 0);
    overlay(1); took(5);
}
static void save(int fr, const char *out) {
    static byte px[W * H * 4], rgb3[W * H * 3]; glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, px); char path[300];
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { byte *o = rgb3 + (y * W + x) * 3; memcpy(o, px + ((H - 1 - y) * W + x) * 4, 3); }
    static FILE *raw; int ra = M_CheckParm("-raw");                        // both pictures side by side, 1280x480, no header
    if (ra) { if (!raw) raw = fopen(myargv[ra + 1], "wb"); static byte two[W * 2 * 3]; for (int y = 0; y < H; y++) { for (int x = 0; x < W; x++) memcpy(two + x * 3, &pal[I_VideoBuffer[(y * 200 / H) * 320 + x / 2]], 3); memcpy(two + W * 3, rgb3 + y * W * 3, W * 3); fwrite(two, 1, sizeof two, raw); } fflush(raw); return; }
    sprintf(path, "%s_%05d.ppm", out, fr); FILE *o = fopen(path, "wb"); if (!o) { perror(path); exit(1); } fprintf(o, "P6 %d %d 255\n", W, H); fwrite(rgb3, 1, sizeof rgb3, o); fclose(o);
    if (M_CheckParm("-both")) { for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) memcpy(rgb3 + (y * W + x) * 3, &pal[I_VideoBuffer[(y * 200 / H) * 320 + x / 2]], 3); sprintf(path, "%s_orig_%05d.ppm", out, fr); o = fopen(path, "wb"); fprintf(o, "P6 %d %d 255\n", W, H); fwrite(rgb3, 1, sizeof rgb3, o); fclose(o); }
}

// What the PC would have to send for this frame, in bytes: the view, things that changed, moving floors and lights, and the status bar where it changed
static int bytes(void) {
    static struct { const void *p; fixed_t x, y, z; int s; unsigned a; } was[4096]; static int nwas; static short light_[8192]; static fixed_t fh[8192], ch[8192]; static byte bar[320 * 32]; static int last;
    int b = 24, n = 0; if (last != gameepisode * 100 + gamemap) { last = gameepisode * 100 + gamemap; nwas = 0; }
    for (thinker_t *t = thinkercap.next; t != &thinkercap && n < 4096; t = t->next) if (t->function.acp1 == (actionf_p1)P_MobjThinker) { mobj_t *m = (mobj_t *)t; int s = m->sprite << 16 | m->frame; unsigned a = m->angle >> 24;
        if (n >= nwas || was[n].p != m || was[n].x != m->x || was[n].y != m->y || was[n].z != m->z || was[n].s != s || was[n].a != a) b += 12; was[n].p = m; was[n].x = m->x; was[n].y = m->y; was[n].z = m->z; was[n].s = s; was[n++].a = a; }
    nwas = n; for (int i = 0; i < numsectors && i < 8192; i++) { b += (light_[i] != sectors[i].lightlevel) * 4 + (fh[i] != sectors[i].floorheight || ch[i] != sectors[i].ceilingheight) * 8; light_[i] = sectors[i].lightlevel; fh[i] = sectors[i].floorheight; ch[i] = sectors[i].ceilingheight; }
    for (int y = 0; y < 4; y++) for (int x = 0; x < 40; x++) { int d = 0; for (int k = 0; k < 8; k++) d |= memcmp(bar + (y * 8 + k) * 320 + x * 8, I_VideoBuffer + (168 + y * 8 + k) * 320 + x * 8, 8); b += d ? 68 : 0; }
    memcpy(bar, I_VideoBuffer + 168 * 320, sizeof bar); return b;
}
static int arg(const char *n, int d) { int i = M_CheckParm((char *)n); return i && i + 1 < myargc ? atoi(myargv[i + 1]) : d; }
static int live, bench; static double held;              // ms spent paused or in slow motion: the game does not count them
void DG_Init(void) { live = M_CheckParm("-live") > 0; bench = M_CheckParm("-bench") > 0; }
void DG_SleepMs(uint32_t ms) { if (live) usleep(ms * 1000); }
uint32_t DG_GetTicksMs(void) { static uint32_t t; static double from; if (!live) return t += 3; if (from == 0) from = now(); return (uint32_t)(now() - from - held); }
int DG_GetKey(int *p, unsigned char *k) { (void)p; (void)k; return 0; }
void DG_SetWindowTitle(const char *t) { (void)t; }
// Doom's own drawing of the 3D view is needed only to compare with. Otherwise the view is filled with one colour, and ours shows through it, under the messages
void __real_R_RenderPlayerView(player_t *p);
void __wrap_R_RenderPlayerView(player_t *p) { keyed = !M_CheckParm("-both") && !M_CheckParm("-raw"); if (keyed) memset(I_VideoBuffer, KEY, 320 * 168); else __real_R_RenderPlayerView(p); }
static void start(void) {
    unsigned f = 0; int w, h; if (live ? !kms_open(W, H, &w, &h) : !offscreen_open(W, H, &f)) exit(1);
    if (live && (w != W || h != H)) { fprintf(stderr, "the display must be %dx%d\n", W, H); exit(1); }
    fout = f; load_names(); discard = (void (*)(GLenum, GLsizei, const GLenum *))output_proc("glDiscardFramebufferEXT"); timing = arg("-time", 0); if (live) tune_start(arg("-web", 8080), "doom-look.txt");
    Ps = shader(vs_shade, fs_shade); Pk = shader(vs_main, fs_sky); Pf = shader(vs_flat, fs_flat); Pb = shader(vs_flat, fs_bright); Pl = shader(vs_flat, fs_blur); Pe = shader(vs_flat, fs_last); Po = shader(vs_flat, fs_over);
    for (int k = 0; k < 2; k++) { program(0, k); for (int n = 0; n <= MOST; n++) program(n, k + 3); } for (int n = 0; n <= MOST; n++) program(n, 2);
    flight = target(W / 2, H / 2, 1, &tlight, &dlight);
    fscene = target(W, H, 1, &tscene, &dscene); fshade = target(6 * FACE, NL * FACE, 2, &tshade, &dshade); for (int k = 0; k < 2; k++) fsmall[k] = target(W / 4, H / 4, 0, &tsmall[k], NULL);
}
static void filter(void) {                              // blocky or smooth, for everything already loaded
    smooth_ = tune[T_SMOOTH]; for (int k = 0; k < 3; k++) { tex_t *t = k == 0 ? walls : k == 1 ? flats : pics; int n = k == 2 ? (int)numlumps : 4096; for (int i = 0; i < n; i++) if (t[i].id) { glBindTexture(GL_TEXTURE_2D, t[i].id); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, smooth_ ? GL_LINEAR : GL_NEAREST); } }
}
// The page can start a demo, or play one again and again. Doom counts through its title pictures and demos: 1, 3, 5 and 6 are the demos
extern int demosequence; void D_AdvanceDemo(void); void __real_D_DoAdvanceDemo(void); static const int place[5] = { 0, 1, 3, 5, 6 };
void __wrap_D_DoAdvanceDemo(void) {
    int j = tune_jump; if (j) { demosequence = place[j] - 1; tune_jump = 0; } else if (live && tune[T_REPEAT] && (demosequence == 1 || demosequence == 3 || demosequence >= 5)) demosequence--;
    __real_D_DoAdvanceDemo();
}
static void new_level(void) {
    npts = 0; polys = realloc(polys, sizeof *polys * (size_t)numsubsectors); memset(polys, 0, sizeof *polys * (size_t)numsubsectors); float box[4][2] = { { -33000, -33000 }, { -33000, 33000 }, { 33000, 33000 }, { 33000, -33000 } }; carve(numnodes - 1, box, 4); find_fixed(); memset(slot, 0, sizeof slot); memset(face_key, 0, sizeof face_key);
    of_line = realloc(of_line, sizeof *of_line * (size_t)numlines); of_floor = realloc(of_floor, sizeof *of_floor * (size_t)numsubsectors); for (int k = 0; k < 2; k++) { free(line_at[k]); line_at[k] = calloc((size_t)numlines, sizeof(int)); }
    free(room); room = calloc((size_t)numsectors, sizeof *room); frame_ = 1; for (int n = 0; n <= MOST; n++) for (int k = 0; k < 5; k++) progs[n][k].frame = -1;
    for (thinker_t *t = thinkercap.next; t != &thinkercap; t = t->next) if (t->function.acp1 == (actionf_p1)P_MobjThinker) { spritedef_t *d = &sprites[((mobj_t *)t)->sprite]; for (int i = 0; i < d->numframes; i++) for (int k = 0; k < (d->spriteframes[i].rotate ? 8 : 1); k++) pic(firstspritelump + d->spriteframes[i].lump[k]); }
    fprintf(stderr, "E%dM%d: %d lines, %d floors, %d fixed lights\n", gameepisode, gamemap, numlines, numsubsectors, nfixed);
}
void DG_DrawFrame(void) {
    static int fr = -1, level = -1, from, to, step, last_time, shown, slow, calls, faces; static const char *out; static double since, worst, before;
    player_t *p = &players[displayplayer]; int playing = gamestate == GS_LEVEL && p->mo && leveltime;
    static int ready; if (!playing && !live) return;
    if (!ready++) { from = arg("-from", 0); to = arg("-to", 1 << 30); step = arg("-step", 1); lit = arg("-lit", 1); int i = M_CheckParm("-out"); out = i ? myargv[i + 1] : "f"; level = -1; start(); since = before = mark_ = now(); }
    if (playing) {
        fr++;
        if (level != gameepisode * 100 + gamemap || leveltime < last_time) { level = gameepisode * 100 + gamemap; new_level(); }
        last_time = leveltime; if (M_CheckParm("-count")) { printf("%d %d %d\n", fr, bytes(), p->extralight); }
        float a = (float)((double)p->mo->angle / 4294967296.0 * 2 * M_PI); ca = cosf(a); sa = sinf(a); fwd = V(ca, sa, 0); side = V(sa, -ca, 0); eye = V(F(p->mo->x), F(p->mo->y), F(p->viewz)); pick_lights();
    }
    if (live && tune_jump) D_AdvanceDemo();
    double hold = now(); int again = 0;
    while (live || bench) {
        if (live) { lit = tune[T_LIT]; res_ = 1 + tune[T_SIZE]; if (smooth_ != tune[T_SMOOTH]) filter(); if (again && playing) pick_lights(); }
        if (playing && !automapactive) { draw(); calls += ncalls; faces += nfaces; } else { glBindFramebuffer(GL_FRAMEBUFFER, fout); glViewport(0, 0, W, H); glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT); keyed = gamestate != GS_LEVEL ? 0 : keyed; overlay(0); }
        if (live && tune_wants_picture()) { static byte px[W * H * 4]; glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, px); tune_picture(px, W, H); }
        if (live) kms_present(1); else glFinish();
        double t = now(), d = t - before; static double said; static int drawn; drawn++; if (live && t - said > 1000) { char what[40] = "Title picture"; if (playing) sprintf(what, "Demo %d: E%dM%d", demosequence == 1 ? 1 : demosequence == 3 ? 2 : demosequence == 5 ? 3 : 4, gameepisode, gamemap); tune_now(1000 * drawn / (t - said), what); said = t; drawn = 0; }
        before = t; if (d > worst) worst = d;
        slow += d > 34; took(6); shown++;
        if (shown == 175) { if (bench || live) fprintf(stderr, "%d frames, %.1f ms each (%.1f a second), worst %.0f, over 34 ms: %d. Game %.1f, scene %.1f, shadows %.1f (%.1f sides), walls and things %.1f (%.0f calls), lights %.1f, sky and weapon %.1f, last steps %.1f, wait %.1f\n", shown, (t - since) / shown, 1000 * shown / (t - since), worst, slow, spent[0] / shown, spent[1] / shown, spent[2] / shown, (double)faces / shown, spent[3] / shown, (double)calls / shown, spent[7] / shown, spent[4] / shown, spent[5] / shown, spent[6] / shown); shown = slow = calls = faces = 0; worst = 0; since = t; memset(spent, 0, sizeof spent); }
        // paused or in slow motion: draw the same moment again, so that changes on the page still show
        static const int part[4] = { 0, 4, 2, 1 }; int k = part[tune[T_SPEED] & 3]; if (!live || !playing || tune_jump || k == 1 || (k && t - hold >= (k - 1) * 28.6)) { if (again) held += t - hold; break; }
        again = 1;
    }
    if (!live && !bench && fr >= from && fr <= to && (fr - from) % step == 0 && !M_CheckParm("-count")) { draw(); save(fr, out); if (glGetError()) fprintf(stderr, "GL error in frame %d\n", fr); }
    if (fr >= to) exit(0);
}
int main(int c, char **v) { doomgeneric_Create(c, v); for (;;) doomgeneric_Tick(); }
