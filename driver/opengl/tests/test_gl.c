// Draws as Quake and Half-Life do, once with everything sent and once with SHAPES=ON, and compares what the Pi shows, frame by frame.
#include <stdbool.h>
#include "build/names.h"        // ours are called my_gl...: the renderer uses the real OpenGL in the same program
#define LOW_POINTERS 1          // built without -pie, so the address of a static fits in 32 bits
#define px to_pixel
#include "minigl.c"
#undef px
#undef G
#undef M
#include "hw_host.h"
#include "output.h"
#include "render.h"
void grSstIdle(void);

enum { W = 640, H = 480, FRAMES = 8, WALLS_ = 60 };
static int quick, shortcuts, waves, moved;                // use the shortcuts of quick.h, as our own Quake does
static uint8_t px[1024 * 1024 * 4], was[FRAMES][W * H * 4]; static int pw, ph, checks, fails; static const char *what;
static void ok(bool c, const char *m) { checks++; if (!c && fails++ < 40) printf("FAIL %s: %s\n", what, m); }
static float rnd(float a, float b) { return a + (b - a) * (float)(rand() % 10001) / 10000; }
static void grab(void) { unsigned before = rstats.swaps; mgl_swap(1); grSstIdle(); ok(rstats.swaps != before, "the picture arrived"); render_read_front(px, &pw, &ph); }

typedef struct { int n, tex, lit, kind; float xyz[9][3], st[9][4], move; unsigned known; } wall_; static wall_ wl[WALLS_];       // kind 0: a wall, 1: water, 2: a door, 3: drawn twice, 4: lit afresh, 5: clamped
static void make(int seed) {
    srand((unsigned)seed);
    for (int i = 0; i < WALLS_; i++) {
        wall_ *w = &wl[i]; w->known = 0; float c[3] = { rnd(-300, 300), rnd(-200, 200), rnd(-900, 60) }, u[3], v[3]; w->n = 3 + rand() % 7; w->tex = 1 + rand() % 4; w->lit = rand() % 2; w->kind = i % 6; w->move = rnd(0, 6);
        int flat = rand() % 3; for (int k = 0; k < 3; k++) { u[k] = k == flat ? 0 : rnd(-1, 1); v[k] = k == (flat + 1) % 3 ? 0 : rnd(-1, 1); }
        float far_ = seed % 3 == 2 ? floorf(rnd(-40, 40)) : 0, size = rnd(30, 260);
        for (int k = 0; k < w->n; k++) { float a = k * 6.2831853f / w->n, x = cosf(a) * size, y = sinf(a) * size;
            for (int e = 0; e < 3; e++) { w->xyz[k][e] = c[e] + u[e] * x + v[e] * y; if (seed % 4 == 1) w->xyz[k][e] = floorf(w->xyz[k][e]); }
            w->st[k][0] = far_ + x / 64; w->st[k][1] = far_ + y / 64; w->st[k][2] = 0.5f + x / 600; w->st[k][3] = 0.5f + y / 600;
            if (w->kind == 5) { w->st[k][0] = 0.5f + x / 600; w->st[k][1] = 0.5f + y / 600; } } }
}
static void texture(int n, int clamp) {
    static uint8_t t[64 * 64 * 4]; for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) { uint8_t *p = t + (y * 64 + x) * 4;      // smooth, so that a 16th of a texel does not show
        p[0] = (uint8_t)(128 + 90 * sinf(x * .0982f * (1 + n % 2))); p[1] = (uint8_t)(128 + 90 * sinf(y * .0982f + n)); p[2] = (uint8_t)(60 * n); p[3] = 255; }
    glBindTexture(GL_TEXTURE_2D, (GLuint)n); glTexImage2D(GL_TEXTURE_2D, 0, 3, 64, 64, 0, GL_RGBA, GL_UNSIGNED_BYTE, t); glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    if (clamp) { glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP); glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP); }
}
// Water and sky as GLQuake has them, without its table of sines
static void poly_moves(wall_ *w, float time, int sky) {
    static const float player[3] = { 20, -300, 40 }; float v[9][7] = { { 0 } }, clouds = fmodf(time * 30, 128); for (int k = 0; k < w->n; k++) { memcpy(v[k], w->xyz[k], 12); v[k][3] = w->st[k][0] * 64; v[k][4] = w->st[k][1] * 64; }
    if (quick && (sky ? mgl_sky(v[0], w->n, &w->known, player, clouds) : mgl_water(v[0], w->n, &w->known, time))) { shortcuts++; moved++; return; }
    glBegin(GL_POLYGON);
    for (int k = 0; k < w->n; k++) { const float *o = v[k]; float s, t;
        if (sky) { float d = o[0] - player[0], e = o[1] - player[1], h = (o[2] - player[2]) * 3, l = 6 * 63 / sqrtf(d * d + e * e + h * h); s = (clouds + d * l) / 128; t = (clouds + e * l) / 128; }
        else { s = (o[3] + 8 * sinf(o[4] * .125f + time)) / 64; t = (o[4] + 8 * sinf(o[3] * .125f + time)) / 64; }
        glTexCoord2f(s, t); glVertex3fv(o); }
    glEnd();
}
static void poly(const wall_ *w, int st, float time) {
    glBegin(GL_POLYGON);
    for (int k = 0; k < w->n; k++) { float s = w->st[k][st], t = w->st[k][st + 1]; if (w->kind == 1) { s += sinf(time + w->xyz[k][0] * .02f) * .1f + time * .3f; t += cosf(time + w->xyz[k][2] * .02f) * .1f; } glTexCoord2f(s, t); glVertex3fv(w->xyz[k]); }
    glEnd();
}
// A monster as GLQuake has it: strips and fans, its corners in two poses, and how light each normal is
enum { STRIPS = 9, POSE = 9 * 11 }; static int order[STRIPS + 2 * POSE + 1]; static uint8_t pose[2][POSE][4]; static float dots[2][162];
static void make_model(void) {
    int *o = order; for (int s = 0; s < STRIPS; s++) { *o++ = s % 3 == 1 ? -11 : 11; for (int k = 0; k < 11; k++) { float st[2] = { k * .09f, s * .1f + (k & 1) * .1f }; memcpy(o, st, 8); o += 2;
        for (int q = 0; q < 2; q++) { uint8_t *v = pose[q][s * 11 + k]; v[0] = (uint8_t)(120 + 100 * sinf(k * .5f + q * .3f)); v[1] = (uint8_t)(s * 24 + (k & 1) * 24); v[2] = (uint8_t)(120 + 100 * cosf(k * .5f + s * .2f)); v[3] = (uint8_t)(rand() % 162); } } } *o = 0;
    for (int q = 0; q < 2; q++) for (int i = 0; i < 162; i++) dots[q][i] = rnd(.5f, 1.9f);
}
static void monster(const uint8_t (*v)[4], const float *dot, float light) {
    if (quick && mgl_pose(order, v[0], POSE, dot, light)) { shortcuts++; return; }
    for (const int *o = order; *o; ) { int k = *o++; glBegin(k < 0 ? GL_TRIANGLE_FAN : GL_TRIANGLE_STRIP); for (k = abs(k); k--; o += 2, v++) { float l = dot[v[0][3]] * light; glTexCoord2f(((const float *)o)[0], ((const float *)o)[1]); glColor3f(l, l, l); glVertex3f(v[0][0], v[0][1], v[0][2]); } glEnd(); }
}
static void frame(int f, int seed) {
    float time = f * 0.37f; glClearColor(.1f, .2f, .3f, 1); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT); glViewport(0, 0, W, H);
    glMatrixMode(GL_PROJECTION); glLoadIdentity(); glFrustum(-4, 4, -3, 3, 4, 4096); glMatrixMode(GL_MODELVIEW); glLoadIdentity(); glRotatef(f * 7.0f - 20, 0, 1, 0); glRotatef(f * 2.0f, 1, 0, 0); glTranslatef(f * 9.0f, -5.0f * f, -250);
    glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL); glEnable(GL_TEXTURE_2D); if (seed % 4 == 3) { glEnable(GL_CULL_FACE); glCullFace(GL_FRONT); } else glDisable(GL_CULL_FACE); glColor4f(1, 1, 1, 1); glTexEnvf(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    for (int i = 0; i < WALLS_; i++) {
        wall_ *w = &wl[i]; glBindTexture(GL_TEXTURE_2D, w->kind == 5 ? 6 : (GLuint)w->tex);
        if (w->kind == 2) { glPushMatrix(); glTranslatef(0, 20 * sinf(time + w->move), 0); glRotatef(f * 5.0f, 0, 1, 0); }
        if (w->kind == 4) glColor4f(.3f + .08f * f, .7f, 1 - .1f * f, 1);
        if (w->lit && w->kind != 1 && units > 1) {                                    // Quake's way with two textures
            glSelectTextureSGIS(0x835F); glEnable(GL_TEXTURE_2D); glBindTexture(GL_TEXTURE_2D, 5); glTexEnvf(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_BLEND);
            float v[9][7]; for (int k = 0; k < w->n; k++) { memcpy(v[k], w->xyz[k], 12); memcpy(v[k] + 3, w->st[k], 16); }
            if (w->kind == 3) {                                                       // under water
                if (quick && mgl_wave(v[0], w->n, &w->known, 100 + time)) { shortcuts++; waves++; }
                else { glBegin(GL_TRIANGLE_FAN); for (int k = 0; k < w->n; k++) { const float *o = w->xyz[k]; double p = 100 + time; glMTexCoord2fSGIS(0x835E, w->st[k][0], w->st[k][1]); glMTexCoord2fSGIS(0x835F, w->st[k][2], w->st[k][3]);
                    glVertex3f((float)(o[0] + 8 * sin(o[1] * .05 + p) * sin(o[2] * .05 + p)), (float)(o[1] + 8 * sin(o[0] * .05 + p) * sin(o[2] * .05 + p)), o[2]); } glEnd(); }
            } else if (!quick || !mgl_wall(v[0], w->n, &w->known)) { glBegin(GL_POLYGON);
            for (int k = 0; k < w->n; k++) { glMTexCoord2fSGIS(0x835E, w->st[k][0], w->st[k][1]); glMTexCoord2fSGIS(0x835F, w->st[k][2], w->st[k][3]); glVertex3fv(w->xyz[k]); }
            glEnd(); } else shortcuts++;
            glDisable(GL_TEXTURE_2D); glSelectTextureSGIS(0x835E);
        } else {
            if (w->kind == 1 && i % 18 > 6) poly_moves(w, time, i % 18 == 13); else poly(w, 0, i % 36 == 1 ? (f < 4 ? f : 4 + (f - 4) / 3) * 0.37f : time);       // one that moves and then stands still, as letters do
            if (w->kind == 3) { glBindTexture(GL_TEXTURE_2D, 5); glEnable(GL_BLEND); glBlendFunc(GL_ZERO, GL_SRC_COLOR); poly(w, 2, 0); glDisable(GL_BLEND); }       // and with one
        }
        if (w->kind == 2) glPopMatrix();
        if (w->kind == 4) glColor4f(1, 1, 1, 1);
    }
    glBindTexture(GL_TEXTURE_2D, 1); glBegin(GL_TRIANGLE_STRIP);                       // a model's strip, lit differently each time
    for (int k = 0; k < 20; k++) { float l = .4f + .5f * sinf(k + time) * sinf(k + time); glColor3f(l, l, l); glTexCoord2f(k * .125f, k & 1); glVertex3f(40 + k * 6.0f, 40 + (k & 1) * 30.0f + k * k / 8, 60 + k % 5); } glEnd();
    for (int i = 0; i < 6; i++) {                                                      // monsters: still, moving, brighter, drawn twice, over the edge
        glPushMatrix(); glTranslatef(i * 60.0f - 200, -40 + (i == 4 ? f * 3.0f : 0), i == 5 ? 180 : -60); glRotatef(f * 11.0f * (i == 2), 0, 1, 0); glScalef(.35f, .35f, .35f); glBindTexture(GL_TEXTURE_2D, 1 + (GLuint)i % 3);
        monster(pose[i == 1 ? f & 1 : 0], dots[i == 3], i == 2 ? .2f + f * .1f : .6f); glPopMatrix(); glColor4f(1, 1, 1, 1); }
    // Quake's particles: triangles that face the player, all around, a few of them not quite (as another game's might be), and plain ones between
    { float m[16]; glGetFloatv(GL_MODELVIEW_MATRIX, m); static uint8_t dot[64][4]; for (int i = 0; i < 64; i++) { int x = i % 8 - 2, y = i / 8 - 2; dot[i][0] = dot[i][1] = dot[i][2] = 255; dot[i][3] = x * x + y * y < 6 ? 255 : 0; }
      glBindTexture(GL_TEXTURE_2D, 7); glTexImage2D(GL_TEXTURE_2D, 0, 4, 8, 8, 0, GL_RGBA, GL_UNSIGNED_BYTE, dot); glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
      glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA); int small = seed % 2; if (small) glViewport(40, 60, W - 100, H - 90); srand(77u + (unsigned)seed); glBegin(GL_TRIANGLES); { float u[3], r[3]; for (int e = 0; e < 3; e++) { u[e] = m[e * 4 + 1] * 1.5f; r[e] = m[e * 4] * 1.5f; } if (quick) mgl_sparks(u, r); }
      for (int i = 0; i < 700; i++) {
          float at[3] = { rnd(-200, 200) - m[12], rnd(-150, 150) + f * 2 - m[13], rnd(-500, 120) - m[14] }, o[3], size = 1.5f * (1 + rnd(0, 3)), u[3], r[3]; int odd = i % 50 == 20 ? 1 + i / 50 % 3 : 0; GLubyte c[3] = { (GLubyte)(rand() % 6 * 50), (GLubyte)(rand() % 4 * 80), 200 };
          for (int e = 0; e < 3; e++) { o[e] = m[e * 4] * at[0] + m[e * 4 + 1] * at[1] + m[e * 4 + 2] * at[2]; u[e] = m[e * 4 + 1] * size; r[e] = m[e * 4] * size; if (odd == 1) u[e] += m[e * 4 + 2] * size; if (odd == 2) r[e] *= 2.5f; }
          if (seed % 3 == 1) for (int e = 0; e < 3; e++) u[e] = -u[e];
          if (seed % 5 == 2) for (int e = 0; e < 3; e++) r[e] = -r[e];
          if (quick && !odd && i != 640 && seed % 3 != 1 && seed % 5 != 2 && mgl_spark(o, size / 1.5f, c)) { shortcuts++; continue; }
          glColor3ubv(c); glTexCoord2f(0, 0); glVertex3fv(o); glTexCoord2f(odd == 3 ? .5f : 1, 0); glVertex3f(o[0] + u[0], o[1] + u[1], o[2] + u[2]); if (i == 640) glColor3ub(1, 2, 3); glTexCoord2f(0, 1); glVertex3f(o[0] + r[0], o[1] + r[1], o[2] + r[2]);
      }
      glEnd(); glDisable(GL_BLEND); glViewport(0, 0, W, H); glColor4f(1, 1, 1, 1); }
    // The status bar: rectangles that stay, one that changes, one in colours of its own, and two rectangles in one glBegin
    glDisable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE); glMatrixMode(GL_PROJECTION); glLoadIdentity(); glOrtho(0, 320, 240, 0, -99999, 99999); glMatrixMode(GL_MODELVIEW); glLoadIdentity(); glColor4f(1, 1, 1, 1);
    for (int i = 0; i < 12; i++) { float x = i * 24.0f + 10, s = i == 5 ? (f & 3) * .25f : .25f; glBindTexture(GL_TEXTURE_2D, 1 + (GLuint)(i % 3)); glBegin(GL_QUADS);
        for (int q = 0; q < (i == 7 ? 2 : 1); q++) for (int k = 0; k < 4; k++) { int r = k == 1 || k == 2, d = k > 1; if (i == 9) glColor4f(r, d, .5f, 1); glTexCoord2f(s + r * .25f, d * .5f); glVertex2f(x + r * 20, 200 + q * 15 + d * 12); } glEnd(); glColor4f(1, 1, 1, 1); }
}
// Light that flickers: pieces of textures that change, most of them to what they were. The first way of playing sends whole new textures each time.
static uint8_t lit[3][128 * 64 * 4];
static void flicker(int f, int whole) {
    static const GLenum form[3] = { GL_RGBA, GL_LUMINANCE, GL_RGB }; static const int size[3] = { 4, 1, 3 }; srand(1000u + (unsigned)f);
    for (int k = 0; k < 3; k++) for (int n = 0; n < (f ? 9 : 1); n++) {
        int c = size[k], x = f ? rand() % 100 : 0, y = f ? rand() % 50 : 0, w = f ? 1 + rand() % 28 : 128, h = f ? 1 + rand() % 14 : 64, same = f && n % 3, all = n == 8 && f & 1; static uint8_t piece[128 * 64 * 4];
        if (all) { x = y = 0; w = 128; h = 64; }
        for (int b = 0; b < h; b++) for (int a = 0; a < w; a++) for (int e = 0; e < c; e++) { uint8_t *o = &lit[k][((y + b) * 128 + x + a) * c + e]; if (!same || (all && a == 77 && b == 9)) *o = e == 3 ? 255 : (uint8_t)(70 + 20 * (rand() % 2) + (x + a + y + b + e * 20) % 60); piece[(b * w + a) * c + e] = *o; }
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1); glBindTexture(GL_TEXTURE_2D, (GLuint)(8 + k));
        if (whole && !k && (n == 8 || !f)) {                                            // as RGB, which is stored in another way
            static uint8_t rgb_[128 * 64 * 3]; for (int i = 0; i < 128 * 64; i++) memcpy(rgb_ + i * 3, lit[0] + i * 4, 3);
            GLuint id = 8; glDeleteTextures(1, &id); glTexImage2D(GL_TEXTURE_2D, 0, 3, 128, 64, 0, GL_RGB, GL_UNSIGNED_BYTE, rgb_);
        } else if (whole) { if (n == 8 || !f) { GLuint id = (GLuint)(8 + k); glDeleteTextures(1, &id); glTexImage2D(GL_TEXTURE_2D, 0, k == 1 ? GL_LUMINANCE : 3, 128, 64, 0, form[k], GL_UNSIGNED_BYTE, lit[k]); } }
        else if (!f || all) glTexImage2D(GL_TEXTURE_2D, 0, k == 1 ? GL_LUMINANCE : 3, 128, 64, 0, form[k], GL_UNSIGNED_BYTE, lit[k]);
        else glTexSubImage2D(GL_TEXTURE_2D, 0, x, y, w, h, form[k], GL_UNSIGNED_BYTE, piece);
        glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST); glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    }
    glColor4f(1, 1, 1, 1); for (int k = 0; k < 3; k++) { glBindTexture(GL_TEXTURE_2D, (GLuint)(8 + k)); if (k == f % 3) glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR); glBegin(GL_QUADS); for (int c = 0; c < 4; c++) { int r = c == 1 || c == 2, d = c > 1; glTexCoord2f((float)r + .003f, (float)d); glVertex2f(10 + k * 70 + r * 64.0f, 20 + d * 32.0f); } glEnd(); }
}
// So many other walls that the memory for them is full, as after a few levels: all of them are forgotten, and the numbers start again.
static void fill(void) {
    static const float at[3][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 } }; float v[3][7] = { { 0 } }; grSstIdle(); glClear(GL_COLOR_BUFFER_BIT); glSelectTextureSGIS(0x835F); glEnable(GL_TEXTURE_2D); glBindTexture(GL_TEXTURE_2D, 5); glTexEnvf(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_BLEND);
    for (int i = 0; i < 16500; i++) { unsigned known = 0; for (int k = 0; k < 3; k++) { v[k][0] = at[k][0] + i; v[k][1] = at[k][1]; v[k][2] = -500; } mgl_wall(v[0], 3, &known); if (!(i & 255)) grSstIdle(); }
    glDisable(GL_TEXTURE_2D); glSelectTextureSGIS(0x835E); grSstIdle();
}
static int worst[12]; static uint64_t flickers[2];
static uint64_t play(int seed, int shapes, int two) {
    const int most = W * H / (seed % 4 == 3 ? 600 : 3000);                           // with culling, rounding decides whether a wall seen from its edge is there: a line
    settings.shapes = shapes == 1 || shapes == 2; quick = shapes == 2; settings.tmus = two ? 2 : 1; ok(mgl_open(W, H), "opens"); if (!shapes) { pi_mesh.start = NULL; pi_texels.part = NULL; }      /* the first way: through Glide, as with another driver */ uint64_t sent = 0, textures = 0;
    for (int n = 1; n <= 6; n++) texture(n, n == 6);
    for (int f = 0; f < FRAMES; f++) {
        if (f == 5) { grSstIdle(); sent = host.dwords; }                               // the first ones are for learning
        if (f == 3 && seed == 38 && two && quick) fill();
        frame(f, seed); grSstIdle(); uint64_t before = host.dwords; flicker(f, !shapes); grSstIdle(); if (f >= 5) textures += host.dwords - before; grab();
        if (!shapes) memcpy(was[f], px, sizeof was[f]);
        else { int bad = 0; for (int k = 0; k < W * H; k++) for (int e = 0; e < 3; e++) if (abs(px[k * 4 + e] - was[f][k * 4 + e]) > 24) { bad++; break; }
            int all_bad = bad;
            bad = 0; for (int y = 40; y < 104; y++) for (int k = 0; k < 3; k++) for (int x = 0; x < 128 * 4; x++) { int at = (y * W + 20 + 140 * k) * 4 + x; bad += abs(px[at] - was[f][at]) > (k == f % 3 ? 8 : 0); } /* between texels, the ordinary way rounds to a 16th */ ok(!bad, "a changed texture, to the last texel"); bad = all_bad;
            if (bad > worst[seed % 12]) worst[seed % 12] = bad; ok(bad < most, "the same picture"); if (bad >= most || getenv("TELL")) printf("  seed %d, frame %d, %d textures: %d pixels differ\n", seed, f, two + 1, bad);
            if (getenv("SHOTS") && (bad >= most || getenv("TELL"))) { char n[80]; for (int v = 0; v < 2; v++) { snprintf(n, sizeof n, "%s/%d_%d_%d_%d.ppm", getenv("SHOTS"), seed, two, f, v); FILE *o = fopen(n, "wb"); fprintf(o, "P6 %d %d 255\n", W, H); for (int k = 0; k < W * H; k++) fwrite((v ? px : was[f]) + k * 4, 1, 3, o); fclose(o); } } }
    }
    grSstIdle(); sent = host.dwords - sent - textures; flickers[shapes > 0] += textures; mgl_close(); return sent;
}
int main(int argc, char **argv) {                              // test_gl FIRST: twelve other scenes
    const int first = argc > 1 ? atoi(argv[1]) : 0;
    uint64_t all[4] = { 0 }; unsigned fbo; if (!offscreen_open(W, H, &fbo) || !render_init(W, H, fbo, NULL)) return 2;
    for (int i = 0; i < 14; i++) for (int two = 0; two < 2; two++) { const int seed = i < 12 ? first + i : i == 12 ? 38 : 3391;      // 3391: a wall cut at the edge of the view that starts with a sliver. 38: walls drawn twice, with more repeats than fit in 16 bits
        static char n[40]; snprintf(n, sizeof n, "scene %d, %d textures", seed, two + 1); what = n; make(seed); make_model(); for (int s = 0; s < 4; s++) all[s] += play(seed, s, two); }
    ok(all[1] * 4 < all[0] * 3, "a quarter less is sent"); ok(all[2] < all[1], "the shortcuts send more"); ok(all[3] * 50 < all[0] * 51, "finished corners take more bytes"); ok(shortcuts > 30000 && waves > 300 && moved > 500, "the shortcuts are not taken"); ok(!rstats.bad && !rstats.unknown, "no damaged commands"); ok(flickers[1] * 9 < flickers[0] * 2, "too much of the textures is sent again");
    if (getenv("TELL")) for (int i = 0; i < 12; i++) printf("  seed %d: %d at the most\n", i, worst[i]);
    printf("gl: %s, %d checks, %d failed; remembering shapes sends %.0f%%, with %d shortcuts %.0f%%; finished corners %.1f%%\n", fails ? "FAILED" : "ok", checks, fails, 100.0 * all[1] / all[0], shortcuts, 100.0 * all[2] / all[0], 100.0 * all[3] / all[0]); return fails != 0;
}
