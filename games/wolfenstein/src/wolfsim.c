// wolfsim: how Wolfenstein 3D could look on the Glide ISA card. A simulation, not a driver.
// Wolfenstein's own engine (id's released source, by way of Wolf4SDL) plays its demos. What the Pi would draw is drawn by games/lit: the same moment, with lamps and gunfire that light the rooms.
// The demos move 17.5 times a second, so the places in between are worked out too, for smooth movement.
//   wolfsim -live                                          on the monitor, in real time, with a web page
//   wolfsim -demo 1 -from 100 -to 200 -step 50 -out /tmp/f   -> /tmp/f_00100.ppm. Run it in the folder with the .wl6 files
// GPL-2.0-or-later, as it becomes part of Wolf4SDL.
#include "wl_def.h"
#pragma pack()
#undef abs
#undef W
#undef H
#undef U
#undef V
#undef F
#include "../../lit/lit.h"
#define F(x) ((float)(x) / 1024.0f)                      // the game's 65536 to a wall is 64 here. Its y goes down the map, ours up
extern doorobj_t doorobjlist[]; extern statobj_t statobjlist[]; extern statobj_t *laststatobj; extern word pwallpos; extern int damagecount, bonuscount; extern byte vgaCeiling[]; extern SDL_Color gamepal[], curpal[];
extern boolean fizzlein; extern int8_t *demoptr, *lastdemoptr; extern int weaponscale[]; int CalcRotate(objtype *ob);

// ------------------------------------------------------------ pictures
static tex_t pages[2048], pics[2048], floor_[2][256]; static uint32_t rgb(int c) { return 0xff000000u | (uint32_t)gamepal[c].r | (uint32_t)gamepal[c].g << 8 | (uint32_t)gamepal[c].b << 16; }
static tex_t *page(int n) {                              // a wall: 64 x 64, by columns
    tex_t *t = &pages[n]; if (t->id) return t;
    const byte *p = PM_GetPage(n); uint32_t px[4096]; for (int x = 0; x < 64; x++) for (int y = 0; y < 64; y++) px[y * 64 + x] = rgb(p[x * 64 + y]);
    t->w = t->h = 64; t->id = upload(px, 64, 64, 0); t->bump = bumps(px, 64, 64); return t;
}
static tex_t *pic(int n) {                               // a thing: 64 x 64, seen through where nothing is drawn
    tex_t *t = &pics[n]; if (t->id) return t;
    const byte *p = PM_GetSpritePage(n); uint32_t px[4096] = { 0 }; int left = p[0] | p[1] << 8, right = p[2] | p[3] << 8;
    for (int x = left; x <= right && x < 64; x++) for (const byte *q = p + (p[4 + (x - left) * 2] | p[5 + (x - left) * 2] << 8); q[0] | q[1]; q += 6) { int end = (q[0] | q[1] << 8) / 2, from = (q[4] | q[5] << 8) / 2, o = (short)(q[2] | q[3] << 8); for (int y = from; y < end && y < 64; y++) px[y * 64 + x] = rgb(p[o + y]); }
    // only the part with something in it, and a clear edge: working out lights for empty pixels costs as much as for full ones
    int x0 = 64, x1 = 0, y0 = 64, y1 = 0; for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) if (px[y * 64 + x]) { if (x < x0) x0 = x; if (x > x1) x1 = x; if (y < y0) y0 = y; if (y > y1) y1 = y; }
    if (x0 > x1) x0 = x1 = y0 = y1 = 32; x0 = x0 ? x0 - 1 : 0; y0 = y0 ? y0 - 1 : 0; x1 = x1 < 63 ? x1 + 1 : 63; y1 = y1 < 63 ? y1 + 1 : 63;
    t->w = x1 - x0 + 1; t->h = y1 - y0 + 1; t->left = x0; t->top = y0; uint32_t part_[4096]; for (int y = 0; y < t->h; y++) memcpy(part_ + y * t->w, px + (y + y0) * 64 + x0, (size_t)t->w * 4);
    t->id = upload(part_, t->w, t->h, 1); return t;
}
// The game's floors and ceilings are one plain colour. Ours are that colour too, as worn stone tiles, so that the lights have something to fall on
static tex_t *plain(int colour, int ceiling) {
    tex_t *t = &floor_[ceiling][colour]; static int style_[2][256]; int tiles = tune[T_FLOORS] && lit; if (t->id && style_[ceiling][colour] == tiles) return t;
    uint32_t px[4096], c = rgb(colour); unsigned r = 12345 + (unsigned)ceiling; float n[64][64]; for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) { r = r * 1103515245u + 12345; n[y][x] = (float)(r >> 16 & 255) / 255 - 0.5f; }
    for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) {
        int s = ceiling ? 64 : 32, tx = x % s, ty = y % s, cell = (x / s) * 3 + (y / s) * 5; float soft = 0; for (int j = -2; j <= 2; j++) for (int i = -2; i <= 2; i++) soft += n[(y + j) & 63][(x + i) & 63] / 25;
        float k = 1.06f + n[y][x] * 0.07f + soft * 0.9f + (float)(cell % 4 - 1) * 0.03f; if (!tx || !ty) k = 0.68f; else if (tx == 1 || ty == 1) k *= 1.1f; else if (tx == s - 1 || ty == s - 1) k *= 0.88f;
        if (!tiles) k = 1;
        uint32_t o = 0xff000000u; for (int b = 0; b < 24; b += 8) { float v = (float)(c >> b & 255) * k; o |= (uint32_t)(v > 255 ? 255 : v) << b; } px[y * 64 + x] = o; }
    if (t->id) { glDeleteTextures(1, &t->id); glDeleteTextures(1, &t->bump); for (int i = 0; i < nmade; i++) if (made[i] == t->id) made[i--] = made[--nmade]; }
    style_[ceiling][colour] = tiles; t->w = t->h = 64; t->id = upload(px, 64, 64, 0); t->bump = bumps(px, 64, 64); return t;
}

// ------------------------------------------------------------ where everything is, now and one move ago
typedef struct { float x, y; } spot_t; static struct { const objtype *o; spot_t at; } was[MAXACTORS]; static int nwas; static spot_t me0, me1; static float turn0, turn1, door0[MAXDOORS], door1[MAXDOORS], push0, push1; static int push_x, push_y, fresh = 1;
static float part = 1;                                   // how far from the last place to this one
static float between(float a, float b) { return a + (b - a) * part; }
static spot_t spot(const objtype *o) {
    spot_t to = { F(o->x), -F(o->y) }; for (int i = 0; i < nwas; i++) if (was[i].o == o) { float dx = to.x - was[i].at.x, dy = to.y - was[i].at.y; if (dx * dx + dy * dy < 64 * 64) return (spot_t){ between(was[i].at.x, to.x), between(was[i].at.y, to.y) }; break; }
    return to;
}
static void before_move(void) {                          // call before the game moves things
    nwas = 0; if (!player) return;
    for (objtype *o = player; o && nwas < MAXACTORS; o = o->next) { was[nwas].o = o; was[nwas++].at = (spot_t){ F(o->x), -F(o->y) }; }
    me0 = me1; turn0 = turn1; memcpy(door0, door1, sizeof door0); push0 = push1;
}
static void after_move(void) {
    me1 = (spot_t){ F(player->x), -F(player->y) }; turn1 = (float)player->angle; for (int i = 0; i < doornum; i++) door1[i] = (float)doorobjlist[i].position / 1024; push1 = pwallstate ? (float)pwallpos : 0;
    if (pwallstate && (push_x != pwallx || push_y != pwally)) { push0 = 0; push_x = pwallx; push_y = pwally; }
    if (push1 < push0) push0 = push1;
    while (turn1 - turn0 > 180) turn0 += 360; while (turn0 - turn1 > 180) turn0 -= 360;
    float dx = me1.x - me0.x, dy = me1.y - me0.y; if (fresh || dx * dx + dy * dy > 64 * 64) { me0 = me1; turn0 = turn1; memcpy(door0, door1, sizeof door0); push0 = push1; fresh = 0; }
}

// ------------------------------------------------------------ the level
static int of_tile[64][64][2];                           // the first draw and how many, for each open square: its floor, ceiling and the walls around it
static void flat_quad(tex_t *t, int kind, v3 a, v3 b, float z0, float z1, float u0, float u1, v3 n) {     // upright, a on the left
    begin(t, kind); v3 q[4] = { V(a.x, a.y, z1), V(b.x, b.y, z1), V(b.x, b.y, z0), V(a.x, a.y, z0) }; float uu[4] = { u0, u1, u1, u0 }, v1 = 1 - z0 / 64, v0 = 1 - z1 / 64, vv[4] = { v0, v0, v1, v1 }; static const int o[6] = { 0, 1, 2, 0, 2, 3 };
    for (int i = 0; i < 6; i++) put(q[o[i]], uu[o[i]], vv[o[i]], n, 255, 0, 0, 64);
}
static int is_open(int x, int y) { return x >= 0 && y >= 0 && x < 64 && y < 64 && (!tilemap[x][y] || tilemap[x][y] & BIT_DOOR || tilemap[x][y] == BIT_WALL); }
static void build(float ex, float ey) {                  // the squares near enough to be seen or to cast a shadow
    nvx = ndr = 0; tex_t *fl = plain(0x19, 0), *ce = plain(vgaCeiling[gamestate.episode * 10 + gamestate.mapon], 1);
    for (int x = 0; x < 64; x++) for (int y = 0; y < 64; y++) {
        of_tile[x][y][0] = ndr; of_tile[x][y][1] = 0; if (!is_open(x, y)) continue;
        float X = (float)x * 64, Y = (float)-y * 64, dx = X + 32 - ex, dy = Y - 32 - ey; if (!spotvis[x][y] && dx * dx + dy * dy > 1100 * 1100) continue;
        for (int up = 0; up < 2; up++) { begin(up ? ce : fl, 0); float z = up ? 64 : 0; static const float c[6][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 0 }, { 1, 1 }, { 0, 1 } }; for (int i = 0; i < 6; i++) put(V(X + c[i][0] * 64, Y - c[i][1] * 64, z), c[i][0], c[i][1], V(0, 0, up ? -1 : 1), 255, 0, -1e3f, 1e4f); }
        // west, east, north, south: each wall as seen from inside the square, left to right
        const struct { int x, y; v3 a, b, n; } s[4] = { { -1, 0, V(X, Y - 64, 0), V(X, Y, 0), V(1, 0, 0) }, { 1, 0, V(X + 64, Y, 0), V(X + 64, Y - 64, 0), V(-1, 0, 0) }, { 0, -1, V(X, Y, 0), V(X + 64, Y, 0), V(0, -1, 0) }, { 0, 1, V(X + 64, Y - 64, 0), V(X, Y - 64, 0), V(0, 1, 0) } };
        for (int k = 0; k < 4; k++) { int nx = x + s[k].x, ny = y + s[k].y; if (nx < 0 || ny < 0 || nx > 63 || ny > 63 || is_open(nx, ny)) continue; int t = tilemap[nx][ny] & 63, side_ = k < 2;
            flat_quad(page(tilemap[x][y] & BIT_DOOR ? DOORWALL + 2 + side_ : side_ ? vertwall[t] : horizwall[t]), 0, s[k].a, s[k].b, 0, 64, 0, 1, s[k].n); }
        if (tilemap[x][y] & BIT_DOOR) { int d = tilemap[x][y] & 127; float p = between(door0[d], door1[d]), e = 1 - p / 64; int lock_ = doorobjlist[d].lock, pg = DOORWALL + (lock_ == dr_normal ? 0 : lock_ == dr_elevator ? 4 : 6) + doorobjlist[d].vertical;
            if (p < 64) for (int b = 0; b < 2; b++) { float o = b ? .5f : -.5f;      // two faces, a little apart
                if (doorobjlist[d].vertical) { v3 i = V(X + 32 + o, Y - p, 0), j = V(X + 32 + o, Y - 64, 0); flat_quad(page(pg), 0, b ? j : i, b ? i : j, 0, 64, b ? e : 0, b ? 0 : e, V(b ? 1 : -1, 0, 0)); }
                else { v3 i = V(X + p, Y - 32 + o, 0), j = V(X + 64, Y - 32 + o, 0); flat_quad(page(pg), 0, b ? j : i, b ? i : j, 0, 64, b ? e : 0, b ? 0 : e, V(0, b ? 1 : -1, 0)); } } }
        if (pwallstate && x == pwallx && y == pwally) { static const int dir[4][2] = { { 0, -1 }, { 1, 0 }, { 0, 1 }, { -1, 0 } }; float p = between(push0, push1), L = X + (float)dir[pwalldir & 3][0] * p, T = Y - (float)dir[pwalldir & 3][1] * p; int t = pwalltile & 63;      // a wall that is being pushed
            flat_quad(page(vertwall[t]), 0, V(L, T, 0), V(L, T - 64, 0), 0, 64, 0, 1, V(-1, 0, 0)); flat_quad(page(vertwall[t]), 0, V(L + 64, T - 64, 0), V(L + 64, T, 0), 0, 64, 0, 1, V(1, 0, 0)); flat_quad(page(horizwall[t]), 0, V(L + 64, T, 0), V(L, T, 0), 0, 64, 0, 1, V(0, 1, 0)); flat_quad(page(horizwall[t]), 0, V(L, T - 64, 0), V(L + 64, T - 64, 0), 0, 64, 0, 1, V(0, -1, 0)); }
        of_tile[x][y][1] = ndr - of_tile[x][y][0];
    }
}
// Which squares can be seen: one ray for each column, as the game does. Nearest first
static byte in_view[64][64];
static void look(void) {
    static struct { int x, y; float d; } l[4096]; int n = 0; memset(in_view, 0, sizeof in_view); nseen = 0;
    for (int c = -2; c <= W + 2; c++) {
        float k = ((float)c * 2 / W - 1) / wide, dx = fwd.x + side.x * k, dy = -(fwd.y + side.y * k), px = eye.x / 64, py = -eye.y / 64; int x = (int)floorf(px), y = (int)floorf(py), sx = dx < 0 ? -1 : 1, sy = dy < 0 ? -1 : 1; if (fabsf(dx) < 1e-6f) dx = 1e-6f; if (fabsf(dy) < 1e-6f) dy = 1e-6f;
        float ix = fabsf(1 / dx), iy = fabsf(1 / dy), tx = (sx > 0 ? (float)x + 1 - px : px - (float)x) * ix, ty = (sy > 0 ? (float)y + 1 - py : py - (float)y) * iy, in = 0;
        for (int i = 0; i < 128; i++) {
            if (x < 0 || y < 0 || x > 63 || y > 63 || (!is_open(x, y) && i)) break;
            if (!in_view[x][y]) { in_view[x][y] = 1; l[n].x = x; l[n].y = y; l[n++].d = ((float)x + .5f - px) * ((float)x + .5f - px) + ((float)y + .5f - py) * ((float)y + .5f - py); }
            float next = fminf(tx, ty);
            if (tilemap[x][y] & BIT_DOOR) { int d = tilemap[x][y] & 127, v = doorobjlist[d].vertical; float t = ((v ? (float)x : (float)y) + .5f - (v ? px : py)) / (v ? dx : dy); if (t > in && t < next) { float at = v ? py + dy * t - (float)y : px + dx * t - (float)x; if (at > between(door0[d], door1[d]) / 64) break; } }
            in = next; if (tx < ty) { tx += ix; x += sx; } else { ty += iy; y += sy; }
        }
    }
    for (int i = 1; i < n; i++) { typeof(l[0]) t = l[i]; int j = i; for (; j && l[j - 1].d > t.d; j--) l[j] = l[j - 1]; l[j] = t; }
    for (int i = 0; i < n; i++) for (int k = 0; k < of_tile[l[i].x][l[i].y][1]; k++) see(of_tile[l[i].x][l[i].y][0] + k);
}

// ------------------------------------------------------------ things, and the light they give
enum { L_LAMP, L_FIRE, L_GUN, L_ITEM };
typedef struct { const void *key; float x, y; int shape; } thing_t; static thing_t things_[MAXACTORS + MAXSTATS]; static int nthings; static int guns[MAXACTORS + MAXSTATS];
static int gives(int s) {                                // which kind of light a picture gives, or -1
    switch (s) { case SPR_STAT_3: case SPR_STAT_4: case SPR_STAT_14: return L_LAMP; case SPR_STAT_45: case SPR_FIRE1: case SPR_FIRE2: case SPR_BOOM_1: case SPR_BOOM_2: return L_FIRE;
        case SPR_STAT_20: case SPR_STAT_21: case SPR_STAT_29: case SPR_STAT_30: case SPR_STAT_31: case SPR_STAT_32: case SPR_STAT_33: return L_ITEM;
        case SPR_GRD_SHOOT3: case SPR_SS_SHOOT3: case SPR_MUT_SHOOT2: case SPR_MUT_SHOOT4: case SPR_OFC_SHOOT3: case SPR_BOSS_SHOOT2: case SPR_BOSS_SHOOT3: case SPR_FAKE_SHOOT: case SPR_MECHA_SHOOT2: case SPR_MECHA_SHOOT3: case SPR_HITLER_SHOOT2: case SPR_HITLER_SHOOT3: case SPR_GIFT_SHOOT2: case SPR_GRETEL_SHOOT2: case SPR_GRETEL_SHOOT3: case SPR_FAT_SHOOT2: case SPR_FAT_SHOOT3: case SPR_FAT_SHOOT4: return L_GUN; }
    return s >= SPR_ROCKET_1 && s <= SPR_ROCKET_8 ? L_FIRE : -1;
}
static void list_things(void) {
    nthings = 0;
    for (statobj_t *s = statobjlist; s != laststatobj; s++) if (s->shapenum != -1) things_[nthings++] = (thing_t){ s, (float)s->tilex * 64 + 32, -(float)s->tiley * 64 - 32, s->shapenum };
    for (objtype *o = player->next; o; o = o->next) { int s = o->state->shapenum; if (!s) continue; if (s == -1) s = o->temp1; if (o->state->rotate) { spot_t at = spot(o); float a = atan2f(at.y - eye.y, at.x - eye.x) * 180 / (float)M_PI, h = o->obclass == rocketobj || o->obclass == hrocketobj ? (float)o->angle : (float)(o->dir < 8 ? o->dir * 45 : 0);
            s += o->state->rotate == 2 ? 0 : ((int)floorf((a - 180 - h + 22.5f) / 45 + 64) & 7); }
        spot_t at = spot(o); if (nthings < MAXACTORS + MAXSTATS) things_[nthings++] = (thing_t){ o, at.x, at.y, s }; }
}
static int firing(void) { int f = gamestate.weaponframe; return gamestate.weapon == wp_pistol ? f == 2 : gamestate.weapon == wp_machinegun ? f == 2 : gamestate.weapon == wp_chaingun ? f == 2 || f == 3 : 0; }
static void list_lights(void) {
    nall = 0; float t = (float)now();
    for (int i = 0; i < nthings; i++) { thing_t *m = &things_[i]; int k = gives(m->shape); if (k < 0) continue; sort_ = k; v3 c = V(1, .75f, .4f), at = V(m->x, m->y, 32); float s = 1, reach = 300;
        switch (m->shape) {
            case SPR_STAT_3: c = V(1, .95f, .62f); s = 3; reach = 340; at.z = 40; break;            // floor lamp
            case SPR_STAT_4: c = V(1, .8f, .42f); s = 3.1f; reach = 370; at.z = 50; break;             // chandelier
            case SPR_STAT_14: c = V(.92f, 1, .78f); s = 3.1f; reach = 350; at.z = 53; break;             // ceiling lamp
            case SPR_STAT_45: c = V(1, .45f, .15f); s = .8f + .1f * sinf(t / 90) + .06f * sinf(t / 37); reach = 200; at.z = 20; break;      // stove
            case SPR_BOOM_1: case SPR_BOOM_2: c = V(1, .6f, .22f); s = 5; reach = 520; break;
            case SPR_FIRE1: case SPR_FIRE2: c = V(1, .35f, .12f); s = 2.4f; break;
            case SPR_STAT_21: c = V(.3f, .8f, 1); s = .6f; reach = 120; at.z = 8; break; case SPR_STAT_33: c = V(.4f, .6f, 1); s = 1; reach = 200; break;
            default: if (k == L_ITEM) { c = V(1, .85f, .3f); s = .5f; reach = 110; at.z = 10; } else if (k == L_FIRE) { c = V(1, .6f, .25f); s = 1.6f; } else { c = V(1, .72f, .36f); s = 3.8f; reach = 350; float dx = eye.x - m->x, dy = eye.y - m->y, l = hypotf(dx, dy) + .1f; at.x += dx / l * 14; at.y += dy / l * 14; at.z = 36; } }
        light(all, &nall, 4096, at, c, s, reach, m->key, m->key, k == L_GUN || m->shape == SPR_BOOM_1 || (k == L_FIRE && m->shape != SPR_STAT_45), NULL); }
    static const int key = 0; sort_ = L_GUN; if (firing()) light(all, &nall, 4096, add(add(eye, fwd, 26), V(0, 0, 1), -8), V(1, .76f, .4f), 2.5f, 360, &key, player, 1, NULL);
    choose_lights();
}
static void stand(const thing_t *m, v3 away, int kind) { // a flat picture that faces against "away"
    tex_t *t = pic(m->shape); float l = hypotf(away.x, away.y); v3 s = V(away.y / l, -away.x / l, 0); int g = gives(m->shape), full = (g == L_LAMP && lit) || m->shape == SPR_FIRE1 || m->shape == SPR_FIRE2 || m->shape == SPR_BOOM_1;
    begin(t, kind); draw_t *d = &dr[ndr - 1]; d->own = m->key; d->mid = V(m->x, m->y, 0); d->glow = (float)full; float l_ = (float)t->left - 32, r_ = l_ + (float)t->w, h_ = 64 - (float)t->top, b_ = h_ - (float)t->h; v3 q[4] = { V(m->x + s.x * l_, m->y + s.y * l_, h_), V(m->x + s.x * r_, m->y + s.y * r_, h_), V(m->x + s.x * r_, m->y + s.y * r_, b_), V(m->x + s.x * l_, m->y + s.y * l_, b_) };
    static const float uu[4] = { 0, 1, 1, 0 }, vv[4] = { 0, 0, 1, 1 }; static const int o[6] = { 0, 1, 2, 0, 2, 3 }; for (int i = 0; i < 6; i++) put(q[o[i]], uu[o[i]], vv[o[i]], V(-away.x / l, -away.y / l, 0), 255, (float)full, 0, 1e4f);
}
static void casters(void) {
    for (int i = 0; i < NL; i++) { cast[i].a = ndr; light_t *l = &slot[i].l;
        if (slot[i].w > 0) { for (int k = 0; k < nthings; k++) { const thing_t *m = &things_[k]; v3 d = V(m->x - l->at.x, m->y - l->at.y, 0); float r = dot(d, d); if (m->key == l->own || r > l->reach * l->reach || r < 14 * 14 || gives(m->shape) == L_LAMP || gives(m->shape) == L_FIRE) continue; stand(m, d, 2); } }
        cast[i].b = ndr; }
}

// ------------------------------------------------------------ a frame
static uint32_t screen_[320 * 200], over_[320 * 200];    // the game's own picture as it is now, with its fades and flashes
static void place_eye(void) { float a = between(turn0, turn1) * (float)M_PI / 180; ca = cosf(a); sa = sinf(a); fwd = V(ca, sa, 0); side = V(sa, -ca, 0); eye = V(between(me0.x, me1.x) - ca * 21.75f, between(me0.y, me1.y) - sa * 21.75f, 32); }      // the game looks from a third of a wall behind the player
static void in_hand(int shape, v3 c, int full) {        // the weapon and the word Demo: 161 dots square, at the bottom
    tex_t *t = pic(shape); float k = 161.0f / 64 / 160, x = -80.5f / 160 + (float)t->left * k, y = 1 + 1 / 80.0f, d = (y + 1) / 64; sprite(t, x, y - (float)t->top * d, x + (float)t->w * k, y - (float)(t->top + t->h) * d, c, full);
}
static void draw(float fade) {
    took(0); frame_++; ncalls = nfaces = 0; place_eye(); list_things(); list_lights(); build(eye.x, eye.y); look(); int level = ndr;
    for (int i = 0; i < nthings; i++) { thing_t m = things_[i]; int x = (int)(m.x / 64), y = (int)(-m.y / 64), ok = 0; for (int j = -1; j < 2; j++) for (int k = -1; k < 2; k++) ok |= x + j >= 0 && x + j < 64 && y + k >= 0 && y + k < 64 && in_view[x + j][y + k]; if (!ok) continue;
        m.x -= fwd.x * 16; m.y -= fwd.y * 16; v3 d = V(m.x - eye.x, m.y - eye.y, 0); float z = dot(d, fwd); if (z < 20 || fabsf(dot(d, side)) > z + 48) continue; stand(&m, fwd, 2); }      // the game draws things a little nearer, out of the walls
    int things = ndr; if (lit && tune[T_SHADOWS]) casters();
    scene_ready(level); paint(level, things); sprites_ready(); v3 c = light_here(1, player);
    if (!gamestate.victoryflag && gamestate.weapon != -1) { if (lit && firing()) c = add(c, V(1, .76f, .4f), .5f); in_hand(weaponscale[gamestate.weapon] + gamestate.weaponframe, c, 0); }
    in_hand(SPR_DEMO, V(1, 1, 1), lit);
    finish(fminf((float)damagecount / 90, .5f), fminf((float)bonuscount / 60, .2f), 0, fade); memcpy(over_ + 160 * 320, screen_ + 160 * 320, 320 * 40 * 4); overlay(over_, 1); took(5);
}

// ------------------------------------------------------------ what the engine thinks is SDL
static uint32_t ticks_; static double from0_; static int in_level, demo_now = -1, only_demo = -1, fr = -1; static byte view_[320 * 160]; extern SDL_Surface *screenBuffer;
Uint32 SDL_GetTicks(void) { if (!live) return ticks_; if (from0_ == 0) from0_ = now(); return (Uint32)(now() - from0_ - held); }
static int hurry(void) { return live && !in_level && (tune_jump || (tune[T_REPEAT] && demo_now >= 0)); }      // no titles or fades on the way to a chosen demo
void SDL_Delay(Uint32 ms) { if (hurry()) return; if (live) usleep(ms * 1000); else ticks_ += ms ? ms : 1; }
SDL_Surface *SDL_CreateRGBSurface(Uint32 f, int w, int h, int depth, Uint32 r, Uint32 g, Uint32 b, Uint32 a) { (void)f; (void)r; (void)g; (void)b; (void)a; SDL_Surface *s = calloc(1, sizeof *s); s->format = calloc(1, sizeof *s->format); s->format->palette = calloc(1, sizeof(SDL_Palette)); s->format->BytesPerPixel = (Uint8)(depth / 8); s->w = w; s->h = h; s->pitch = w * depth / 8; s->pixels = calloc((size_t)s->pitch, (size_t)h); return s; }
void SDL_FreeSurface(SDL_Surface *s) { if (s) { free(s->format->palette); free(s->format); free(s->pixels); free(s); } }
int SDL_SetPaletteColors(SDL_Palette *p, const SDL_Color *c, int first, int n) { memcpy(p->colors + first, c, sizeof *c * (size_t)n); return 0; }
int SDL_FillRect(SDL_Surface *s, const SDL_Rect *r, Uint32 c) { if (!r && s->pitch == s->w) memset(s->pixels, (int)c, (size_t)(s->pitch * s->h)); return 0; }
int SDL_BlitSurface(SDL_Surface *from, const void *a, SDL_Surface *to, void *b) { (void)a; (void)b; const byte *p = from->pixels; uint32_t *o = to->pixels; for (int i = 0; i < from->w * from->h; i++) { SDL_Color c = from->format->palette->colors[p[i]]; o[i] = 0xff000000u | (uint32_t)c.r | (uint32_t)c.g << 8 | (uint32_t)c.b << 16; } return 0; }
int SDL_UpdateTexture(SDL_Texture *t, const SDL_Rect *r, const void *px, int pitch) { (void)t; (void)r; (void)pitch; memcpy(screen_, px, sizeof screen_); return 0; }
static void ready(void) { static int done; if (!done++) { lit_start("wolfenstein-look.txt"); mark_ = now(); } if (live) { lit = tune[T_LIT]; res_ = 1 + tune[T_SIZE]; filter(); } }
static char what_[40]; static int fresh_demo;
// The engine shows a picture: a title, a fade, or the first of a level. While the 3D view under it has not changed since the last move, it is our view that fades
void SDL_RenderPresent(SDL_Renderer *r) {
    (void)r; if (in_level == 2 || (!live && !bench) || hurry()) return;       // ours comes next, or nothing is shown
    ready(); if (in_level && !memcmp(view_, screenBuffer->pixels, sizeof view_)) { part = 1; draw((float)curpal[15].r / (float)(gamepal[15].r ? gamepal[15].r : 1)); } else { took(0); ncalls = nfaces = 0; blank(); overlay(screen_, 0); }
    show(in_level ? what_ : "Title picture");
}
// One step of a demo: which buttons, how far to turn and to walk. Before 1.4 a fourth byte says how many clock ticks it took; 1.4 always takes four
#ifdef APOGEE_1_1
static int step_tics(void) { int t = demoptr[3]; return t < 1 ? 1 : t > MAXTICS ? MAXTICS : t; }
enum { STEP = 4 };
// 1.1 drew its random numbers a little differently, and the guards with them. Of the 256 places to start, these follow the recordings best:
// demos 1 and 2 play to their end; 3 and 4 until the player dies, after three quarters and a little under half
static const int start_random[4] = { 166, 226, 189, 34 };
#else
static int step_tics(void) { return DEMOTICS; }
enum { STEP = 3 };
#endif
// The engine has moved everything and draws its own view. Ours follows, as often as there is time before its next move
void __real_ThreeDRefresh(void);
void __wrap_ThreeDRefresh(void) {
    int fizz = fizzlein; if (fizz) { __real_ThreeDRefresh(); memcpy(view_, screenBuffer->pixels, sizeof view_); return; }
    in_level = 2; __real_ThreeDRefresh(); in_level = 1; memcpy(view_, screenBuffer->pixels, sizeof view_); after_move(); fr++;
    sprintf(what_, "Demo %d: E%dM%d", demo_now + 1, gamestate.episode + gamestate.mapon / 10 + 1, gamestate.mapon % 10 + 1);      // the demos count floors from 0 to 59
    if (screenfaded) return before_move();               // the fade that follows shows it
    if (live || bench) {
        int next = step_tics();
        for (;;) {
            ready(); double began = now(); uint32_t due = (uint32_t)((lasttimecount + next) * 100 / 7); part = live ? 1 - (float)(int32_t)(due - SDL_GetTicks()) * 0.07f / (float)next : 1; part = fminf(fmaxf(part, 0), 1);
            draw(1); show(what_); if (!live || tune_jump) break;
            static const int slow[4] = { 0, 4, 2, 1 }; int k = slow[tune[T_SPEED] & 3]; held += (now() - began) * (k ? 1 - 1.0 / k : 1);      // paused, or in slow motion, the game's clock stands still or runs slower
            if (k && (int32_t)(due - SDL_GetTicks()) < 8) break;       // no time for one more
        }
    } else if (raw_ && fr >= from_ && fr <= to_) {          // a video: thirty pictures a second, whatever the length of a step
        static double at; double long_ = step_tics() / 70.0; for (ready(); at < long_; at += 1 / 30.0) { part = (float)(at / long_); draw(1); save(fr, screen_); } at -= long_;
    } else if (fr >= from_ && fr <= to_ && (fr - from_) % step_ == 0) { ready(); part = 1; draw(1); save(fr, screen_); } else { place_eye(); list_things(); list_lights(); }
    if (fr >= to_) exit(0);
    if (live && tune_jump) playstate = ex_completed;
    before_move();
}
extern boolean buttonheld[NUMBUTTONS];
extern int rndindex;
void PollControls(void) {
#ifdef APOGEE_1_1
    if (fresh_demo) rndindex = start_random[demo_now];
#endif
    fresh_demo = 0;
    tics = (longword)step_tics(); lasttimecount += tics; int32_t wait = lasttimecount * 100 / 7 - (int32_t)SDL_GetTicks(); if (wait > 0) SDL_Delay((Uint32)wait); else if (wait < -100) lasttimecount = GetTimeCount();
    memcpy(buttonheld, buttonstate, sizeof buttonstate); for (int i = 0; i < NUMBUTTONS; i++) buttonstate[i] = (demoptr[0] >> i) & 1;
    controlx = demoptr[1] * (int)tics; controly = demoptr[2] * (int)tics; demoptr += STEP; if (demoptr >= lastdemoptr) playstate = ex_completed;
}
// Nobody is at the keyboard. Each title stays for five seconds
void __wrap_IN_Ack(void) {}
boolean __wrap_IN_UserInput(longword delay) { uint32_t to = SDL_GetTicks() + (delay > 350 ? 350 : delay) * 100 / 7; while ((int32_t)(to - SDL_GetTicks()) > 0 && !hurry() && !bench && only_demo < 0) { if (live) SDL_RenderPresent(NULL); else SDL_Delay(50); } return false; }
void __real_PlayDemo(int n);
void __wrap_PlayDemo(int n) {
    static int next; (void)n; if (only_demo >= 0) next = only_demo; else if (tune_jump) { next = tune_jump - 1; tune_jump = 0; } else if (live && tune[T_REPEAT] && demo_now >= 0) next = demo_now;
    demo_now = next; next = (next + 1) % 4; if (viewsize != 20) NewViewSize(20); fresh = fresh_demo = 1; if (live || bench || (only_demo >= 0 && from_ < 900000)) { ready(); static int loaded; if ((live || bench) && !loaded++) for (int i = 0; i < PMSoundStart; i++) if (i < PMSpriteStart) page(i); else pic(i - PMSpriteStart);      // now, not in the middle of play
        forget_lights(); }
    __real_PlayDemo(demo_now); in_level = 0; fresh = 1; if (!live && only_demo >= 0) exit(0);
}
// No sound
boolean AdLibPresent, SoundBlasterPresent, SoundPositioned; byte SoundMode, DigiMode, MusicMode; word NumDigi; digiinfo *DigiList; int DigiMap[LASTSOUND], DigiChannel[STARTMUSIC]; globalsoundpos channelSoundPos[8];
void Delay(int32_t t) { if (t > 0) SDL_Delay((Uint32)t * 100 / 7); }
void SD_Startup(void) {} void SD_Shutdown(void) {} int SD_GetChannelForDigi(int w) { (void)w; return 0; } void SD_PositionSound(int l, int r) { (void)l; (void)r; } boolean SD_PlaySound(int s) { (void)s; return false; } void SD_SetPosition(int c, int l, int r) { (void)c; (void)l; (void)r; } void SD_StopSound(void) {} void SD_WaitSoundDone(void) {}
void SD_StartMusic(int c) { (void)c; } void SD_ContinueMusic(int c, int o) { (void)c; (void)o; } void SD_MusicOn(void) {} void SD_FadeOutMusic(void) {} int SD_MusicOff(void) { return 0; } boolean SD_MusicPlaying(void) { return false; } boolean SD_SetSoundMode(byte m) { (void)m; return true; } boolean SD_SetMusicMode(byte m) { (void)m; return true; } word SD_SoundPlaying(void) { return 0; }
void SD_SetDigiDevice(byte d) { (void)d; } void SD_PrepareSound(int w) { (void)w; } int SD_PlayDigitized(word w, int l, int r) { (void)w; (void)l; (void)r; return 0; } void SD_StopDigitized(void) {}

const tune_game_t tune_game = { "Wolfenstein 3D", "Wolfenstein, 1992", "Lamps|Fire and explosions|Gunfire|Treasure and keys", 4, 1 };
int wolf_main(int c, char **v);
int main(int c, char **v) {
    option(c, v); for (int i = 1; i + 1 < c; i++) if (!strcmp(v[i], "-demo")) only_demo = atoi(v[i + 1]) - 1;
    VH = 384; wide = 1.3672f; tall = 2.7344f; nearest = .2f; evenly = 1; thing_lights = 2; room_light = .46f;
    char *a[] = { v[0], "--res", "320", "200", "--configdir", ".", NULL }; return wolf_main(6, a);
}
