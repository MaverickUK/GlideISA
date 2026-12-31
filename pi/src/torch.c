#include "torch.h"
#include <math.h>
#include <string.h>
#include <strings.h>

// What Tomb Raider's stream shows. It is drawn from the back to the front, and each corner has its colour, its texture and 1/w, where w is the distance in the
// game's units. At 640x480 a tile (1,024) at distance w is 381 * 1024 / w pixels wide, whatever the room: that gives every corner its place in front of the camera.
// Under Lara, and under each animal, there is a shadow: the only shapes with neither colour nor texture that are blended. It has eight corners and lies flat on the
// floor, turned as she is, and the first two corners are in front. So it tells where she stands, which way is up and which way she looks. What comes
// after it, small and near, is Lara. Menus have no shadow.
// When she shoots, two small patches appear at each gun for three frames. They are the only things near her that are all of one brightness, 96. Tried on 2,280 frames
// without a shot: one such patch, once.
bool torch_game(const char *p) { return !strcasecmp(p, "TOMB.EXE") || !strcasecmp(p, "TUMBRUSH.EXE"); }

typedef struct { float x, y, z; } v3;
static v3 add(v3 a, v3 b, float k) { return (v3){ a.x + b.x * k, a.y + b.y * k, a.z + b.z * k }; }
static float dot(v3 a, v3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static v3 cross(v3 a, v3 b) { return (v3){ a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
static v3 unit(v3 a) { float l = sqrtf(dot(a, a)); return l > 1e-6f ? add((v3){ 0, 0, 0 }, a, 1 / l) : (v3){ 0, 0, 1 }; }
static float apart(v3 a, v3 b) { v3 d = add(a, b, -1); return sqrtf(dot(d, d)); }

torch_t torch_now;
static float W = 640, H = 480, on;                      // on: 0 to 1, for coming on and going out
static v3 feet, body, at, way, up, facing;              // Lara in the last frame, and the torch, moved a little more smoothly than she is
static bool known, menu, near_her, found; static int missing;
static struct { v3 feet, way, up, body; float score; } best;         // this frame's so far
static v3 sum; static float nsum;
static enum { WORLD, LARA, FLAT, SHOT } kind;
static v3 gun, gun_sum; static float flash; static int patches, ngun;            // flash: 1 while a gun fires, then quickly less

static v3 eye(const vert_t *v) { float z = 1 / v->oow, f = z / (W * 381 / 640); return (v3){ (v->x - W / 2) * f, (v->y - H / 2) * f, z }; }
static void set(void) {
    float f = 1 / (W * 381 / 640), dark = kind == FLAT || menu ? 1 : kind == SHOT ? 1.8f : kind == LARA ? 1 - 0.3f * on : 1 - 0.62f * on, light = kind == WORLD && !menu ? (lab.torch == 2 ? 1.4f : 1.15f) * on : 0;
    v3 r = unit(cross(way, up)), u = cross(r, way); float w = 1 / TORCH_WIDE;
    float shot = menu || kind == FLAT || kind == SHOT ? 0 : (kind == LARA ? 0.35f : 0.7f) * flash * on;
    float v[6][4] = { { f, -W / 2 * f, -H / 2 * f, dark }, { at.x, at.y, at.z, light }, { way.x, way.y, way.z, lab.torch == 2 ? 0.7e-7f : 1.6e-7f }, { r.x * w, r.y * w, r.z * w, kind == WORLD }, { u.x * w, u.y * w, u.z * w, 0 }, { gun.x, gun.y, gun.z, shot } };
    if (memcmp(v, torch_now.v, sizeof v)) { memcpy(torch_now.v, v, sizeof v); torch_now.age++; }
}
void torch_size(int w, int h) { W = (float)w; H = (float)h; }
void torch_new(void) { on = flash = 0; patches = ngun = 0; gun_sum = (v3){ 0, 0, 0 }; known = menu = near_her = found = false; missing = 0; nsum = 0; sum = (v3){ 0, 0, 0 }; kind = WORLD; set(); }
bool torch_flash(void) { return flash > 0; }
bool torch_lit(void) { return on > 0; }
int torch_kind(void) { return (int)kind; }
void torch_use(int k) { kind = (unsigned)k; set(); }
bool torch_casts(int k, bool shot) { return k == WORLD || (shot && k == LARA); }
static bool now(int k) { if (kind == (unsigned)k) return false; kind = k; uint32_t was = torch_now.age; set(); return torch_now.age != was; }
static bool is_menu(void) { if (menu) return false; menu = true; uint32_t was = torch_now.age; set(); return torch_now.age != was; }

static void shadow(const vert_t *v, int n) {
    v3 p[16], mid = { 0, 0, 0 }, u = { 0, 0, 0 }; near_her = false; if (n < 3 || n > 16) return;
    for (int i = 0; i < n; i++) { p[i] = eye(&v[i]); mid = add(mid, p[i], 1 / (float)n); }
    if (mid.z > 5000 || fabsf(mid.x) > 1500) return;
    bool whole = n == 8; for (int i = 0; i < 4 && whole; i++) whole = apart(add(p[i], p[i + 4], 1), add(mid, mid, 1)) < 40;       // cut off by the edge of the screen it may still have eight
    if (!whole && known && apart(mid, feet) < 300) mid = feet;       // partly off the screen: its middle is not hers
    float score = fabsf(mid.x) + (known ? fminf(apart(mid, feet), 1000) : 0); near_her = known ? apart(mid, feet) < 500 : fabsf(mid.x) < 300;
    if (found && score >= best.score) { near_her = false; return; }
    found = true; best.feet = mid; best.score = score; best.up = known ? up : (v3){ 0, -1, 0 }; best.way = known ? facing : (v3){ 0, 0, 1 }; sum = gun_sum = (v3){ 0, 0, 0 }; nsum = 0; patches = ngun = 0;
    if (!whole) return;                                  // cut off by the edge of the screen: she looks where she did
    for (int i = 0; i < n; i++) u = add(u, cross(add(p[i], mid, -1), add(p[(i + 1) % n], mid, -1)), 1);
    u = unit(u); if (u.y > 0) u = add((v3){ 0, 0, 0 }, u, -1);
    best.up = u; best.way = unit(add(add(p[0], p[1], 1), mid, -2));
}
static bool guns(const vert_t *v, int n) {
    bool any = false;
    for (int i = 0, k; i < n; i = k + 1) {
        v3 lo = { 1e9f, 1e9f, 1e9f }, hi = { -1e9f, -1e9f, -1e9f }, s = { 0, 0, 0 };
        for (k = i; k < n && v[k].c[0] == 96 && v[k].c[1] == 96 && v[k].c[2] == 96; k++) { v3 p = eye(&v[k]); s = add(s, p, 1); lo = (v3){ fminf(lo.x, p.x), fminf(lo.y, p.y), fminf(lo.z, p.z) }; hi = (v3){ fmaxf(hi.x, p.x), fmaxf(hi.y, p.y), fmaxf(hi.z, p.z) }; }
        if (k - i < 4 || hi.x - lo.x > 350 || hi.y - lo.y > 350 || hi.z - lo.z > 350) continue;
        float high = dot(add(add((v3){ 0, 0, 0 }, s, 1 / (float)(k - i)), best.feet, -1), best.up); if (high < 250 || high > 900) continue;       // at the height of her hands
        gun_sum = add(gun_sum, s, 1); ngun += k - i; patches++; any = true;
    }
    return any;
}
bool torch_shape(const vert_t *v, int n, bool plain, bool mixed) {
    if (n < 1) return false;
    float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f, w = 0; for (int i = 0; i < n; i++) { x0 = fminf(x0, v[i].x); x1 = fmaxf(x1, v[i].x); y0 = fminf(y0, v[i].y); y1 = fmaxf(y1, v[i].y); w = fmaxf(w, v[i].oow); }
    if (w > 0.01f) { bool a = now(FLAT); return (x1 - x0 > W * 0.35f && y1 - y0 > H * 0.35f && is_menu()) || a; }          // text and bars, or the picture behind a menu
    if (plain && mixed) { shadow(v, n); return now(WORLD); }
    if (!near_her) {                                     // her feet, and so her shadow, may be off the screen for a while. She is then where she was, and may shoot
        if (found || !known || !missing) return now(WORLD);
        best.feet = feet; best.up = up; return now(guns(v, n) ? SHOT : WORLD);
    }
    v3 lo = { 1e9f, 1e9f, 1e9f }, hi = { -1e9f, -1e9f, -1e9f }, mid = { 0, 0, 0 };
    for (int i = 0; i < n; i++) { v3 p = eye(&v[i]); lo = (v3){ fminf(lo.x, p.x), fminf(lo.y, p.y), fminf(lo.z, p.z) }; hi = (v3){ fmaxf(hi.x, p.x), fmaxf(hi.y, p.y), fmaxf(hi.z, p.z) }; mid = add(mid, p, 1); }
    v3 c = add((v3){ 0, 0, 0 }, mid, 1 / (float)n), d = add(c, best.feet, -1); float high = dot(d, best.up); d = add(d, best.up, -high);
    if (apart(lo, hi) > 900 || sqrtf(dot(d, d)) > 600) return now(WORLD);
    sum = add(sum, mid, 1); nsum += (float)n; return now(guns(v, n) ? SHOT : LARA);
}
bool torch_picture(int w, int h) { return (float)w > W * 0.35f && (float)h > H * 0.35f && is_menu(); }
void torch_frame(void) {
    if (menu) { on = 0; known = false; }
    else if (found) {
        v3 to = nsum > 20 ? add((v3){ 0, 0, 0 }, sum, 1 / nsum) : add(best.feet, best.up, 450), aim = unit(add(best.way, best.up, -0.12f));
        // At her left shoulder, a little behind her: close to a wall it still lights a piece of it. With shadows it is held low and to the side. From
        // her shoulder it would shine the way the camera looks, and hide every shadow behind the thing that casts it.
        bool low = lab.torch == 2; to = add(add(add(to, best.up, low ? -210 : 150), best.way, low ? -60 : -180), unit(cross(best.way, best.up)), low ? -95 : -90); body = to;
        if (low) aim = unit(add(best.way, best.up, 0.1f));
        bool same = known && apart(best.feet, feet) < 800; float k = same ? 0.4f : 1;                      // a jump: the camera is somewhere else
        at = add(at, add(to, at, -1), same ? 0.6f : 1); way = unit(add(way, add(aim, way, -1), k)); up = best.up; feet = best.feet; facing = best.way; known = true; missing = 0; on = fminf(on + 0.08f, 1);
    } else if (++missing > 300) { on = fmaxf(on - 0.08f, 0); known = known && on > 0; }
    if (patches >= 2 || (patches && flash > 0)) { gun = add((v3){ 0, 0, 0 }, gun_sum, 1 / (float)ngun); flash = flash > 0.5f ? 1 : 0.7f; } else flash = flash > 0.15f ? flash * 0.6f : 0;
    if (menu || !known) flash = 0;
    patches = ngun = 0; gun_sum = (v3){ 0, 0, 0 }; menu = near_her = found = false; kind = WORLD; set();
}
