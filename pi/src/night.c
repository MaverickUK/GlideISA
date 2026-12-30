#include "night.h"
#include <GLES2/gl2.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include "post.h"

bool night_game(const char *p) { return !strcasecmp(p, "DEMOFX.EXE") || !strcasecmp(p, "GTAFX.EXE"); }

// ---------------------------------------------------------------- what is what
// The street and the buildings have their real distance from the camera at each corner. Cars, people and text all have 1.
static const uint64_t signs[] = { 0x64b95a620f2021cbull, 0x1e123127fb4fdb3cull, 0x055a617f6cc7bd80ull, 0xb81d0efd453059d6ull, 0xbbd984a6eefea175ull };       // BAR, GRILL twice, HOT, EL: from the demo's first streets
typedef struct { uint32_t addr, stamp; int kind; } wall_t;                       // kind as for u_night
static wall_t walls[256];
// A car's picture. Only its top left part is what the game drew: how much, the largest corner so far tells. The rest is left from other pictures.
typedef struct { uint64_t id; int w, h; enum { OTHER, CAR, BIKE } kind; float x0, x1, y0, y1; } sprite_t;
static sprite_t sprites[128]; static int nsprites;
// The middle of the front, the way it points, a car's usual length (a bus has a car's lamps), its own length and width, its movement since the last frame, how bright its lamps are,
// the middle of its picture, and where that and the camera were when it was first seen
typedef struct { float fx, fy, dx, dy, len, whole, wide, vx, vy, on, mx, my, x0, y0, cx0, cy0, scale0; uint32_t seen; bool bike, moved; } car_t;
#define CARS 24
static car_t cars[CARS], before[CARS]; static int ncars, nbefore;
static int far_[512], nfar; static float street = 320;

static uint64_t id_of(const uint16_t *t, int size, int w, int h) { uint64_t k = 1469598103934665603u; for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) k = (k ^ t[y * size + x]) * 1099511628211u; return k; }
static int wall_kind(const uint16_t *t) {
    uint64_t id = id_of(t, 64, 64, 64); int n = 0;
    for (unsigned i = 0; i < sizeof signs / sizeof *signs; i++) if (signs[i] == id) return 2;
    for (int i = 0; i < 64 * 64; i++) { int r = t[i] >> 10 & 31, g = t[i] >> 5 & 31, b = t[i] & 31; n += b * 10 > r * 13 && b * 100 > g * 112 && b > 6; }
    return n > 45 && n < 500;                  // a little blue is panes. More is a blue wall
}
static sprite_t *sprite(const uint16_t *t, int size, float s, float v) {
    uint64_t id = id_of(t, size, 36, 40); sprite_t *p = NULL; int w = (int)(s + 0.5f), h = (int)(v + 0.5f);
    for (int i = 0; i < nsprites; i++) if (sprites[i].id == id) { p = &sprites[i]; break; }
    if (!p) { if (nsprites == 128) nsprites = 0; p = &sprites[nsprites++]; memset(p, 0, sizeof *p); p->id = id; }
    if (w > size) w = size;
    if (h > size) h = size;
    if (w <= p->w && h <= p->h) return p;      // cut off by the edge of the screen: as it was when there was more of it
    if (w > p->w) p->w = w;
    if (h > p->h) p->h = h;
    int x0 = size, x1 = -1, y0 = size, y1 = -1;    // the body: columns that are solid for more than half the length, so no mirrors and no open door
    for (int x = 0; x < p->w; x++) { int n = 0; for (int y = 0; y < p->h; y++) if (t[y * size + x] >> 15) { n++; if (y < y0) y0 = y; if (y > y1) y1 = y; } if (n * 100 > p->h * 55) { if (x < x0) x0 = x; x1 = x; } }
    p->x0 = (float)x0; p->x1 = (float)x1 + 1; p->y0 = (float)y0; p->y1 = (float)y1 + 1;
    int bw = x1 - x0 + 1, bh = y1 - y0 + 1; 
    // Tried on all 1,034 sprites of the demo's STYLE001.G24. Long ones are buses, lorries, tanks and trains; a motorbike that leans has a wide picture but a narrow body.
    bool car = size == 128 ? bh >= 68 && bw >= 28 : bh >= 50 && bw >= 20 && bw <= 46; p->kind = car ? CAR : size == 64 && bh >= 34 && bh <= 46 && bw >= 5 && bw <= 16 ? BIKE : OTHER; return p;
}

// ---------------------------------------------------------------- where the camera is
// The street's tiles are squares side by side, so their corners tell where the camera is, to within whole tiles. Followed from frame to frame, that is enough
// to tell a car that drives from one that is parked. Seen in a recording: parked cars stay within 0.05 of a tile while the view moves and zooms.
static float W, H;                             // the game's own size
typedef struct { float x, y, w; } tile_t;
static tile_t tile[128]; static int ntiles;
static struct { float x, y, vx, vy, scale; bool known; uint32_t age; } cam;            // in tiles. scale: a tile's size on the screen times its distance. age: changes when the camera was lost
static void tiles(const vert_t *v, int n) {
    for (int i = 0; i + 3 < n && ntiles < 128; i += 4) {
        float x0 = v[i].x, x1 = x0, y0 = v[i].y, y1 = y0; bool good = true;
        for (int k = 1; k < 4; k++) { x0 = fminf(x0, v[i + k].x); x1 = fmaxf(x1, v[i + k].x); y0 = fminf(y0, v[i + k].y); y1 = fmaxf(y1, v[i + k].y); }
        if (x0 <= 0 || y0 <= 0 || x1 >= W || y1 >= H || x1 - x0 < 16 || fabsf(x1 - x0 - y1 + y0) > 1.6f) continue;        // cut off, or not a square
        for (int k = 0; k < 4; k++) good &= (v[i + k].x < x0 + 0.6f || v[i + k].x > x1 - 0.6f) && (v[i + k].y < y0 + 0.6f || v[i + k].y > y1 - 0.6f);
        if (good) tile[ntiles++] = (tile_t){ x0, y0, (x1 - x0 + y1 - y0) / 2 };
    }
}
static float wrap(float a) { return a - floorf(a + 0.5f); }
static void find_camera(void) {
    int n = ntiles, most = 0, m = 0; float w = 0, sum = 0; ntiles = 0;
    for (int i = 0; i < n; i++) { int c = 0; for (int k = 0; k < n; k++) c += fabsf(tile[k].w - tile[i].w) < 1; if (c > most) { most = c; w = tile[i].w; } }
    if (most < 2) { cam.known = false; return; }
    for (int i = 0; i < n; i++) if (fabsf(tile[i].w - w) < 1) { sum += tile[i].w; m++; }
    w = sum / (float)m; float a[4] = { 0 };
    for (int i = 0; i < n; i++) if (fabsf(tile[i].w - w) < 1.5f) for (int k = 0; k < 2; k++) {
        float x = (tile[i].x + w * (float)k - W / 2) / w * 6.2831853f, y = (tile[i].y + w * (float)k - H / 2) / w * 6.2831853f; a[0] += cosf(x); a[1] += sinf(x); a[2] += cosf(y); a[3] += sinf(y);
    }
    float x = -atan2f(a[1], a[0]) / 6.2831853f, y = -atan2f(a[3], a[2]) / 6.2831853f;
    if (!cam.known) { cam.x = x; cam.y = y; cam.vx = cam.vy = 0; cam.known = true; cam.age++; }
    else { cam.vx += wrap(x - cam.x - cam.vx); cam.vy += wrap(y - cam.y - cam.vy); cam.x += cam.vx; cam.y += cam.vy; }
    cam.scale = w * street;
}
static bool drove(car_t *c) {
    if (c->moved || !cam.known) return c->moved;
    float x = c->mx - W / 2, y = c->my - H / 2;
    if (c->seen != cam.age) { c->seen = cam.age; c->x0 = x; c->y0 = y; c->cx0 = cam.x; c->cy0 = cam.y; c->scale0 = cam.scale; return false; }
    // How high the car's own street is, the game does not say. A parked car stands still at one of the heights.
    for (int z = 128; z <= 384; z += 64) { float k = (float)z; if (hypotf(cam.x - c->cx0 + x * k / cam.scale - c->x0 * k / c->scale0, cam.y - c->cy0 + y * k / cam.scale - c->y0 * k / c->scale0) < 0.12f) return false; }
    return c->moved = true;
}

float night_shape(const vert_t *v, int n, const uint16_t *tex, int size, uint32_t stamp, uint32_t addr) {
    if (n < 3) return NIGHT_FLAT;
    if (v[0].oow > 0.9f) {
        if (!tex) return NIGHT_FLAT;
        float s = 0, t = 0, z = (float)size; for (int i = 0; i < n; i++) { s = fmaxf(s, v[i].s / v[i].oow * z); t = fmaxf(t, v[i].t / v[i].oow * z); }
        const sprite_t *p = sprite(tex, size, s, t); if (!p->kind) return NIGHT_FLAT;
        // From texels to the screen: three corners that do not lie in a line tell. A car at the edge of the screen may have five.
        int b = 1, c = 2; float best = 0, d = 0;
        for (int i = 1; i < n; i++) for (int k = i + 1; k < n; k++) { float a = (v[i].s - v[0].s) * (v[k].t - v[0].t) - (v[k].s - v[0].s) * (v[i].t - v[0].t); if (fabsf(a) > best) { best = fabsf(a); d = a; b = i; c = k; } }
        if (best > 0.004f && ncars < CARS) {
            float s1 = v[b].s - v[0].s, t1 = v[b].t - v[0].t, s2 = v[c].s - v[0].s, t2 = v[c].t - v[0].t, x1 = v[b].x - v[0].x, y1 = v[b].y - v[0].y, x2 = v[c].x - v[0].x, y2 = v[c].y - v[0].y;
            float xs = (x1 * t2 - x2 * t1) / d, xt = (x2 * s1 - x1 * s2) / d, ys = (y1 * t2 - y2 * t1) / d, yt = (y2 * s1 - y1 * s2) / d, l = hypotf(xt, yt), m = (p->x0 + p->x1) / 2 / z - v[0].s, e = p->y1 / z - v[0].t, hs = 0.5f - v[0].s, ht = 0.5f - v[0].t;
            if (l > 1) cars[ncars++] = (car_t){ .fx = v[0].x + xs * m + xt * e, .fy = v[0].y + ys * m + yt * e, .dx = xt / l, .dy = yt / l, .len = l * 62 / z, .whole = l * (p->y1 - p->y0) / z,
                .wide = p->kind == BIKE ? 0 : hypotf(xs, ys) * (p->x1 - p->x0) / z, .bike = p->kind == BIKE, .mx = v[0].x + xs * hs + xt * ht, .my = v[0].y + ys * hs + yt * ht };      // the front is the picture's bottom edge
        }
        return -(street - 20);
    }
    float lo = v[0].oow, hi = lo; for (int i = 1; i < n; i++) { lo = fminf(lo, v[i].oow); hi = fmaxf(hi, v[i].oow); }
    if (hi - lo < lo * 0.004f) { int w = (int)(1 / lo + 0.5f); if (w < 512) { far_[w]++; nfar++; } if (fabsf((float)w - street) < 2) tiles(v, n); return 0; }
    if (!tex || size != 64) return 0;
    wall_t *w = &walls[(addr >> 7 ^ addr >> 13) & 255];
    if (w->addr != addr || w->stamp != stamp || !w->stamp) *w = (wall_t){ addr, stamp, wall_kind(tex) };
    return (float)w->kind;
}

// Finds each car again in the last frame. The game sends a car only while it is in view, and its lamps reach farther: one that comes or
// goes would light up a street at once. So the lamps fade in and out, and a car that has gone moves on for as long as that takes. They are off until it has been seen to drive.
static void follow(void) {
    int now = ncars;
    for (int i = 0; i < now; i++) {
        car_t *c = &cars[i], *was = NULL; float best = c->len * 0.6f; best *= best;
        for (int k = 0; k < nbefore; k++) { car_t *b = &before[k]; float x = b->fx + b->vx - c->fx, y = b->fy + b->vy - c->fy, d = x * x + y * y; if (b->len > 0 && d < best && b->dx * c->dx + b->dy * c->dy > 0.7f) { best = d; was = b; } }
        if (was) { c->vx = c->fx - was->fx; c->vy = c->fy - was->fy; c->on = was->on; c->x0 = was->x0; c->y0 = was->y0; c->cx0 = was->cx0; c->cy0 = was->cy0; c->scale0 = was->scale0; c->seen = was->seen; c->moved = was->moved; was->len = 0; }
        if (drove(c)) c->on = fminf(c->on + 0.12f, 1);
    }
    for (int k = 0; k < nbefore && ncars < CARS; k++) if (before[k].len > 0 && before[k].on > 0.15f) { car_t c = before[k]; c.fx += c.vx; c.fy += c.vy; c.on -= 0.15f; cars[ncars++] = c; }
}

// ---------------------------------------------------------------- drawing
static GLuint beam_prog, tail_prog, spark_prog, shine_prog, soft_prog, last_prog, tex_[3], fbo_[3]; static int tw[3], th[3];
void night_lost(void) { nbefore = 0; cam.known = false; beam_prog = 0; memset(tex_, 0, sizeof tex_); memset(fbo_, 0, sizeof fbo_); memset(tw, 0, sizeof tw); }
static const char vs[] = "attribute vec3 a_pos; attribute vec3 a_tex; varying highp vec2 v_uv; void main() { gl_Position = vec4(a_pos, 1.0); v_uv = a_tex.xy; }\n";
#define HEAD "precision highp float; varying highp vec2 v_uv; uniform sampler2D u_tex;\n"
#define CODE "float code(vec2 p) { return floor(texture2D(u_tex, p).a * 255.0 + 0.5); }\n"
#define CAR "uniform vec4 u_car, u_k; uniform vec2 u_px; uniform float u_code;\n" \
    "float there() { vec2 q = (u_car.xy - u_car.zw * u_k.x * 0.12) * u_px; return q.x < 0.0 || q.y < 0.0 || q.x > 1.0 || q.y > 1.0 ? u_k.w : u_k.w * step(abs(code(q) - u_code), 0.5); }\n"       // 0 = under a bridge or a roof
// Two headlights. In v_uv, in the game's pixels, a place on the street; u_car: the front and the way it points; u_k: length, half the way between the lamps, the lamps' code, how bright.
static const char fs_beam[] = "#define STEPS 24.0\n" HEAD CODE CAR
    "float lamp(vec2 q, float to) { float r = length(q) + 0.001, co = (q.x * 0.9987 + q.y * to) / r, l = r / u_k.x, wide = clamp((co - 0.35) * 1.54, 0.0, 1.0);\n"
    " float cone = pow(clamp((co - 0.86) * 8.0, 0.0, 1.0), 1.5) + 0.3 * wide * wide * clamp(1.0 - l * 0.91, 0.0, 1.0);\n"
    " return cone * pow(clamp(1.0 - l * 0.278, 0.0, 1.0), 1.5) / (0.35 + pow(l, 1.1)) * clamp(l * 33.0, 0.0, 1.0); }\n"
    "void main() {\n vec2 d = v_uv - u_car.xy, q = vec2(dot(d, u_car.zw), dot(d, vec2(-u_car.w, u_car.z)));\n"
    " float sum = lamp(q - vec2(0.0, u_k.y), 0.05) + lamp(q + vec2(0.0, u_k.y), -0.05), light = 1.0;\n"
    " vec2 from = (u_car.xy + u_car.zw * u_k.x * 0.04) * u_px, by = (v_uv * u_px - from) / STEPS;\n"          // is anything taller than the lamps on the way?
    " for (int i = 1; i < int(STEPS); i++) light -= 0.4 * step(code(from + by * float(i)), u_k.z);\n"
    " gl_FragColor = vec4(vec3(0.775, 0.65, 0.41) * (sum * clamp(light, 0.0, 1.0) * there()), 1.0);\n}\n";
static const char fs_tail[] = HEAD CODE CAR "void main() { vec2 d = (v_uv - u_car.xy + u_car.zw * u_k.x) / u_k.x; gl_FragColor = vec4(vec3(0.34, 0.034, 0.02) * (exp(-dot(d, d) * 7.0) * there()), 1.0); }\n";
static const char fs_spark[] = HEAD CODE CAR "uniform vec3 u_col; void main() { float r = dot(v_uv, v_uv); gl_FragColor = vec4(u_col * ((exp(-r * 60.0) + 0.16 * max(exp(-r * 4.0) - 0.02, 0.0)) * there()), 1.0); }\n";
// What shines by itself, 8 x 8 pixels in one: 16 looks
static const char fs_shine[] = HEAD "uniform vec2 u_px;\n"
    "vec3 at(vec2 o) { vec4 c = texture2D(u_tex, v_uv + o * u_px); float a = floor(c.a * 255.0 + 0.5); return c.rgb * c.rgb * (a < 254.5 ? mod(a, 2.0) : 0.0); }\n"
    "vec3 row(float y) { return at(vec2(-3.0, y)) + at(vec2(-1.0, y)) + at(vec2(1.0, y)) + at(vec2(3.0, y)); }\n"
    "void main() { gl_FragColor = vec4((row(-3.0) + row(-1.0) + row(1.0) + row(3.0)) * 0.0625, 1.0); }\n";
static const char fs_soft[] = HEAD "uniform vec2 u_px;\n"
    "void main() { vec3 c = texture2D(u_tex, v_uv).rgb * 0.2; for (int i = 1; i < 5; i++) { vec2 d = u_px * (float(i) * 1.5); c += (texture2D(u_tex, v_uv + d).rgb + texture2D(u_tex, v_uv - d).rgb) * (0.18 - float(i) * 0.032); } gl_FragColor = vec4(c, 1.0); }\n";
static const char fs_last[] = HEAD "uniform sampler2D u_light, u_shine; uniform float u_street, u_code;\n"
    "void main() {\n vec4 c = texture2D(u_tex, v_uv); float a = floor(c.a * 255.0 + 0.5), glows = mod(a, 2.0), z = u_street - floor(a * 0.5) * 3.2;\n"
    " if (a > 254.5) { gl_FragColor = vec4(c.rgb, 1.0); return; }\n"
    " vec3 own = c.rgb * c.rgb, light = texture2D(u_light, v_uv).rgb * 4.0, shine = texture2D(u_shine, v_uv).rgb;\n"
    " light *= clamp(1.0 - (z - 10.0) * 0.016, 0.0, 1.0) * (abs(a - u_code) < 0.5 ? 0.45 : 1.0);\n"          // roofs get none, other cars less
    " vec3 o = own * (vec3(0.055, 0.076, 0.148) + light + shine * 2.6) + own * glows * 1.15 + shine * 0.35;\n"
    " gl_FragColor = vec4(sqrt(1.0 - exp(o * -1.55)), 1.0);\n}\n";
static void target(int i, int w, int h) {
    if (!tex_[i]) { glGenTextures(1, &tex_[i]); glGenFramebuffers(1, &fbo_[i]); }
    if (tw[i] != w || th[i] != h) {
        glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, tex_[i]); glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, tw[i] = w, th[i] = h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo_[i]); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex_[i], 0);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, fbo_[i]); glViewport(0, 0, w, h);
}
static GLint at(GLuint p, const char *n) { return glGetUniformLocation(p, n); }
static void input(int unit, GLuint t) { glActiveTexture(GL_TEXTURE0 + (GLenum)unit); glBindTexture(GL_TEXTURE_2D, t); }
static GLuint use(GLuint p, float px, float py) { glUseProgram(p); glUniform1i(at(p, "u_tex"), 0); glUniform2f(at(p, "u_px"), px, py); return p; }
// A car as its back sees it: moved so that one car's length behind its front is the end of a longer or shorter one
static car_t behind(car_t c) { float d = c.len - c.whole; c.fx += c.dx * d; c.fy += c.dy * d; return c; }
static void about(GLuint p, const car_t *c) {
    glUniform4f(at(p, "u_car"), c->fx, c->fy, c->dx, c->dy); glUniform4f(at(p, "u_k"), c->len, c->wide * 0.36f, floorf((street - 14) / 3.2f) * 2, c->on * (c->bike ? 0.6f : 1)); glUniform1f(at(p, "u_code"), floorf((street - 20) / 3.2f) * 2);
}
// A piece of the street in the car's own directions: from a to b lengths before its front, so wide at one end and the other
static void piece(const car_t *c, float a, float b, float wa, float wb) {
    vert_t v[4]; memset(v, 0, sizeof v);
    for (int i = 0; i < 4; i++) { float f = (i & 2 ? b : a) * c->len, s = (i & 2 ? wb : wa) * c->len * (i & 1 ? 1 : -1); v[i].s = c->fx + c->dx * f - c->dy * s; v[i].t = c->fy + c->dy * f + c->dx * s; v[i].x = v[i].s * 2 / W - 1; v[i].y = v[i].t * 2 / H - 1; v[i].oow = 1; }
    post_strip(v, 4);
}
static void spark(const car_t *c, float f, float s, float r) {
    vert_t v[4]; memset(v, 0, sizeof v); float x = c->fx + c->dx * f * c->len - c->dy * s, y = c->fy + c->dy * f * c->len + c->dx * s; r *= c->len;
    for (int i = 0; i < 4; i++) { v[i].s = i & 1 ? 1 : -1; v[i].t = i & 2 ? 1 : -1; v[i].x = (x + v[i].s * r) * 2 / W - 1; v[i].y = (y + v[i].t * r) * 2 / H - 1; v[i].oow = 1; }
    post_strip(v, 4);
}
void night_frame(unsigned tex, unsigned fbo, int w, int h, int big) {
    if (!beam_prog) { beam_prog = post_program(vs, fs_beam); tail_prog = post_program(vs, fs_tail); spark_prog = post_program(vs, fs_spark); shine_prog = post_program(vs, fs_shine); soft_prog = post_program(vs, fs_soft); last_prog = post_program(vs, fs_last); }
    W = (float)w / (float)big; H = (float)h / (float)big; find_camera(); follow(); int lw = w / big / 2, lh = h / big / 2, sw = w / big / 8, sh = h / big / 8; GLuint p;
    glDisable(GL_DEPTH_TEST); glDisable(GL_BLEND); glDisable(GL_SCISSOR_TEST); glDisable(GL_STENCIL_TEST); glColorMask(1, 1, 1, 1); glDepthMask(0); glClearColor(0, 0, 0, 1);
    // The light, at half the size. The street and everything on it is dark until a lamp says otherwise.
    target(0, lw, lh); glClear(GL_COLOR_BUFFER_BIT); input(0, tex); glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE);
    p = use(beam_prog, 1 / W, 1 / H); for (int i = 0; i < ncars; i++) if (cars[i].on > 0) { about(p, &cars[i]); piece(&cars[i], 0, 3.6f, 1.1f, 2.4f); }
    p = use(tail_prog, 1 / W, 1 / H); for (int i = 0; i < ncars; i++) if (cars[i].on > 0) { car_t c = behind(cars[i]); about(p, &c); piece(&c, -1.8f, -0.2f, 0.8f, 0.8f); }
    glDisable(GL_BLEND);
    target(1, sw, sh); p = use(shine_prog, 1 / W, 1 / H); post_quad(0, 2);
    target(2, sw, sh); input(0, tex_[1]); p = use(soft_prog, 1 / (float)sw, 0); post_quad(0, 2);
    target(1, sw, sh); input(0, tex_[2]); use(soft_prog, 0, 1 / (float)sh); post_quad(0, 2);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo); glViewport(0, 0, w, h);
    p = use(last_prog, 1 / W, 1 / H); glUniform1i(at(p, "u_light"), 2); glUniform1i(at(p, "u_shine"), 3); glUniform1f(at(p, "u_street"), street); glUniform1f(at(p, "u_code"), floorf((street - 20) / 3.2f) * 2);
    input(2, tex_[0]); input(3, tex_[1]); input(0, tex); post_quad(0, 2);
    glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_COLOR); p = use(spark_prog, 1 / W, 1 / H);
    for (int i = 0; i < ncars; i++) {
        const car_t *c = &cars[i]; if (c->on <= 0) continue;
        about(p, c);
        glUniform3f(at(p, "u_col"), 1, 0.96f, 0.82f); for (int k = -1; k < 2; k += 2) spark(c, -0.02f, c->wide * 0.36f * (float)k, 0.26f);
        car_t b = behind(*c); about(p, &b); glUniform3f(at(p, "u_col"), 1, 0.16f, 0.1f); for (int k = -1; k < 2; k += 2) spark(&b, -0.98f, c->wide * 0.36f * (float)k, 0.24f);
    }
    glDisable(GL_BLEND);
    int most = 0; for (int i = 1; i < 512; i++) if (far_[i] * 7 > nfar) most = i;       // the farthest that many shapes share is the street
    if (most) street = (float)most;
    memset(far_, 0, sizeof far_); nfar = 0; memcpy(before, cars, sizeof cars); nbefore = ncars; ncars = 0;
}
