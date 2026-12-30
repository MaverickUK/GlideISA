// The start-up animation. The logo is made of the board's own artwork, given depth and a bevel. It is drawn with 4 samples a pixel,
// bump mapped, reflects a made-up room and is itself reflected in the board below. Bloom comes from post.c.
#define _GNU_SOURCE
#include "intro.h"
#include <GLES2/gl2.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "glide_stream.h"
#include "logo3d.h"
#include "post.h"
#include "render.h"

#define LENGTH 3.0              // seconds. The driver gives up on a card that does nothing for about 4, so no longer than this
#define FADE   0.3              // the end of it
#define LONGEST 30.0            // a game that shows nothing at all: stop, so that the Pi can rest
#define AGAIN  15.0             // seconds. A game that opens the card again soon after is still the same game
#define FLOOR  -0.42f
#define BACK   -9.0f
#define W 640
#define H 480

static bool on, waiting;        // waiting: a game has opened the card again, and has not said yet whether it wants this
static double begun, last_used, next_frame, ending; static bool ever; static unsigned frames;
static double clock_now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + (double)t.tv_nsec * 1e-9; }
unsigned intro_shown(void) { return frames; }
double (*intro_time)(void) = clock_now;
#define now() intro_time()
bool intro_on(void) { return on && !waiting; }

// ---------------------------------------------------------------- what it needs
static const char vs_solid[] = "attribute vec3 a_pos; attribute vec4 a_col; uniform mat4 u_see; uniform mat3 u_turn; uniform vec3 u_eye, u_move; uniform float u_mirror, u_size, u_floor;\n"
    "varying highp vec3 v_n, v_to, v_p; varying highp float v_y;\n"
    "void main() { vec3 q = a_pos * u_size, p = u_turn * q + u_move; v_y = p.y; p.y = mix(p.y, 2.0 * u_floor - p.y, u_mirror); gl_Position = u_see * vec4(p, 1.0);\n"
    " p.y = v_y; v_n = u_turn * a_col.xyz; v_to = vec3(u_eye.x, mix(u_eye.y, 2.0 * u_floor - u_eye.y, u_mirror), u_eye.z) - p; v_p = q; }\n";
static const char fs_solid[] = "precision highp float; varying highp vec3 v_n, v_to, v_p; varying highp float v_y;\n"
    "uniform sampler2D u_tex, u_room; uniform vec3 u_colour, u_light; uniform float u_metal, u_fade, u_mirror, u_floor, u_sweep;\n"
    "void main() {\n"
    " vec3 b = texture2D(u_tex, v_p.xy * 3.0 + v_p.zz * 2.0).xyz * 2.0 - 1.0;\n"
    " vec3 N = normalize(v_n + vec3(b.xy, 0.0) * mix(0.05, 0.16, u_metal)), V = normalize(v_to), L = normalize(u_light), R = reflect(-V, N);\n"
    " vec2 at = R.xy / (2.0 * sqrt(max(2.0 + 2.0 * R.z, 0.002))) + 0.5;\n"
    " vec3 room = texture2D(u_room, at).rgb;\n"
    " float d = max(dot(N, L), 0.0), edge = 1.0 - max(dot(N, V), 0.0), s = pow(max(dot(R, L), 0.0), 40.0);\n"
    " vec3 paint = u_colour * (0.24 + 0.72 * d) + room * (0.12 + 0.60 * edge * edge * edge) + s * 0.5;\n"
    " vec3 metal = u_colour * (0.16 + 0.50 * d + room * 1.5) + vec3(1.0, 0.85, 0.55) * s * 0.9;\n"
    " float g = 1.0 - min(abs(v_p.x + v_p.y * 0.6 - u_sweep) * 7.0, 1.0);\n"
    " vec3 c = mix(paint, metal, u_metal) + g * g * mix(vec3(0.75), vec3(1.0, 0.8, 0.4), u_metal);\n"
    " c *= mix(1.0, clamp(1.0 - (v_y - u_floor) * 0.9, 0.0, 1.0), u_mirror);\n"
    " gl_FragColor = vec4(c * u_fade, 1.0);\n}\n";
static const char vs_floor[] = "attribute vec3 a_pos; uniform mat4 u_see; varying highp vec3 v_p;\nvoid main() { v_p = a_pos; gl_Position = u_see * vec4(a_pos, 1.0); }\n";
static const char fs_floor[] = "precision highp float; varying highp vec3 v_p; uniform sampler2D u_tex; uniform float u_fade; uniform vec3 u_light;\n"
    "void main() { vec4 t = texture2D(u_tex, v_p.xz * 0.42 + 0.5); float far = clamp(1.25 - length(v_p.xz - vec2(0.0, 0.4)) * 0.33, 0.0, 1.0), glow = clamp(1.0 - length(v_p.xz - vec2(u_light.x * 0.5, 0.5)) * 0.8, 0.0, 1.0);\n"
    " vec3 c = t.rgb * (0.35 + 0.9 * glow) * far; c = mix(vec3(0.015, 0.09, 0.09), c, far); gl_FragColor = vec4(c * u_fade, mix(0.52, 0.85, t.a)); }\n";

// Behind it all: a glow on the horizon, stronger behind the logo.
static const char vs_sky[] = "attribute vec3 a_pos; varying highp vec2 v_at;\nvoid main() { v_at = a_pos.xy; gl_Position = vec4(a_pos.xy, 1.0, 1.0); }\n";
static const char fs_sky[] = "precision highp float; varying highp vec2 v_at; uniform float u_fade, u_line; uniform sampler2D u_tex;\n"
    "void main() { float g = max(1.0 - (v_at.y - u_line) * 0.75, 0.0), m = max(1.0 - dot(v_at, v_at) * 0.7, 0.0); g *= g * g; m *= m;\n"
    " vec3 c = vec3(0.006, 0.014, 0.024) + vec3(0.02, 0.17, 0.16) * g * (0.45 + 0.55 * m) + vec3(0.03, 0.06, 0.12) * m;\n"
    " c += (texture2D(u_tex, v_at * vec2(5.0, 3.75)).r - 0.5) * 0.012;\n"          // a little grain, so that the slow change shows no bands
    " gl_FragColor = vec4(c * u_fade, 1.0); }\n";

static GLuint solid, ground, sky, points, faces, bumps, room, board, pic, depth, fbo; static uint32_t made;
static int n_white, n_all;
typedef struct { int16_t p[4]; int8_t n[4]; } point_t;

static float hashf(int x, int y) { uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u; h = (h ^ h >> 13) * 1274126177u; return (float)((h ^ h >> 16) & 0xffff) / 65535.0f; }
static float noise(float x, float y, int wrap) {
    int i = (int)floorf(x), j = (int)floorf(y); float f = x - (float)i, g = y - (float)j; f = f * f * (3 - 2 * f); g = g * g * (3 - 2 * g);
#define AT(a, b) hashf(((a) % wrap + wrap) % wrap, ((b) % wrap + wrap) % wrap)
    return (AT(i, j) * (1 - f) + AT(i + 1, j) * f) * (1 - g) + (AT(i, j + 1) * (1 - f) + AT(i + 1, j + 1) * f) * g;
#undef AT
}
static GLuint texture(const uint8_t *px, int size, bool repeat) {
    GLuint t; glGenTextures(1, &t); glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, t); glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, size, size, 0, GL_RGBA, GL_UNSIGNED_BYTE, px); glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE);
    return t;
}
static uint8_t byte(float v) { return (uint8_t)(v <= 0 ? 0 : v >= 1 ? 255 : v * 255 + 0.5f); }
static float soft(float a, float b, float v) { v = (v - a) / (b - a); v = v < 0 ? 0 : v > 1 ? 1 : v; return v * v * (3 - 2 * v); }

static void make_textures(void) {
    static uint8_t px[256 * 256 * 4];
    // Small dents, as slopes.
    for (int y = 0; y < 128; y++) for (int x = 0; x < 128; x++) {
        float h[3]; for (int k = 0; k < 3; k++) { float u = (float)(x + (k == 1)) / 8, v = (float)(y + (k == 2)) / 8; h[k] = noise(u, v, 16) + 0.5f * noise(u * 2, v * 2, 32); }
        uint8_t *p = px + (y * 128 + x) * 4; p[0] = byte(0.5f + (h[0] - h[1]) * 1.6f); p[1] = byte(0.5f + (h[0] - h[2]) * 1.6f); p[2] = p[3] = 255;
    }
    bumps = texture(px, 128, true);
    // The room, as a mirror ball sees it: dark, green from the board below, with two long lamps and a window.
    for (int y = 0; y < 128; y++) for (int x = 0; x < 128; x++) {
        float a = ((float)x + 0.5f) / 64 - 1, b = ((float)y + 0.5f) / 64 - 1, r2 = a * a + b * b, k = 2 * sqrtf(r2 < 1 ? 1 - r2 : 0), rx = a * k, ry = b * k, rz = 1 - 2 * r2;
        float up = soft(-0.1f, 0.9f, ry), down = soft(0.05f, -0.8f, ry), lamp = soft(0.10f, 0.05f, fabsf(ry - 0.45f - 0.25f * rx)) + 0.8f * soft(0.06f, 0.02f, fabsf(ry - 0.75f - 0.2f * rx));
        float window = soft(0.25f, 0.2f, fabsf(rx + 0.65f)) * soft(0.35f, 0.3f, fabsf(ry - 0.05f)) * (rz > -0.6f), c = lamp + window * 0.75f; uint8_t *p = px + (y * 128 + x) * 4;
        p[0] = byte(0.07f + 0.16f * up + 0.02f * down + c); p[1] = byte(0.09f + 0.22f * up + 0.24f * down + c * 0.98f); p[2] = byte(0.13f + 0.36f * up + 0.12f * down + c * 0.92f); p[3] = 255;
    }
    room = texture(px, 128, false);
    // The board: green, with tracks and pads in gold. They go along, turn by 45 degrees and stop at a pad.
    static float gold[256][256]; memset(gold, 0, sizeof gold);
    for (int i = 0; i < 30; i++) {
        float x = 256 * hashf(i, 1), y = 8 + 16 * (float)(i % 16), dir = 0; int left = 60 + (int)(90 * hashf(i, 3)), turn = 20 + (int)(50 * hashf(i, 4)), way = hashf(i, 5) > 0.5f ? 1 : -1;
        for (int s = 0; s <= left; s++) {
            float r = s == 0 || s == left ? 4.5f : 1.3f, hole = r > 2 ? 1.8f : 0; dir = s > turn && s < turn + 16 ? (float)way : 0;
            for (int v = -6; v <= 6; v++) for (int u = -6; u <= 6; u++) {
                float d = sqrtf((float)(u * u + v * v)), g = soft(r + 0.7f, r - 0.7f, d) * (hole ? soft(hole - 0.6f, hole + 0.6f, d) : 1), *t = &gold[((int)y + v) & 255][((int)x + u) & 255];
                if (g > *t) *t = g;
            }
            x += 1; y += dir;
        }
    }
    for (int y = 0; y < 256; y++) for (int x = 0; x < 256; x++) {
        float g = gold[y][x], n = 0.9f + 0.2f * noise((float)x / 4, (float)y / 4, 64); uint8_t *p = px + (y * 256 + x) * 4;
        p[0] = byte((0.02f + 0.60f * g) * n); p[1] = byte((0.15f + 0.28f * g) * n); p[2] = byte((0.09f + 0.06f * g) * n); p[3] = byte(g);
    }
    board = texture(px, 256, true);
}

// The outlines get a front, a back, sides, and a bevel in between.
static void make_solid(void) {
    enum { RINGS = sizeof logo_rings, POINTS = sizeof logo_points / sizeof *logo_points, FRONTS = sizeof logo_fronts / sizeof *logo_fronts };
    static point_t v[POINTS * 16]; static uint16_t f[(FRONTS * 2 + POINTS * 18)]; int nv = 0, nf = 0;
    static const int bevel = 68;
    for (int gold = 0; gold < 2; gold++) {
        int deep = gold ? 900 : 1150, base = nv, at = 0;                  // half the thickness
        for (int side = 0; side < 2; side++) for (int i = 0; i < POINTS; i++) v[nv++] = (point_t){ { logo_points[i][2], logo_points[i][3], (int16_t)(side ? -deep : deep), 0 }, { 0, 0, side ? -127 : 127, 0 } };
        for (int side = 0; side < 2; side++) for (int i = gold ? LOGO_WHITE_FRONTS : 0; i < (gold ? FRONTS : LOGO_WHITE_FRONTS); i++) {
            int k = side ? i / 3 * 3 + 2 - i % 3 : i; f[nf++] = (uint16_t)(base + side * POINTS + logo_fronts[k]); }
        for (int r = 0; r < RINGS; at += logo_rings[r++]) if (gold == (r >= LOGO_WHITE_RINGS)) for (int i = 0; i < logo_rings[r]; i++) {
            const int16_t *a = logo_points[at + i], *b = logo_points[at + (i + 1) % logo_rings[r]]; float dx = (float)(b[0] - a[0]), dy = (float)(b[1] - a[1]), l = sqrtf(dx * dx + dy * dy), nx = dy / l, ny = -dx / l;
            for (int s = 0; s < 3; s++) {                                 // the side, then the bevel in front, then the one behind
                static const uint8_t two[6] = { 0, 1, 2, 0, 2, 3 }; int z = deep - bevel; float t = s ? 90 : 127; int8_t n[4] = { (int8_t)(nx * t), (int8_t)(ny * t), (int8_t)(s == 1 ? 90 : s == 2 ? -90 : 0), 0 };
                for (int k = 0; k < 6; k++) f[nf++] = (uint16_t)(nv + two[k]);
                for (int k = 0; k < 4; k++) {                             // low a, low b, high b, high a
                    const int16_t *p = k == 1 || k == 2 ? b : a; bool high = k > 1, in = s == 1 ? high : s == 2 && !high; int zz = s == 0 ? (high ? z : -z) : s == 1 ? (high ? deep : z) : high ? -z : -deep;
                    point_t *q = &v[nv++]; q->p[0] = p[in ? 2 : 0]; q->p[1] = p[in ? 3 : 1]; q->p[2] = (int16_t)zz; memcpy(q->n, n, 4);
                }
            }
        }
        if (!gold) n_white = nf;
    }
    n_all = nf;
    glGenBuffers(1, &points); glBindBuffer(GL_ARRAY_BUFFER, points); glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)nv * sizeof *v), v, GL_STATIC_DRAW);
    glGenBuffers(1, &faces); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, faces); glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)((size_t)nf * sizeof *f), f, GL_STATIC_DRAW);
}
static bool make(void) {
    if (made == render_age()) return fbo != 0;
    made = render_age(); fbo = 0;
    solid = post_program(vs_solid, fs_solid); ground = post_program(vs_floor, fs_floor); sky = post_program(vs_sky, fs_sky); make_textures(); make_solid();
    // Twice as wide and high as it is shown: four samples for each pixel, on any GPU.
    glGenTextures(1, &pic); glBindTexture(GL_TEXTURE_2D, pic); glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, W * 2, H * 2, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glGenRenderbuffers(1, &depth); glBindRenderbuffer(GL_RENDERBUFFER, depth); glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT16, W * 2, H * 2);
    glGenFramebuffers(1, &fbo); glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, pic, 0); glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE) return true;
    fprintf(stderr, "no start-up animation: the GPU cannot draw at %dx%d\n", W * 2, H * 2);
    glDeleteFramebuffers(1, &fbo); fbo = 0; return false;
}

// ---------------------------------------------------------------- one frame
static void f1(GLuint p, const char *n, float v) { glUniform1f(glGetUniformLocation(p, n), v); }
static void f3(GLuint p, const char *n, float a, float b, float c) { glUniform3f(glGetUniformLocation(p, n), a, b, c); }
static void (*over)(void);                       // draws on top of the finished picture
static void draw(double t, float fade) {
    // It comes in turning, slows down, and faces us from 2.1 seconds on. After that it only sways.
    float in = t < 2.1 ? (float)(t / 2.1) : 1, left = (1 - in) * (1 - in) * (1 - in), sway = (float)(t > 2.1 ? t - 2.1 : 0);
    float turn = -left * 4.5f * 3.14159265f + 0.10f * sinf(sway * 1.3f) , tilt = 0.10f + 0.5f * left, up = 0.10f + 0.45f * left, away = -6.0f * left, eye_y = 0.26f, eye_z = 2.12f;
    float ca = cosf(turn), sa = sinf(turn), cb = cosf(tilt), sb = sinf(tilt), near = 0.5f, far = 20, k = 2.05f;    // k: how narrow the view is
    // Turned round its own middle, then tilted. By columns.
    float m[9] = { ca, sb * sa, -cb * sa, 0, cb, sb, sa, -sb * ca, cb * ca };
    float look = 0.105f, cl = cosf(look), sl = sinf(look);                // the eye looks down a little
    float p22 = (far + near) / (near - far), p23 = 2 * far * near / (near - far), ty = -(cl * eye_y - sl * eye_z), tz = -(sl * eye_y + cl * eye_z);
    float see[16] = { k * H / W, 0, 0, 0, 0, k * cl, p22 * sl, -sl, 0, -k * sl, p22 * cl, -cl, 0, k * ty, p22 * tz + p23, -tz };
    float light[3] = { 1.5f * sinf((float)t * 2.2f - 1.2f), 1.3f, 2.4f };  // a lamp that goes past
    if (t < 0.15) fade *= (float)(t / 0.15);

    glBindFramebuffer(GL_FRAMEBUFFER, fbo); glViewport(0, 0, W * 2, H * 2); glDisable(GL_SCISSOR_TEST); glDisable(GL_BLEND); glColorMask(1, 1, 1, 1); glDepthMask(1); glDepthRangef(0, 1);
    glClearColor(0.006f * fade, 0.014f * fade, 0.020f * fade, 1); glClearDepthf(1); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glDisableVertexAttribArray(2); glDisableVertexAttribArray(3);          // they still point at the game's
    glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL); glEnable(GL_CULL_FACE); glCullFace(GL_BACK);
    // Nearest first, so that nothing is worked out twice: the logo, its mirror image under the board, and further down the board and the sky.
    glUseProgram(solid); glBindBuffer(GL_ARRAY_BUFFER, points); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, faces);
    glVertexAttribPointer(0, 3, GL_SHORT, GL_FALSE, sizeof(point_t), (void *)0); glVertexAttribPointer(1, 4, GL_BYTE, GL_TRUE, sizeof(point_t), (void *)8);
    glUniformMatrix4fv(glGetUniformLocation(solid, "u_see"), 1, GL_FALSE, see); glUniformMatrix3fv(glGetUniformLocation(solid, "u_turn"), 1, GL_FALSE, m); f1(solid, "u_size", 1.0f / 16000);
    f3(solid, "u_eye", 0, eye_y, eye_z); f3(solid, "u_move", 0, up, away); f3(solid, "u_light", light[0], light[1], light[2]);
    f1(solid, "u_floor", FLOOR); f1(solid, "u_fade", fade); f1(solid, "u_sweep", (float)(t - 2.35) * 4.5f); glUniform1i(glGetUniformLocation(solid, "u_tex"), 0); glUniform1i(glGetUniformLocation(solid, "u_room"), 2);
    glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D, room); glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, bumps);
    for (int mirror = 0; mirror < 2; mirror++) {
        f1(solid, "u_mirror", (float)mirror); glFrontFace(mirror ? GL_CW : GL_CCW);
        f3(solid, "u_colour", 0.93f, 0.92f, 0.86f); f1(solid, "u_metal", 0); glDrawElements(GL_TRIANGLES, n_white, GL_UNSIGNED_SHORT, (void *)0);
        f3(solid, "u_colour", 1.0f, 0.70f, 0.24f); f1(solid, "u_metal", 1); glDrawElements(GL_TRIANGLES, n_all - n_white, GL_UNSIGNED_SHORT, (void *)((size_t)n_white * 2));
    }
    glBindBuffer(GL_ARRAY_BUFFER, 0); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0); glDisable(GL_CULL_FACE); glDisableVertexAttribArray(1); glDepthMask(0);
    float line = (see[5] * FLOOR + see[9] * BACK + see[13]) / (see[7] * FLOOR + see[11] * BACK + see[15]), above[4][3] = { { -1, line, 0 }, { 1, line, 0 }, { -1, 1, 0 }, { 1, 1, 0 } };
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, above); glUseProgram(sky); glUniform1i(glGetUniformLocation(sky, "u_tex"), 0); f1(sky, "u_fade", fade); f1(sky, "u_line", line); glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    // The board covers most of the mirror image. The sky starts at its far edge.
    static const float q[4][3] = { { -9, FLOOR, 2.4f }, { 9, FLOOR, 2.4f }, { -9, FLOOR, BACK }, { 9, FLOOR, BACK } };
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, q); glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(ground); glUniformMatrix4fv(glGetUniformLocation(ground, "u_see"), 1, GL_FALSE, see); glUniform1i(glGetUniformLocation(ground, "u_tex"), 0); f1(ground, "u_fade", fade); f3(ground, "u_light", light[0], light[1], light[2]);
    glBindTexture(GL_TEXTURE_2D, board); glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glDisable(GL_BLEND); glDisable(GL_DEPTH_TEST); glEnableVertexAttribArray(1);
    glDisable(GL_CULL_FACE); glFrontFace(GL_CCW); glEnableVertexAttribArray(2); glEnableVertexAttribArray(3);
    glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D, 0); glActiveTexture(GL_TEXTURE0);
    unsigned done = post_frame(GS_LOOK_PUT(2, GS_LOOK_BLOOM), pic, W, H, false);
    if (over) { glBindFramebuffer(GL_FRAMEBUFFER, post_fbo()); glViewport(0, 0, W, H); over(); }
    render_put(done, W, H); post_forget();
}
static const char *const *said; static int nsaid;
static void words(void) {
    static uint32_t px[W * H]; memset(px, 0, sizeof px); int y = 44;
    for (int k = 1; k <= nsaid; k++) { int i = k % nsaid, size = i ? 2 : 3, w = (int)strlen(said[i]) * 6 * size; if (w <= W) post_text(px, W, (W - w) / 2, y, size, i ? 0xffb8d8c8 : 0xff48b4e8, said[i]); y += 28; }       // ABGR
    static const char vs[] = "attribute vec3 a_pos, a_tex; varying highp vec2 v_uv; void main() { gl_Position = vec4(a_pos, 1.0); v_uv = vec2(a_tex.x, 1.0 - a_tex.y); }\n",
        fs[] = "precision highp float; varying highp vec2 v_uv; uniform sampler2D u_tex; void main() { gl_FragColor = texture2D(u_tex, v_uv); }\n";
    GLuint p = post_program(vs, fs), t; glGenTextures(1, &t); glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, t);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, px); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glUseProgram(p); glUniform1i(glGetUniformLocation(p, "u_tex"), 0); glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA); post_quad(0, 2); glDisable(GL_BLEND); glDeleteTextures(1, &t); glDeleteProgram(p);
}
void intro_wait(const char *const *lines, int n) { if (!make()) return; said = lines; nsaid = n; over = words; draw(2.1, 1); over = NULL; }

// ---------------------------------------------------------------- when
static double at(void) { return now() - begun; }
static void frame(void) {
    if (!make()) { on = false; return; }
    if (!frames) begun = now();                                          // the first one takes longer: the shaders are made for it
    double t = at(); float fade = ending ? (float)((ending - t) / FADE) : 1;
    draw(t, fade < 0 ? 0 : fade > 1 ? 1 : fade); frames++;
}
void intro_tick(void) {
    if (!intro_on()) return;
    double t = now();
    if (t < next_frame) return;
    frame(); next_frame = t + 1 / 60.0 - 0.003;                          // showing it waits for the monitor anyway
    if (on && at() > LONGEST) { on = false; last_used = now(); }
}
void intro_command(int what) {
    double t = now();
    if (what < 0) { waiting = on; return; }                              // the card was opened: the same game again, or another
    if (what) {
        if (on) waiting = false;
        else if ((!last_used || t - last_used > AGAIN) && !(what == 2 && ever)) { on = ever = true; waiting = false; frames = 0; ending = 0; next_frame = 0; frame(); }
        return;
    }
    if (intro_on()) {                                                    // the game's first picture is there: finish, and then show it
        double e = at() + FADE; ending = e > LENGTH ? e : LENGTH;
        while (on && at() < ending) frame();
        t = now();
    }
    on = waiting = false; last_used = t;
}
