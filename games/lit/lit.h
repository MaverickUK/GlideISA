// The lighting that the mock-ups in games/doom and games/wolfenstein share: what the Pi would do. Included by each game's one file, so everything is static.
// The game lists its walls, floors, things and lights, in units of a 64th of a wall, z up. This draws them with OpenGL ES 2:
//   begin(), put()    a piece of the picture        light()    something that gives light        see()    this piece can be seen
// GPL-2.0-or-later, as it began as part of the Doom mock-up.
#pragma once
#include <GLES2/gl2.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "tune.h"
_Bool offscreen_open(int w, int h, unsigned *fbo); _Bool kms_open(int a, int b, int *w, int *h); void kms_present(int n); void *output_proc(const char *n);
#define W 640
#define H 480
#define NL 8
#define FACE 128                                         // a shadow picture: six of these for each light
#define MOST 6                                           // lights on one surface: the strongest. The page chooses how many, 3 to start with
typedef struct { float x, y, z; } v3;
static v3 V(float x, float y, float z) { return (v3){ x, y, z }; }
static v3 add(v3 a, v3 b, float k) { return V(a.x + b.x * k, a.y + b.y * k, a.z + b.z * k); }
static float dot(v3 a, v3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

// What differs between games. Set before lit_start()
static int VH = 403;                                     // the height of the 3D picture, above the status bar
static float wide = 1, tall = 384 / (403 / 2.0f), nearest = 3;      // 1 over the tangent of half the angle seen, each way; and how near a wall can be
static double step_ms = 28.6;                            // how long the game takes over one moment
static int port_ = 8080;
static int thing_lights = MOST;                          // on a monster or an object, at most
static int evenly;                                       // 1: no darker with distance, and every floor and ceiling is flat, so none casts a shadow
static float room_light = 1;                             // of what the game says, when our lights are on

// ------------------------------------------------------------ textures
typedef struct { GLuint id, bump; int w, h, left, top; float glow; } tex_t;

static int smooth_;
static GLuint *made; static int nmade, mmade;           // every picture of the game, for filter()
static GLuint upload(const uint32_t *px, int w, int h, int clamp) {
    GLuint t; glGenTextures(1, &t); if (nmade == mmade) made = realloc(made, sizeof *made * (size_t)(mmade = mmade * 2 + 256)); made[nmade++] = t; glBindTexture(GL_TEXTURE_2D, t); glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    if (!clamp) glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, smooth_ ? GL_LINEAR : GL_NEAREST); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, clamp ? GL_LINEAR : GL_NEAREST_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, clamp ? GL_CLAMP_TO_EDGE : GL_REPEAT); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, clamp ? GL_CLAMP_TO_EDGE : GL_REPEAT); return t;
}
static GLuint bumps(const uint32_t *px, int w, int h) {                 // how the brightness changes across and down, worked out once instead of at every pixel
    uint32_t *o = malloc((size_t)(w * h) * 4); float *l = malloc((size_t)(w * h) * sizeof *l);
    for (int i = 0; i < w * h; i++) l[i] = ((float)(px[i] & 255) * .3f + (float)(px[i] >> 8 & 255) * .59f + (float)(px[i] >> 16 & 255) * .11f) / 255;
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { float a = l[y * w + (x + 1) % w] - l[y * w + (x + w - 1) % w], b = l[(y + 1) % h * w + x] - l[(y + h - 1) % h * w + x]; o[y * w + x] = 0xff000000u | (uint32_t)(128.5f + a * 127) | (uint32_t)(128.5f + b * 127) << 8; }
    GLuint t = upload(o, w, h, 0); nmade--; free(o); free(l); return t;
}
static void filter(void) { if (smooth_ == tune[T_SMOOTH]) return; smooth_ = tune[T_SMOOTH]; for (int i = 0; i < nmade; i++) { glBindTexture(GL_TEXTURE_2D, made[i]); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, smooth_ ? GL_LINEAR : GL_NEAREST); } }      // blocky or smooth

// ------------------------------------------------------------ lights
typedef struct { v3 at, rgb; float reach; const void *key, *own; int now; void *by; int sort; } light_t;
static light_t fixed_[2048], all[4096]; static int nfixed, nall;
static struct { light_t l; float w; int on; } slot[NL];
static int sort_;                                       // the kind of light to add next, for the page
static void light(light_t *a, int *n, int max, v3 at, v3 rgb, float k, float reach, const void *key, const void *own, int now, void *by) { if (*n < max) a[(*n)++] = (light_t){ at, V(rgb.x * k, rgb.y * k, rgb.z * k), reach, key, own, now, by, sort_ }; }
static v3 eye, fwd, side; static float ca, sa;
static int drawn_lights;
static void choose_lights(void) {                        // after the game has listed them in all[]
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
typedef struct { tex_t *t; int first, n, kind; v3 lo, hi, mid, nrm; const void *own; float glow; } draw_t;     // kind: 0 solid, 1 with holes, 2 a thing, 3 sky, 4 a thing nearly not there
static vtx_t *vx; static int nvx, mvx; static draw_t *dr; static int ndr, mdr;
static void begin(tex_t *t, int kind) { if (ndr == mdr) dr = realloc(dr, sizeof *dr * (size_t)(mdr = mdr * 2 + 256)); dr[ndr++] = (draw_t){ t, nvx, 0, kind, V(1e9f, 1e9f, 1e9f), V(-1e9f, -1e9f, -1e9f), V(0, 0, 0), V(0, 0, 0), NULL, 0 }; }
static void put(v3 p, float u, float v, v3 n, float l, float glow, float lo, float hi) {
    if (nvx == mvx) vx = realloc(vx, sizeof *vx * (size_t)(mvx = mvx * 2 + 4096));
    vx[nvx++] = (vtx_t){ { p.x, p.y, p.z }, { u, v }, { n.x, n.y, n.z }, { l, glow, p.z - lo, hi - p.z } }; draw_t *d = &dr[ndr - 1]; d->n++; d->nrm = n;
    d->lo = V(fminf(d->lo.x, p.x), fminf(d->lo.y, p.y), fminf(d->lo.z, p.z)); d->hi = V(fmaxf(d->hi.x, p.x), fmaxf(d->hi.y, p.y), fmaxf(d->hi.z, p.z));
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
    " float z = dot(v_p - u_eye, u_fwd), num = floor(clamp(v_e.x + 0.5, 0.0, 255.0) / 16.0), lev = clamp((15.0 - num) * 4.0 - min(47.0, 2560.0 / max(z, 1.0)) * 0.5, 0.0, 31.0), b = 1.0 - lev / 32.0;\n#ifdef EVENLY\n b = v_e.x / 255.0;\n#endif\n"
    "#if KIND > 1\n float full = u_mid.w;\n#else\n float full = 0.0;\n#endif\n#ifndef LIGHT\n"
    " if (u_lit < 0.5) { gl_FragColor = vec4(t.rgb * max(b, full), 1.0); return; }\n"
    " vec3 al = t.rgb * t.rgb; float lum = dot(t.rgb, vec3(0.3, 0.59, 0.11)), glow;\n"
    "#if KIND > 1\n vec3 sum = vec3(0.72, 0.72, 0.80) * b * b * u_fx.w; glow = full * (0.5 + 1.3 * lum);\n#elif defined(EVENLY)\n vec3 sum = vec3(0.0); glow = 0.0;\n#else\n"      // in an evenly lit game the room's light is smooth too, and comes with the lights at half the size
    " vec3 sum = vec3(0.72, 0.72, 0.80) * u_fx.w * b * b * (1.0 - 0.45 * exp(-max(v_e.z, 0.0) / 14.0)) * (1.0 - 0.35 * exp(-max(v_e.w, 0.0) / 14.0)); glow = v_e.y > 1.5 ? 0.55 + lum : v_e.y * smoothstep(0.45, 0.85, lum) * 1.8;\n#endif\n"
    "#elif defined(EVENLY)\n vec3 sum = vec3(0.72, 0.72, 0.80) * u_fx.w * b * b * (1.0 - 0.45 * exp(-max(v_e.z, 0.0) / 14.0)) * (1.0 - 0.35 * exp(-max(v_e.w, 0.0) / 14.0));\n#else\n vec3 sum = vec3(0.0);\n#endif\n vec3 shine = vec3(0.0);\n#if N > 0\n"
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
static const char fs_blur[] = PREC "varying vec2 v_uv; uniform sampler2D u_tex; uniform vec2 u_px; void main() { vec3 s = vec3(0.0), c; c = texture2D(u_tex, v_uv).rgb; s += c * c * 0.13460; c = texture2D(u_tex, v_uv + u_px * 1.4584).rgb; s += c * c * 0.23510; c = texture2D(u_tex, v_uv - u_px * 1.4584).rgb; s += c * c * 0.23510; c = texture2D(u_tex, v_uv + u_px * 3.4040).rgb; s += c * c * 0.13697; c = texture2D(u_tex, v_uv - u_px * 3.4040).rgb; s += c * c * 0.13697; c = texture2D(u_tex, v_uv + u_px * 5.3518).rgb; s += c * c * 0.05178; c = texture2D(u_tex, v_uv - u_px * 5.3518).rgb; s += c * c * 0.05178; c = texture2D(u_tex, v_uv + u_px * 7.0000).rgb; s += c * c * 0.00885; c = texture2D(u_tex, v_uv - u_px * 7.0000).rgb; s += c * c * 0.00885; gl_FragColor = vec4(sqrt(s), 1.0); }\n";      // fifteen wide in nine reads: most fall between two dots
static const char fs_over[] = PREC "varying vec2 v_uv; uniform sampler2D u_tex; uniform vec4 u_style; void main() { vec4 t = texture2D(u_tex, v_uv); if (t.a < 0.5) discard; gl_FragColor = vec4(mix(t.rgb, dot(t.rgb, vec3(0.3, 0.59, 0.11)) * u_style.rgb, u_style.a), 1.0); }\n";
static const char fs_last[] = PREC "varying vec2 v_uv; uniform sampler2D u_tex, u_shade; uniform vec4 u_mul, u_style; uniform float u_inv, u_lit, u_res, u_glow, u_shown; void main() { vec3 c = texture2D(u_tex, v_uv).rgb; vec2 p = v_uv * u_res, q = p - 0.5;\n"
    " if (u_lit > 0.5) { vec3 g = texture2D(u_shade, p).rgb; c = c * c * 4.0 + g * g * 4.0 * 0.55 * u_glow; c = c * (1.0 + c * 0.12) / (1.0 + c * 0.55); c *= 1.0 - dot(q, q) * 0.35; c = sqrt(c); }\n"
    " if (u_inv > 0.5) c = vec3(1.0 - min(dot(c, vec3(0.3, 0.59, 0.11)) * 1.3, 1.0)); c = mix(c, u_mul.rgb, u_mul.a) * u_shown; gl_FragColor = vec4(mix(c, dot(c, vec3(0.3, 0.59, 0.11)) * u_style.rgb, u_style.a), 1.0); }\n";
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

static int *seen, nseen, mseen; static int frame_;
static void see(int d) { if (nseen == mseen) seen = realloc(seen, sizeof *seen * (size_t)(mseen = mseen * 2 + 1024)); seen[nseen++] = d; }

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
        int nn = 0, any = 0; for (int k = 0; k < level; k++) if (dr[k].kind != 3 && !(evenly && dr[k].nrm.z != 0) && !out_of(&dr[k], l->at, l->reach)) near_[nn++] = k;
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
    static char src[9000]; snprintf(src, sizeof src, PREC "#define N %d\n#define KIND %d\n%s%s%s", n, kind % 3, kind > 2 ? "#define LIGHT\n" : "", evenly ? "#define EVENLY\n" : "", fs_main); g->p = shader(vs_main, src); glUseProgram(g->p); glUniform1i(U(g->p, "u_tex"), 0); glUniform1i(U(g->p, "u_shade"), 1); glUniform1i(U(g->p, "u_bump"), 2); glUniform1i(U(g->p, "u_light"), 3);
    g->m = U(g->p, "u_m"); g->eye = U(g->p, "u_eye"); g->fwd = U(g->p, "u_fwd"); g->lit = U(g->p, "u_lit"); g->at = U(g->p, "u_at"); g->rgb = U(g->p, "u_rgb"); g->mid = U(g->p, "u_mid"); g->fx = U(g->p, "u_fx"); g->res = U(g->p, "u_res"); g->frame = -1; return g;
}
static float mtx[16]; static int res_ = 1;               // 2: drawn at half the size each way
static void use(int mask, int kind) {                   // the program for these lights, with everything it needs
    static GLuint on; static int was; int n = 0; float at[NL][4], rgb[NL][4];
    for (int i = 0; i < NL; i++) if (mask >> i & 1) { light_t *l = &slot[i].l; float w = slot[i].w; at[n][0] = l->at.x; at[n][1] = l->at.y; at[n][2] = l->at.z; at[n][3] = l->reach; rgb[n][0] = l->rgb.x * w; rgb[n][1] = l->rgb.y * w; rgb[n][2] = l->rgb.z * w; rgb[n++][3] = (float)i; }
    prog_t *g = program(n, kind); glUseProgram(g->p);
    if (g->frame != frame_) { g->frame = frame_; glUniformMatrix4fv(g->m, 1, 0, mtx); glUniform3f(g->eye, eye.x, eye.y, eye.z); glUniform3f(g->fwd, fwd.x, fwd.y, 0); glUniform1f(g->lit, (float)lit); glUniform1f(g->res, (float)res_); glUniform4f(g->fx, (float)tune[T_SHADOWS], (float)tune[T_BUMP] / 100, (float)tune[T_SHINE] / 100, (float)tune[T_ROOM] / 100 * room_light); }
    if (n) { glUniform4fv(g->at, n, at[0]); glUniform4fv(g->rgb, n, rgb[0]); } on = g->p; was = mask;
}
static int reached(const draw_t *d) {                   // the lights that can reach it, as bits
    int m = 0, n = 0; float power[NL]; if (!lit) return 0;
    for (int i = 0; i < NL; i++) { light_t *l = &slot[i].l; if (slot[i].w <= 0) continue;
        float x = fmaxf(fmaxf(d->lo.x - l->at.x, l->at.x - d->hi.x), 0), y = fmaxf(fmaxf(d->lo.y - l->at.y, l->at.y - d->hi.y), 0), z = fmaxf(fmaxf(d->lo.z - l->at.z, l->at.z - d->hi.z), 0); if (x * x + y * y + z * z >= l->reach * l->reach) continue;
        if (!d->own) { const float *q = vx[d->first].p; if ((l->at.x - q[0]) * d->nrm.x + (l->at.y - q[1]) * d->nrm.y + (l->at.z - q[2]) * d->nrm.z <= 0) continue; }
        float e = fmaxf(l->rgb.x, fmaxf(l->rgb.y, l->rgb.z)) * slot[i].w, q = (x * x + y * y + z * z) / (l->reach * l->reach); power[i] = e * (1 - q) * (1 - q) / (1 + q * l->reach * l->reach / 5200); m |= 1 << i; n++; }
    for (int most = d->own && thing_lights < tune[T_MOST] + 1 ? thing_lights : tune[T_MOST] + 1; n > most; n--) { int b = -1; for (int i = 0; i < NL; i++) if (m >> i & 1 && (b < 0 || power[i] < power[b])) b = i; m &= ~(1 << b); }
    return m;
}

static GLuint tover;
static void style(GLuint p) { static const float c[4][4] = { { 0, 0, 0, 0 }, { 1, 1, 1, 1 }, { .25f, 1.15f, .35f, 1 }, { 1.2f, .75f, .15f, 1 } }; glUniform4fv(U(p, "u_style"), 1, c[tune[T_STYLE] & 3]); }


// ------------------------------------------------------------ the steps of a frame, in the order a game calls them
static void scene_ready(int level) {                    // level: how many of dr[] are walls and floors. The rest are things
    if (!vbo) glGenBuffers(1, &vbo); glBindBuffer(GL_ARRAY_BUFFER, vbo); glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof *vx * nvx, vx, GL_STREAM_DRAW); attribs(NULL);
    took(1);
    drawn_lights = 0; for (int i = 0; i < NL; i++) drawn_lights += slot[i].w > 0;
    if (lit && tune[T_SHADOWS]) shadows(level);
    took(2);
}
static void paint(int level, int things) {              // the things from "level" to "things" face the eye
    glEnable(GL_DEPTH_TEST); tex0(1, dshade);
    // 90 degrees wide, and pixels 1.2 times as high as wide, as on a 1993 monitor
    float n = nearest, f = 12000, sx = wide, sy = tall, A = (f + n) / (f - n), B = -2 * f * n / (f - n), e0 = -dot(side, eye), e1 = -eye.z, e2 = -dot(fwd, eye);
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
}
static void paint_sky(GLuint id) {                      // where the pieces of kind 3 are
    glDisable(GL_BLEND); glUseProgram(Pk); glUniformMatrix4fv(U(Pk, "u_m"), 1, 0, mtx); glUniform1i(U(Pk, "u_tex"), 0); glUniform1f(U(Pk, "u_turn"), atan2f(sa, ca)); glUniform1f(U(Pk, "u_lit"), (float)lit); glUniform2f(U(Pk, "u_at"), 0, (H - VH) / res_); glUniform1f(U(Pk, "u_res"), (float)res_); tex0(0, id); nix = 0; for (int i = 0; i < nseen; i++) if (dr[seen[i]].kind == 3) index_draw(&dr[seen[i]]);
    flush_index();
}
static void sprites_ready(void) { nix = 0; glBindBuffer(GL_ARRAY_BUFFER, 0); glDisable(GL_BLEND); glDisable(GL_DEPTH_TEST); glUseProgram(Pf); glUniform1i(U(Pf, "u_tex"), 0); glUniform1f(U(Pf, "u_root"), (float)lit); }
static v3 light_here(float b, const void *me) {         // what falls on the player's own hands. b: the room's light. me: no light of one's own
    v3 c = V(b, b, b);
    if (lit) { float a = (float)tune[T_ROOM] / 100 * room_light; c = V(.72f * b * b * a, .72f * b * b * a, .8f * b * b * a); for (int i = 0; i < NL; i++) { v3 d = add(add(eye, fwd, 14), slot[i].l.at, -1); float r = sqrtf(dot(d, d)), x = r / slot[i].l.reach; if (slot[i].w > 0 && x < 1 && slot[i].l.own != me) { x = (1 - x * x) * (1 - x * x) / (1 + r * r / 5200) * slot[i].w * 0.5f; c = add(c, slot[i].l.rgb, x); } } }
    return c;
}
static void sprite(tex_t *t, float x0, float y0, float x1, float y1, v3 c, int full) {     // on the picture itself, from -1 to 1, y0 the top. full: gives light
    if (full) glUniform4f(U(Pf, "u_mul"), 1 + lit * .8f, 1 + lit * .8f, 1 + lit * .8f, 1); else glUniform4f(U(Pf, "u_mul"), c.x, c.y, c.z, 1);
    tex0(0, t->id); rect(x0, y0, x1, y1, 0, 0, 1, 1);
}
static void finish(float red, float gold, int inverse, float shown_) {       // light that spills over, then the finished picture. shown_: 0 black to 1, for fades
    drop_depth(); took(4);
    // light that spills over, then the finished picture
    if (lit && tune[T_BLOOM]) { glViewport(0, 0, W / 4, H / 4); glBindFramebuffer(GL_FRAMEBUFFER, fsmall[0]); glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT); glUseProgram(Pb);      // all of it is drawn over, but a clear saves the GPU from reading the old picture back
        glUniform2f(U(Pb, "u_px"), 1.0f / W, 1.0f / H); tex0(0, tscene); rect(-1, -1, 1, 1, 0, 0, 1.0f / res_, 1.0f / res_); glUseProgram(Pl);
        for (int i = 0; i < 2; i++) { float w = 2; glBindFramebuffer(GL_FRAMEBUFFER, fsmall[1 - (i & 1)]); glClear(GL_COLOR_BUFFER_BIT); tex0(0, tsmall[i & 1]); glUniform2f(U(Pl, "u_px"), i & 1 ? 0 : w * 4 / W, i & 1 ? w * 4 / H : 0); rect(-1, -1, 1, 1, 0, 0, 1, 1); } }
    glBindFramebuffer(GL_FRAMEBUFFER, fout); glViewport(0, 0, W, H); glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT);
    glUseProgram(Pe); glUniform1i(U(Pe, "u_tex"), 0); glUniform1i(U(Pe, "u_shade"), 1); glUniform1f(U(Pe, "u_inv"), (float)inverse); glUniform1f(U(Pe, "u_lit"), (float)lit); glUniform1f(U(Pe, "u_res"), (float)res_); glUniform1f(U(Pe, "u_glow"), (float)tune[T_BLOOM] / 100); glUniform1f(U(Pe, "u_shown"), shown_); style(Pe);
    tex0(1, tsmall[0]); glUniform4f(U(Pe, "u_mul"), red > 0 ? .9f : .84f, red > 0 ? 0 : .73f, red > 0 ? 0 : .27f, red > 0 ? red : gold);
    tex0(0, tscene); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, res_ > 1 ? GL_NEAREST : GL_LINEAR); glViewport(0, H - VH, W, VH); rect(-1, -1, 1, 1, 0, (float)((H - VH) / res_) / H, 1.0f / res_, 1.0f / res_); glViewport(0, 0, W, H);
    if (lit) tex0(1, 0);
}
// The game's own flat picture on top: the status bar and messages (over), or all of it
static void overlay(const uint32_t *px, int over) {
    static uint32_t was[320 * 200]; int view = VH * 200 / H;
    if (!tover) { tover = upload(px, 320, 200, 1); nmade--; } else if (memcmp(was, px, sizeof was)) { tex0(0, tover); glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 320, 200, GL_RGBA, GL_UNSIGNED_BYTE, px); } else goto same;
    memcpy(was, px, sizeof was);
same:
    glDisable(GL_BLEND); glDisable(GL_DEPTH_TEST); glUseProgram(Po); glUniform1i(U(Po, "u_tex"), 0); style(Po); tex0(0, tover);
    int rows = 0; if (!over) rows = view; else for (int i = view * 320 - 1; i >= 0; i--) if (px[i]) { rows = i / 320 + 1; break; }
    rect(-1, -1, 1, 1 - view / 100.0f, 0, 1, 1, view / 200.0f); if (rows) rect(-1, 1 - rows / 100.0f, 1, 1, 0, rows / 200.0f, 1, 0);
}
static void blank(void) { glBindFramebuffer(GL_FRAMEBUFFER, fout); glViewport(0, 0, W, H); glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT); }

// ------------------------------------------------------------ starting, showing and saving
static int live, bench; static const char *out_ = "f", *raw_; static int both, from_, to_ = 1 << 30, step_ = 1; static double held;      // held: ms spent paused or in slow motion, which the game does not count
static void option(int c, char **v) {                   // the options that every game has
    for (int i = 1; i < c; i++) { const char *a = v[i], *n = i + 1 < c ? v[i + 1] : ""; if (!strcmp(a, "-live")) live = 1; else if (!strcmp(a, "-bench")) bench = 1; else if (!strcmp(a, "-both")) both = 1; else if (!strcmp(a, "-raw")) raw_ = n; else if (!strcmp(a, "-out")) out_ = n;
        else if (!strcmp(a, "-from")) from_ = atoi(n); else if (!strcmp(a, "-to")) to_ = atoi(n); else if (!strcmp(a, "-step")) step_ = atoi(n); else if (!strcmp(a, "-lit")) lit = atoi(n); else if (!strcmp(a, "-time")) timing = atoi(n); else if (!strcmp(a, "-web")) port_ = atoi(n); }
}
static void lit_start(const char *saved) {
    unsigned f = 0; int w, h; if (live ? !kms_open(W, H, &w, &h) : !offscreen_open(W, H, &f)) exit(1);
    if (live && (w != W || h != H)) { fprintf(stderr, "the display must be %dx%d\n", W, H); exit(1); }
    fout = f; discard = (void (*)(GLenum, GLsizei, const GLenum *))output_proc("glDiscardFramebufferEXT"); if (live) tune_start(port_, saved);
    Ps = shader(vs_shade, fs_shade); Pk = shader(vs_main, fs_sky); Pf = shader(vs_flat, fs_flat); Pb = shader(vs_flat, fs_bright); Pl = shader(vs_flat, fs_blur); Pe = shader(vs_flat, fs_last); Po = shader(vs_flat, fs_over);
    for (int k = 0; k < 2; k++) { program(0, k); for (int n = 0; n <= MOST; n++) program(n, k + 3); } for (int n = 0; n <= MOST; n++) program(n, 2);
    flight = target(W / 2, H / 2, 1, &tlight, &dlight);
    fscene = target(W, H, 1, &tscene, &dscene); fshade = target(6 * FACE, NL * FACE, 2, &tshade, &dshade); for (int k = 0; k < 2; k++) fsmall[k] = target(W / 4, H / 4, 0, &tsmall[k], NULL);
}
static void forget_lights(void) { memset(slot, 0, sizeof slot); memset(face_key, 0, sizeof face_key); frame_ = 1; for (int n = 0; n <= MOST; n++) for (int k = 0; k < 5; k++) progs[n][k].frame = -1; }      // for a new level
static void show(const char *what) {                    // the finished picture to the monitor, and to the page if it asks
    static double since, worst, before, said; static int shown, slow, calls, faces, drawn; if (!since) since = before = now(); calls += ncalls; faces += nfaces;
    if (live && tune_wants_picture()) { static unsigned char px[W * H * 4]; glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, px); tune_picture(px, W, H); }
    if (live) kms_present(1); else glFinish();
    double t = now(), d = t - before; drawn++; if (live && t - said > 1000) { tune_now(1000 * drawn / (t - said), what); said = t; drawn = 0; }
    before = t; if (d > worst) worst = d;
    slow += d > 34; took(6); shown++;
    if (shown == 175) { if (bench || live) fprintf(stderr, "%d frames, %.1f ms each (%.1f a second), worst %.0f, over 34 ms: %d. Game %.1f, scene %.1f, shadows %.1f (%.1f sides), walls and things %.1f (%.0f calls), lights %.1f, sky and weapon %.1f, last steps %.1f, wait %.1f\n", shown, (t - since) / shown, 1000 * shown / (t - since), worst, slow, spent[0] / shown, spent[1] / shown, spent[2] / shown, (double)faces / shown, spent[3] / shown, (double)calls / shown, spent[7] / shown, spent[4] / shown, spent[5] / shown, spent[6] / shown); shown = slow = calls = faces = 0; worst = 0; since = t; memset(spent, 0, sizeof spent); }
}
// Paused or in slow motion: should the same moment be drawn again, so that changes on the page still show? Call after show(), with when the moment began
static int again(double began) { static const int part[4] = { 0, 4, 2, 1 }; int k = part[tune[T_SPEED] & 3]; return live && !tune_jump && k != 1 && !(k && now() - began >= (k - 1) * step_ms); }
static void save(int fr, const uint32_t *orig) {        // orig: the game's own picture, to compare with
    static unsigned char px[W * H * 4], rgb3[W * H * 3], o3[W * H * 3]; glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, px); char path[300];
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { memcpy(rgb3 + (y * W + x) * 3, px + ((H - 1 - y) * W + x) * 4, 3); memcpy(o3 + (y * W + x) * 3, &orig[(y * 200 / H) * 320 + x / 2], 3); }
    if (raw_) { static FILE *raw; if (!raw) raw = fopen(raw_, "wb"); for (int y = 0; y < H; y++) { fwrite(o3 + y * W * 3, 1, W * 3, raw); fwrite(rgb3 + y * W * 3, 1, W * 3, raw); } fflush(raw); return; }       // side by side, 1280x480, no header
    for (int k = 0; k <= both; k++) { sprintf(path, k ? "%s_orig_%05d.ppm" : "%s_%05d.ppm", out_, fr); FILE *o = fopen(path, "wb"); if (!o) { perror(path); exit(1); } fprintf(o, "P6 %d %d 255\n", W, H); fwrite(k ? o3 : rgb3, 1, sizeof rgb3, o); fclose(o); }
    if (glGetError()) fprintf(stderr, "GL error in frame %d\n", fr);
}
