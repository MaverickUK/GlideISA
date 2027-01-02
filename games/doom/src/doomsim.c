// doomsim: how Doom could look on the Glide ISA card. A simulation, not a driver.
// Doom's own engine (id's released source, by way of doomgeneric) plays a recorded demo. Its software picture is kept to compare with. What the Pi would draw
// is drawn here with OpenGL ES 2, as on the Pi: the level as real 3D, with lamps, fireballs and gunfire that light the room and cast shadows.
//   doomsim -iwad doom.wad -live                  on the monitor, in real time: Doom's own loop of title pictures and demos
//   doomsim -iwad doom.wad -timedemo demo1 -lit 1 -from 100 -to 200 -out /tmp/f      -> /tmp/f_00100.ppm (ours) and /tmp/o_00100.ppm (the original)
// GPL-2.0-or-later, as it becomes part of Doom.
#include <strings.h>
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
#include "../../lit/lit.h"
extern int skyflatnum, skytexture, numflats, leveltime;
#define F(x) ((float)(x) / 65536.0f)
// ------------------------------------------------------------ textures
static tex_t *walls, *flats, *pics; static uint32_t pal[256]; static int nwall;
static char (*wallname)[9];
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
static void pick_lights(void) {
    nall = 0;
    for (int i = 0; i < nfixed; i++) { light_t l = fixed_[i]; const sector_t *by = l.by; float b = (float)by->lightlevel / 255; l.at.z += l.now == 2 ? (F(by->floorheight) + F(by->ceilingheight)) / 2 : l.at.z < 0 ? F(by->ceilingheight) : F(by->floorheight); l.now = 0; l.rgb = V(l.rgb.x * b, l.rgb.y * b, l.rgb.z * b); all[nall++] = l; }
    for (thinker_t *t = thinkercap.next; t != &thinkercap; t = t->next) if (t->function.acp1 == (actionf_p1)P_MobjThinker) thing_light((mobj_t *)t);
    player_t *p = &players[displayplayer]; static const int key = 0;
    sort_ = K_GUN; if (p->extralight) light(all, &nall, 4096, add(add(eye, fwd, 26), V(0, 0, 1), -10), V(1, .78f, .42f), 1.7f * (float)p->extralight, 420, &key, p->mo, 1, NULL);
    choose_lights();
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

// ------------------------------------------------------------ which walls and floors can be seen: Doom's own way, from front to back, until every column is full
static int *line_at[2]; static char full_[W]; static int left_; static int *room;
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

static void casters(mobj_t **m, int nm) {
    for (int i = 0; i < NL; i++) { cast[i].a = ndr; light_t *l = &slot[i].l; float r = l->reach;
        if (slot[i].w > 0) for (int k = 0; k < nm; k++) { v3 d = V(F(m[k]->x) - l->at.x, F(m[k]->y) - l->at.y, F(m[k]->z) - l->at.z); if (m[k] == l->own || dot(d, d) > r * r || hypotf(d.x, d.y) < 14 || m[k]->frame & FF_FULLBRIGHT) continue; thing(m[k], l->at, d, 2); }
        cast[i].b = ndr; }
}
// Messages and the status bar over our picture, or all of Doom's own. In our picture's place Doom leaves one colour, which is seen through
#define KEY 251
static int keyed; static uint32_t flat_now[320 * 200];
static void flat_picture(int over) {
    int top = over && !keyed ? 168 : 0; for (int i = 0; i < 64000; i++) flat_now[i] = i < top * 320 || (i < 168 * 320 && I_VideoBuffer[i] == KEY && keyed) ? 0 : pal[I_VideoBuffer[i]];
    overlay(flat_now, over);
}
static void draw(void) {
    player_t *p = &players[displayplayer]; static mobj_t *m[4096]; int nm = 0; took(0); frame_++; ncalls = nfaces = 0;
    build(); int level = ndr; nseen = 0; memset(full_, 0, sizeof full_); left_ = W; walk(numnodes - 1);
    for (thinker_t *t = thinkercap.next; t != &thinkercap; t = t->next) if (t->function.acp1 == (actionf_p1)P_MobjThinker && nm < 4096) { mobj_t *o = (mobj_t *)t; if (!(o->flags & MF_NOSECTOR)) m[nm++] = o; }
    for (int i = 0; i < nm; i++) { if (m[i] == p->mo || room[m[i]->subsector->sector - sectors] != frame_) continue; v3 d = V(F(m[i]->x) - eye.x, F(m[i]->y) - eye.y, 0); float z = dot(d, fwd); if (z < 4 || fabsf(dot(d, side)) > z + 64) continue; thing(m[i], eye, fwd, m[i]->flags & MF_SHADOW ? 4 : 2); }
    int things = ndr; if (lit && tune[T_SHADOWS]) casters(m, nm);
    scene_ready(level); paint(level, things); paint_sky(wall(skytexture)->id);
    sprites_ready();                                     // the weapon: lit by what falls on the player
    float lv = (float)(p->mo->subsector->sector->lightlevel / 16), b = 1 - fminf(31, fmaxf(0, (15 - lv) * 4 - 23)) / 32; v3 c = light_here(b, p->mo); if (lit && p->extralight) c = add(c, V(1, .78f, .42f), .5f);
    for (int i = 0; i < NUMPSPRITES; i++) { pspdef_t *s = &p->psprites[i]; if (!s->state) continue; spriteframe_t *sf = &sprites[s->state->sprite].spriteframes[s->state->frame & FF_FRAMEMASK]; tex_t *t = pic(firstspritelump + sf->lump[0]); int full = (s->state->frame & FF_FULLBRIGHT) != 0;
        float x = F(s->sx) - (float)t->left, y = F(s->sy) - (float)t->top - 16, x0 = x / 160 - 1, x1 = (x + (float)t->w) / 160 - 1, y0 = 1 - y / 84, y1 = 1 - (y + (float)t->h) / 84; sprite(t, x0, y0, x1, y1, c, full); }
    finish(fminf((float)p->damagecount / 100, .5f), fminf((float)p->bonuscount / 60, .15f), p->fixedcolormap == 32, 1); flat_picture(1); took(5);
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
void DG_Init(void) {}
void DG_SleepMs(uint32_t ms) { if (live) usleep(ms * 1000); }
uint32_t DG_GetTicksMs(void) { static uint32_t t; static double from; if (!live) return t += 3; if (from == 0) from = now(); return (uint32_t)(now() - from - held); }
int DG_GetKey(int *p, unsigned char *k) { (void)p; (void)k; return 0; }
void DG_SetWindowTitle(const char *t) { (void)t; }
// Doom's own drawing of the 3D view is needed only to compare with. Otherwise the view is filled with one colour, and ours shows through it, under the messages
void __real_R_RenderPlayerView(player_t *p);
void __wrap_R_RenderPlayerView(player_t *p) { keyed = !both && !raw_; if (keyed) memset(I_VideoBuffer, KEY, 320 * 168); else __real_R_RenderPlayerView(p); }
// The page can start a demo, or play one again and again. Doom counts through its title pictures and demos: 1, 3, 5 and 6 are the demos
extern int demosequence; void D_AdvanceDemo(void); void __real_D_DoAdvanceDemo(void); static const int place[5] = { 0, 1, 3, 5, 6 };
void __wrap_D_DoAdvanceDemo(void) {
    int j = tune_jump; if (j) { demosequence = place[j] - 1; tune_jump = 0; } else if (live && tune[T_REPEAT] && (demosequence == 1 || demosequence == 3 || demosequence >= 5)) demosequence--;
    __real_D_DoAdvanceDemo();
}
static void new_level(void) {
    npts = 0; polys = realloc(polys, sizeof *polys * (size_t)numsubsectors); memset(polys, 0, sizeof *polys * (size_t)numsubsectors); float box[4][2] = { { -33000, -33000 }, { -33000, 33000 }, { 33000, 33000 }, { 33000, -33000 } }; carve(numnodes - 1, box, 4); find_fixed();
    of_line = realloc(of_line, sizeof *of_line * (size_t)numlines); of_floor = realloc(of_floor, sizeof *of_floor * (size_t)numsubsectors); for (int k = 0; k < 2; k++) { free(line_at[k]); line_at[k] = calloc((size_t)numlines, sizeof(int)); }
    free(room); room = calloc((size_t)numsectors, sizeof *room); forget_lights();
    for (thinker_t *t = thinkercap.next; t != &thinkercap; t = t->next) if (t->function.acp1 == (actionf_p1)P_MobjThinker) { spritedef_t *d = &sprites[((mobj_t *)t)->sprite]; for (int i = 0; i < d->numframes; i++) for (int k = 0; k < (d->spriteframes[i].rotate ? 8 : 1); k++) pic(firstspritelump + d->spriteframes[i].lump[k]); }
    fprintf(stderr, "E%dM%d: %d lines, %d floors, %d fixed lights\n", gameepisode, gamemap, numlines, numsubsectors, nfixed);
}
void DG_DrawFrame(void) {
    static int fr = -1, level = -1, last_time, ready; player_t *p = &players[displayplayer]; int playing = gamestate == GS_LEVEL && p->mo && leveltime;
    if (!playing && !live) return;
    if (!ready++) { lit_start("doom-look.txt"); load_names(); mark_ = now(); }
    if (playing) {
        fr++; if (level != gameepisode * 100 + gamemap || leveltime < last_time) { level = gameepisode * 100 + gamemap; new_level(); }
        last_time = leveltime; if (M_CheckParm("-count")) printf("%d %d %d\n", fr, bytes(), p->extralight);
        float a = (float)((double)p->mo->angle / 4294967296.0 * 2 * M_PI); ca = cosf(a); sa = sinf(a); fwd = V(ca, sa, 0); side = V(sa, -ca, 0); eye = V(F(p->mo->x), F(p->mo->y), F(p->viewz)); pick_lights();
    }
    if (live && tune_jump) D_AdvanceDemo();
    if (live || bench) {
        char what[40] = "Title picture"; if (playing) sprintf(what, "Demo %d: E%dM%d", demosequence == 1 ? 1 : demosequence == 3 ? 2 : demosequence == 5 ? 3 : 4, gameepisode, gamemap);
        double began = now(); int more = 0;
        for (;;) {
            if (live) { lit = tune[T_LIT]; res_ = 1 + tune[T_SIZE]; filter(); if (more) pick_lights(); }
            if (playing && !automapactive) draw(); else { blank(); if (gamestate != GS_LEVEL) keyed = 0; flat_picture(0); }
            show(what); if (!playing || !again(began)) break;
            more = 1;
        }
        if (more) held += now() - began;
    } else if (fr >= from_ && fr <= to_ && (fr - from_) % step_ == 0 && !M_CheckParm("-count")) { draw(); static uint32_t orig[64000]; for (int i = 0; i < 64000; i++) orig[i] = pal[I_VideoBuffer[i]]; save(fr, orig); }
    if (fr >= to_) exit(0);
}
const tune_game_t tune_game = { "Doom", "Doom, 1993", "Lamps|Slime and lava|Torches and candles|Fireballs and explosions|Gunfire|Items", 4 };
int main(int c, char **v) { option(c, v); doomgeneric_Create(c, v); for (;;) doomgeneric_Tick(); }
