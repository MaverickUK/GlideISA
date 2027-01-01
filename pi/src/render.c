#include "render.h"
#include <GLES2/gl2.h>
#include <GLES2/gl2ext.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "glide_stream.h"
#include "lab.h"
#include "night.h"
#include "torch.h"
#include "output.h"
#include "post.h"

render_stats_t rstats;
lab_t lab = { .show = SHOW_AS_SET };

// ---------------------------------------------------------------- state
#define BATCH_MAX 30000
#define MAX_SIZE  1024

static int scr_w, scr_h, out_w, out_h;
static GLuint out_fbo, fbo[2], fb_tex[2], fb_depth, white_tex, fog_tex, lfb_tex;
static GLuint depth_tex;                       // the depth as a texture, for ao, depth of field and cel shading
static int back;                               // fbo[back] is being drawn
// The player's settings (GS_LOOK). A picture may be drawn larger, or four times side by side, each a little shifted.
uint32_t render_default_look;
static uint32_t look, made_look = ~0u; static int samples;     // samples: 0, or how: see output_samples()
static GLuint ms_fbo[2], ms_col[2];            // samples == 2: drawn here, then copied to fbo[]
static int views = 1, view;
static float big = 1;                          // drawn pixels for each of the game's, across and down: 1, 2, or what GS_LOOK_SIZE makes it, such as 1.25
static int pw, ph;                             // a view, in drawn pixels
static int at(int v) { return (int)lrintf((float)v * big); }     // where the game's pixel v begins
static int copy_span(int from, int n, int to, int all) { int s = at(to + n) - at(to); return at(from) + s > all ? all - at(from) : s; }     // as many as fill the place it goes to
#define BUF_W (views > 1 ? scr_w * 2 : pw)     // all views together
#define BUF_H (views > 1 ? scr_h * 2 : ph)
#define ANY_SIZE (GS_LOOK_PUT(1, GS_LOOK_DOUBLE) | GS_LOOK_PUT(3, GS_LOOK_SIZE))
#define LOOK(field) GS_LOOK_GET_(look, field)
static bool to_front, front_drawn;             // GS_TARGET
static present_fn present_cb;
static float gamma_ = 1.0f;
static uint32_t reg[GS_REGS];
static bool session;                           // a valid HELLO has arrived
static uint32_t gl_age;                        // counts new GL contexts
static vert_t batch[BATCH_MAX];
static int nbatch;
static GLenum batch_mode = GL_TRIANGLES;

#define R(r, shift, bits) ((reg[r] >> (shift)) & ((1u << (bits)) - 1u))
static inline int s16(uint32_t v) { return (int16_t)(v & 0xffff); }
static inline float f32(uint32_t v) { float f; memcpy(&f, &v, 4); return f; }
static inline float clampf(float v, float a, float b) { return v >= a ? (v <= b ? v : b) : a; } // NaN gives a

// ---------------------------------------------------------------- shaders
typedef struct {
    bool used, unit1; uint32_t key[5];
    GLuint prog; GLint u_night, u_torch, u_shade, u_size, u_shift, u_const, u_fog, u_key, u_aref, u_bias, u_bias1, u_texel;
    uint32_t torch_age; bool set; float now[22];                    // what the uniforms were last set to
} shader_t;
#define SHADERS 256
static shader_t shaders[SHADERS];
static GLuint blit_prog; static GLint blit_gamma;
enum { A_POS, A_COL, A_TEX, A_TEX1 };

static const char vs_main[] =
    "attribute vec3 a_pos; attribute vec4 a_col; attribute vec3 a_tex; attribute vec3 a_tex1;\n"
    "uniform vec2 u_size, u_shift; varying vec4 v_col; varying highp vec3 v_tex; varying highp vec3 v_tex1;\n"
    // Row 0 of the frame buffer is the top line. w stays 1, so everything is interpolated
    // linearly on screen and the shader divides by 1/w, which is how the Voodoo works.
    "void main() { gl_Position = vec4(a_pos.xy * u_size + u_shift, a_pos.z * 2.0 - 1.0, 1.0); v_col = a_col; v_tex = a_tex; v_tex1 = a_tex1; }\n";
static const char vs_blit[] =
    "attribute vec3 a_pos; attribute vec3 a_tex; varying highp vec2 v_uv;\n"
    "void main() { gl_Position = vec4(a_pos, 1.0); v_uv = a_tex.xy; }\n";
static const char fs_blit[] =
    "precision highp float; varying highp vec2 v_uv; uniform sampler2D u_tex; uniform vec3 u_gamma;\n"
    "void main() { vec4 c = texture2D(u_tex, v_uv); if (c.a < u_gamma.y) discard; gl_FragColor = vec4(pow(c.rgb, vec3(u_gamma.x)), u_gamma.z); }\n";

static bool night_on(void);
static bool torch_on(void);
static bool shade_on(void);
static torch_t torch_was;                      // what the shapes that are waiting are lit with
static float night_kind;                       // see night_shape()
// How fast a value changes from pixel to pixel (dFdx, fwidth). Mesa's driver for the Pi's GPU has it only in desktop OpenGL's own language,
// so there the same shaders are compiled as that. DERIV tells them that it is there.
static const char *dialect(void) {
    static uint32_t made; static const char *d;
    if (d && made == gl_age) return d;
    const char *ext = (const char *)glGetString(GL_EXTENSIONS); made = gl_age;
    if (strstr(ext, "GL_OES_standard_derivatives")) return d = "#version 100\n#extension GL_OES_standard_derivatives : enable\n#define DERIV\n";
    if (output_desktop()) return d = "#version 120\n#define precision\n#define highp\n#define DERIV\n";
    return d = "#version 100\n";
}
static GLuint compile(GLenum type, const char *src) {
    GLuint s = glCreateShader(type); GLint ok;
    const char *all[2] = { dialect(), src };
    glShaderSource(s, 2, all, NULL); glCompileShader(s); glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) { char log[1024]; glGetShaderInfoLog(s, sizeof log, NULL, log); fprintf(stderr, "shader: %s\n%s\n", log, src); }
    return s;
}
static GLuint link_prog(const char *vs, const char *fs) {
    GLuint p = glCreateProgram(), v = compile(GL_VERTEX_SHADER, vs), f = compile(GL_FRAGMENT_SHADER, fs); GLint ok;
    glAttachShader(p, v); glAttachShader(p, f);
    glBindAttribLocation(p, A_POS, "a_pos"); glBindAttribLocation(p, A_COL, "a_col"); glBindAttribLocation(p, A_TEX, "a_tex"); glBindAttribLocation(p, A_TEX1, "a_tex1");
    glLinkProgram(p); glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) { char log[1024]; glGetProgramInfoLog(p, sizeof log, NULL, log); fprintf(stderr, "link: %s\n", log); }
    glDeleteShader(v); glDeleteShader(f);
    return p;
}
unsigned post_program(const char *vs, const char *fs) { return link_prog(vs, fs); }

// One Glide combine unit: function(factor, other, local), clamped, then optionally inverted.
static void combine(char *out, size_t n, const char *type, uint32_t func, uint32_t factor, bool invert,
                    const char *local, const char *local_a, const char *other, const char *other_a,
                    const char *tex_a, const char *tex_rgb) {
    char f[160], body[640];
    const char *base = "0.0";
    switch (factor & 7) {
    case 1: base = local; break;
    case 2: base = other_a; break;
    case 3: base = local_a; break;
    case 4: base = tex_a; break;
    case 5: base = tex_rgb; break;
    }
    snprintf(f, sizeof f, factor & 8 ? "%s(1.0) - %s(%s)" : "%.0s%s(%s)", type, type, base);
    const char *add = "0.0", *mul = NULL;
    char diff[160];
    snprintf(diff, sizeof diff, "(%s(%s) - %s(%s))", type, other, type, local);
    char neg[160];
    snprintf(neg, sizeof neg, "(-%s(%s))", type, local);
    switch (func) {
    case 0x1: add = local; break;
    case 0x2: add = local_a; break;
    case 0x3: mul = other; break;
    case 0x4: mul = other; add = local; break;
    case 0x5: mul = other; add = local_a; break;
    case 0x6: mul = diff; break;
    case 0x7: mul = diff; add = local; break;
    case 0x8: mul = diff; add = local_a; break;
    case 0x9: mul = neg; add = local; break;
    case 0x10: mul = neg; add = local_a; break;
    }
    if (mul) snprintf(body, sizeof body, "clamp((%s) * %s(%s) + %s(%s), 0.0, 1.0)", f, type, mul, type, add);
    else snprintf(body, sizeof body, "%s(%s)", type, add);
    snprintf(out, n, invert ? "%s(1.0) - %s" : "%.0s%s", type, body);
}

// Does unit 0's combine look at "other", which is what unit 1 gives it?
static bool uses_other(uint32_t func, uint32_t factor) { return (func >= 3 && func <= 8) || (func >= 3 && (factor & 7) == 2); }
static bool unit1_on(void) { return uses_other(R(GS_R_TEXCOMBINE, 0, 5), R(GS_R_TEXCOMBINE, 8, 4)) || uses_other(R(GS_R_TEXCOMBINE, 16, 5), R(GS_R_TEXCOMBINE, 24, 4)); }

// Fences and leaves: parts of a texture left out by the alpha test. With 4 samples their edges can be smooth too.
static bool cutout(void) { uint32_t t = R(GS_R_ALPHATEST, 0, 3); return samples && (t == 4 || t == 6) && (reg[GS_R_BLEND] & 0xffff) == 0x0404 && R(GS_R_ALPHATEST, 8, 8) > 0; }
// With two textures, one is the wall and the other its light map. Light maps have no mipmaps. Which unit has the wall?
static int wall_unit(void) { return unit1_on() && !R(GS_R_TEXMODE, 4, 2) && R(GS_R_TEXMODE1, 4, 2); }
static shader_t *get_shader(void) {
    uint32_t atest = R(GS_R_ALPHATEST, 0, 3), key[5] = {
        reg[GS_R_COLORCOMBINE] & 0x1fffff, reg[GS_R_ALPHACOMBINE] & 0x1fffff, reg[GS_R_TEXCOMBINE] & 0x1fffffff,
        atest | (reg[GS_R_FOGMODE] & 0x3ff) << 4 | R(GS_R_CHROMA, 24, 1) << 16 | (uint32_t)cutout() << 17 | (uint32_t)lab.bump << 18 | (uint32_t)lab.detail << 20 | (uint32_t)(wall_unit() && (lab.bump || lab.detail)) << 22 | (uint32_t)night_on() << 23 | (uint32_t)torch_on() << 24 | (uint32_t)shade_on() << 25 | (uint32_t)(torch_on() && torch_flash()) << 26, unit1_on() ? 0x80000000u | (reg[GS_R_TEXCOMBINE1] & 0x1fffffff) : 0 };
    uint32_t h = (key[0] * 31 + key[1]) * 31 + key[2] * 17 + key[3] + key[4] * 101; h ^= h >> 13;
    shader_t *sh = NULL;
    for (int i = 0; i < SHADERS; i++) {
        shader_t *c = &shaders[(h + i) % SHADERS];
        if (!c->used) { sh = c; break; }
        if (!memcmp(c->key, key, sizeof key)) return c;
    }
    if (!sh) {                                 // never expected: start again
        for (int i = 0; i < SHADERS; i++) glDeleteProgram(shaders[i].prog);
        memset(shaders, 0, sizeof shaders);
        sh = &shaders[h % SHADERS];
    }
    static const char *loc3[4] = { "v_col.rgb", "u_const.rgb", "v_col.rgb", "u_const.rgb" };
    static const char *oth3[4] = { "v_col.rgb", "tc.rgb", "u_const.rgb", "u_const.rgb" };
    static const char *loc1[4] = { "v_col.a", "u_const.a", "gl_FragCoord.z", "u_const.a" };
    static const char *oth1[4] = { "v_col.a", "tc.a", "u_const.a", "u_const.a" };
    uint32_t cc = key[0], ac = key[1], tcb = key[2];
    const char *la = loc1[ac >> 12 & 3], *oa = oth1[ac >> 16 & 3], *other = oth3[cc >> 16 & 3];
    char trgb[900], ta[900], crgb[900], ca[900], urgb[900], ua[900], src[12000];
    uint32_t tc1 = key[4]; bool two = tc1 != 0;
    combine(urgb, sizeof urgb, "vec3", tc1 & 0x1f, tc1 >> 8 & 15, tc1 >> 12 & 1, "texel1.rgb", "texel1.a", "0.0", "0.0", "0.0", "0.0");
    combine(ua, sizeof ua, "float", tc1 >> 16 & 0x1f, tc1 >> 24 & 15, tc1 >> 28 & 1, "texel1.a", "texel1.a", "0.0", "0.0", "0.0", "0.0");
    const char *o3 = two ? "t1.rgb" : "0.0", *o1 = two ? "t1.a" : "0.0";
    combine(trgb, sizeof trgb, "vec3", tcb & 0x1f, tcb >> 8 & 15, tcb >> 12 & 1, "texel.rgb", "texel.a", o3, o1, "0.0", "0.0");
    combine(ta, sizeof ta, "float", tcb >> 16 & 0x1f, tcb >> 24 & 15, tcb >> 28 & 1, "texel.a", "texel.a", o1, o1, "0.0", "0.0");
    combine(crgb, sizeof crgb, "vec3", cc & 0x1f, cc >> 8 & 15, cc >> 20 & 1, loc3[cc >> 12 & 3], la, other, oa, "tc.a", "tc.rgb");
    combine(ca, sizeof ca, "float", ac & 0x1f, ac >> 8 & 15, ac >> 20 & 1, la, la, oa, oa, "tc.a", "tc.a");
    bool chroma = key[3] >> 16 & 1;
    bool tex = strstr(crgb, "tc.") || strstr(ca, "tc.") || (chroma && strstr(other, "tc."));
    uint32_t fog = key[3] >> 4 & 0x3ff;
    // Only then in the source: every other shader stays letter for letter as it was, and in the driver's store of finished ones
    int n = key[3] >> 23 & 1 ? snprintf(src, sizeof src, "uniform highp float u_night;\n") : key[3] >> 24 & 1 ? snprintf(src, sizeof src, "%s%s%s", TORCH_HEAD, key[3] >> 25 & 1 ? TORCH_SHADE_HEAD : "", (key[3] >> 25 & 3) == 3 ? TORCH_SHOT_HEAD : "") : 0;
    n += snprintf(src + n, sizeof src - n,
        "precision highp float; varying vec4 v_col; varying highp vec3 v_tex; varying highp vec3 v_tex1;\n"
        "%s"
        "uniform sampler2D u_tex, u_tex1, u_fogtab; uniform vec4 u_const; uniform vec3 u_fog, u_key; uniform float u_aref, u_bias, u_bias1; uniform vec4 u_texel;\n"
        "void main() {\n", wall_unit() ? "#define WT u_tex1\n#define LT u_tex\n#define WV texel1\n#define LV texel\n#define WU v_tex1\n#define LU v_tex\n#define WB u_bias1\n" : "#define WT u_tex\n#define LT u_tex1\n#define WV texel\n#define LV texel1\n#define WU v_tex\n#define LU v_tex1\n#define WB u_bias\n");
    two = two && tex; sh->unit1 = two;
    if (two) n += snprintf(src + n, sizeof src - n,
        " vec4 texel1 = texture2D(u_tex1, v_tex1.xy / v_tex.z, u_bias1);\n vec4 t1 = vec4(%s, %s);\n", urgb, ua);
    if (tex) n += snprintf(src + n, sizeof src - n,
        " vec4 texel = texture2D(u_tex, v_tex.xy / v_tex.z, u_bias);\n vec4 tc = vec4(%s, %s);\n", trgb, ta);
    if (chroma) n += snprintf(src + n, sizeof src - n, " vec3 kd = abs(%s - u_key); if (max(kd.r, max(kd.g, kd.b)) < 0.002) discard;\n", other);
    n += snprintf(src + n, sizeof src - n, " vec4 c = vec4(%s, %s);\n", crgb, ca);
    // Detail textures, as in Unreal: close up, where a pixel of the texture covers many on the screen, a finer grain fades in. It is the
    // texture itself, 5 and 17 times smaller. The smallest mipmap is its mean colour, so nothing gets lighter or darker.
    // Bumps and detail textures together, in one smaller piece: the two below, one after the other, need more registers than the Pi's GPU has,
    // and then the walls are not drawn at all. Green stands for the brightness, and there is one layer of grain.
    static const char *bumpy[4] = { "0.0", "4.0", "8.0", "14.0" }, *grainy[4] = { "0.0", "0.35", "0.55", "0.8" };
    bool walls = two && strstr(crgb, "tc."), bumps = walls && key[3] >> 18 & 3, grain = walls && key[3] >> 20 & 3;
    if (bumps && grain) n += snprintf(src + n, sizeof src - n,
        "#ifdef DERIV\n {\n  vec2 uv = WU.xy / v_tex.z, uv1 = LU.xy / v_tex.z;\n"
        "  vec2 dl = (vec2(texture2D(LT, uv1 + vec2(u_texel.z, 0.0)).g, texture2D(LT, uv1 + vec2(0.0, u_texel.w)).g) - LV.g) / max(LV.g, 0.06);\n"
        "  vec2 vx = dFdx(uv1), vy = dFdy(uv1); vec2 s = vec2(vy.y * dl.x - vy.x * dl.y, vx.x * dl.y - vx.y * dl.x) * sign(vx.x * vy.y - vx.y * vy.x);\n"
        "  vx = dFdx(uv); vy = dFdy(uv); s = vx * s.x + vy * s.y; s *= min(length(dl) * 16.0, 1.0) / max(length(s / u_texel.xy), 1e-9);\n"
        "  float near = clamp(1.6 - 3.0 * length(vx / u_texel.xy), 0.0, 1.0);\n"
        "  float far = clamp(1.6 - 0.8 * length(vx / u_texel.xy), 0.0, 1.0), d = (WV.g - texture2D(WT, uv + s, WB).g) * far * %s + (texture2D(WT, uv * 5.3, WB).g / max(texture2D(WT, uv, 9.0).g, 0.03) - 1.0) * near * %s;\n"
        "  c.rgb *= clamp(1.0 + d, 0.3, 1.7);\n }\n#endif\n", bumpy[key[3] >> 18 & 3], grainy[key[3] >> 20 & 3]);
    else if (grain) n += snprintf(src + n, sizeof src - n,
        "#ifdef DERIV\n {\n  vec2 uv = WU.xy / v_tex.z; vec2 f = fwidth(uv) / u_texel.xy; float near = clamp(1.6 - 3.0 * max(f.x, f.y), 0.0, 1.0), nearer = clamp(1.6 - 9.0 * max(f.x, f.y), 0.0, 1.0);\n"
        "  if (near > 0.0) { const vec3 Y = vec3(0.3, 0.59, 0.11); float mean = max(dot(texture2D(WT, uv, 9.0).rgb, Y), 0.03);\n"
        "   float d = (dot(texture2D(WT, uv * 5.3 + 0.37, WB).rgb, Y) / mean - 1.0) * near + (dot(texture2D(WT, uv * 17.0 + 0.71, WB).rgb, Y) / mean - 1.0) * nearer * 0.7;\n"
        "   c.rgb *= clamp(1.0 + d * %s, 0.4, 1.7); }\n }\n#endif\n", grainy[key[3] >> 20 & 3]);
    // Bumps. The texture's brightness stands for its height, and the light map tells where the light comes from: it gets brighter towards it.
    // One more look at the wall, a texel towards the light: where it is lower there, the surface faces the light. Kept this small on purpose:
    // the Pi's GPU has few registers, and a version with a normal, a view direction and a shine did not fit in them.
    if (bumps && !grain) n += snprintf(src + n, sizeof src - n,
        "#ifdef DERIV\n {\n"
        "  const vec3 Y = vec3(0.3, 0.59, 0.11); vec2 uv = WU.xy / v_tex.z, uv1 = LU.xy / v_tex.z; float l = dot(LV.rgb, Y);\n"
        "  vec2 dl = vec2(dot(texture2D(LT, uv1 + vec2(u_texel.z, 0.0)).rgb, Y), dot(texture2D(LT, uv1 + vec2(0.0, u_texel.w)).rgb, Y)) - l;\n"
        "  float some = min(length(dl) * 16.0 / max(l, 0.06), 1.0); dl /= u_texel.zw;\n"
        // From the light map's directions to the wall texture's, by way of the screen's
        "  vec2 vx = dFdx(uv1), vy = dFdy(uv1); vec2 s = vec2(vy.y * dl.x - vy.x * dl.y, vx.x * dl.y - vx.y * dl.x) * sign(vx.x * vy.y - vx.y * vy.x);\n"
        "  vx = dFdx(uv) / u_texel.xy; vy = dFdy(uv) / u_texel.xy; some *= clamp(1.6 - 0.8 * max(length(vx), length(vy)), 0.0, 1.0);      // far away the grain is finer than a pixel, and would only be noise\n"
        "  vec2 to = vx * s.x + vy * s.y; to *= u_texel.xy / max(length(to), 1e-9);\n"
        "  c.rgb *= clamp(1.0 + (dot(WV.rgb, Y) - dot(texture2D(WT, uv + to, WB).rgb, Y)) * some * %s, 0.3, 1.7);\n }\n#endif\n", bumpy[key[3] >> 18 & 3]);
    if (key[3] >> 24 & 1) {
        n += snprintf(src + n, sizeof src - n, "%s", TORCH_LIGHT);
        if (key[3] >> 25 & 1) n += snprintf(src + n, sizeof src - n, "%s", TORCH_SHADE);
        if (tex && key[3] >> 18 & 3) n += snprintf(src + n, sizeof src - n, TORCH_BUMP, bumpy[key[3] >> 18 & 3]);
        n += snprintf(src + n, sizeof src - n, TORCH_ADD, tex ? "tc.rgb" : "c.rgb");
        if (key[3] >> 26 & 1) { n += snprintf(src + n, sizeof src - n, "%s%s", TORCH_FLASH, key[3] >> 25 & 1 ? TORCH_SHOT : ""); n += snprintf(src + n, sizeof src - n, TORCH_FLASH_ADD, tex ? "tc.rgb" : "v_col.rgb"); }
    }
    static const char *cmp[8] = { "false", "<", "==", "<=", ">", "!=", ">=", "true" };
    if (atest == 0) n += snprintf(src + n, sizeof src - n, " discard;\n");
    else if (key[3] >> 17 & 1) n += snprintf(src + n, sizeof src - n,
        "#ifdef DERIV\n float soft = fwidth(c.a) * 255.0;\n#else\n float soft = 0.0;\n#endif\n"
        " c.a = soft < 1.0 ? (floor(c.a * 255.0 + 0.5) %s u_aref ? 1.0 : 0.0) : clamp((c.a * 255.0 - u_aref) / soft + 0.5, 0.0, 1.0); if (c.a < 0.125) discard;\n", cmp[atest]);
    else if (atest != 7) n += snprintf(src + n, sizeof src - n, " if (!(floor(c.a * 255.0 + 0.5) %s u_aref)) discard;\n", cmp[atest]);
    if (key[3] >> 23 & 1) n += snprintf(src + n, sizeof src - n, "%s", NIGHT_GLSL);
    if (fog & 0xff) {
        if ((fog & 0xff) == 1) n += snprintf(src + n, sizeof src - n, " float f = v_col.a;\n");
        else if ((fog & 0xff) == 3) n += snprintf(src + n, sizeof src - n, " float f = gl_FragCoord.z;\n");
        // Table entry i stands for w = 2^(3 + i/4) / (8 - i%4), as guFogTableIndexToW has it.
        else n += snprintf(src + n, sizeof src - n,
            " float w = clamp(1.0 / v_tex1.z, 1.0, 65535.0), e = floor(log2(w) + 0.00001);\n"
            " float f = texture2D(u_fogtab, vec2((4.0 * e + 8.0 - 8.0 * exp2(e) / w + 0.5) / 64.0, 0.5)).a;\n");
        n += snprintf(src + n, sizeof src - n, " c.rgb = %s%s;\n", fog & 0x100 ? "vec3(0.0)" : "c.rgb * (1.0 - f)",
                      fog & 0x200 ? "" : " + u_fog * f");
    }
    snprintf(src + n, sizeof src - n, " gl_FragColor = c;\n}\n");
    memcpy(sh->key, key, sizeof key);
    sh->used = true;
    sh->prog = link_prog(vs_main, src);
    rstats.shaders++;
    glUseProgram(sh->prog);
    glUniform1i(glGetUniformLocation(sh->prog, "u_tex"), 0);
    glUniform1i(glGetUniformLocation(sh->prog, "u_fogtab"), 1);
    glUniform1i(glGetUniformLocation(sh->prog, "u_tex1"), 2);
    sh->u_night = glGetUniformLocation(sh->prog, "u_night");
    glUniform1i(glGetUniformLocation(sh->prog, "u_shade"), 3); glUniform1i(glGetUniformLocation(sh->prog, "u_shot"), 4);
    sh->u_torch = glGetUniformLocation(sh->prog, "u_torch"); sh->torch_age = torch_now.age - 1;
    sh->u_texel = glGetUniformLocation(sh->prog, "u_texel");
    sh->u_bias1 = glGetUniformLocation(sh->prog, "u_bias1");
    sh->u_size = glGetUniformLocation(sh->prog, "u_size"); sh->u_shift = glGetUniformLocation(sh->prog, "u_shift"); sh->u_const = glGetUniformLocation(sh->prog, "u_const");
    sh->u_fog = glGetUniformLocation(sh->prog, "u_fog"); sh->u_key = glGetUniformLocation(sh->prog, "u_key");
    sh->u_aref = glGetUniformLocation(sh->prog, "u_aref"); sh->u_bias = glGetUniformLocation(sh->prog, "u_bias");
    return sh;
}

// A game changes one thing, often the texture, between hundreds of small batches, and on a Pi every GL call costs. While nothing but draw_batch()
// has touched GL, it only passes on what changed. Whatever else does must say so: known.all = false.
static struct { bool all; GLuint prog; uint32_t misc, depth, blend, clip[2], tex[2][3], mem, table; } known;

// ---------------------------------------------------------------- textures
// Glide programs manage texture memory by address, so the card's memory is kept as raw bytes
// and turned into GL textures when they are first drawn with.
#define PAGE 1024u
#define TEXTURES 1024
#define TEX_BUDGET (lab.enlarge || lab.pack ? 128u << 20 : 48u << 20)
typedef struct { bool used; uint32_t addr, fmt, pal, checked, last, bytes; uint64_t stamp; GLuint id; bool mips; uint32_t mode; int uploads, times; uint64_t want; uint32_t sheet, since; uint16_t sx, sy, wrap; } tex_t;     // want: the larger one that is being made. sheet, sx, sy, wrap: see below. since: the frame it was last uploaded in
static uint8_t texmem[GS_TEXMEM_TOTAL];
static uint32_t page_stamp[GS_TEXMEM_TOTAL / PAGE], mem_stamp = 1, table_stamp = 1, frame_no;
static tex_t texs[TEXTURES];
static uint8_t shades_of[TEXTURES];             // how many palettes a texture has had: larger() leaves those with many alone
static uint32_t tex_bytes, palettes[2][256], nccs[2][12], kept_pals[GS_PALETTES][256];
static uint32_t pal_id[2] = { 1, 1 }, ncc_id[2] = { 1, 1 };      // made from the contents, so a palette that comes back is known
static const uint32_t *palette = palettes[0], *ncc = nccs[0];   // those of the unit being bound

static uint32_t content_id(const uint32_t *p, int n) {
    uint64_t h = 1469598103934665603u;
    for (int i = 0; i < n; i++) h = (h ^ p[i]) * 1099511628211u;
    return (uint32_t)(h ^ h >> 32) | 1;
}
static void flush(void); static void flush_texture(void);
static void set_palette(int unit, const uint32_t *p) {
    if (!memcmp(palettes[unit], p, sizeof palettes[0])) return;
    flush_texture(); memcpy(palettes[unit], p, sizeof palettes[0]); pal_id[unit] = content_id(p, 256); table_stamp++;
}
static void tex_dims(uint32_t fmt, uint32_t lod, int *w, int *h) {
    int size = 256 >> lod, aspect = fmt >> 16 & 7;
    *w = *h = size;
    if (aspect < 3) *h = size >> (3 - aspect);
    if (aspect > 3) *w = size >> (aspect - 3);
    if (*w < 1) *w = 1;
    if (*h < 1) *h = 1;
}

static uint32_t rgba(int r, int g, int b, int a) { return (uint32_t)r | (uint32_t)g << 8 | (uint32_t)b << 16 | (uint32_t)a << 24; }
static int clamp8(int v) { return v < 0 ? 0 : v > 255 ? 255 : v; }
static int s9(uint32_t v) { v &= 0x1ff; return v & 0x100 ? (int)v - 512 : (int)v; }
static uint32_t rgb332(int v) { int r = v >> 5, g = v >> 2 & 7, b = v & 3; return rgba(r << 5 | r << 2 | r >> 1, g << 5 | g << 2 | g >> 1, b * 0x55, 255); }
static uint32_t yiq(int v) {
    int y = ncc[v >> 6 & 3] >> (8 * (v >> 4 & 3)) & 0xff;
    uint32_t i = ncc[4 + (v >> 2 & 3)], q = ncc[8 + (v & 3)];
    return rgba(clamp8(y + s9(i >> 18) + s9(q >> 18)), clamp8(y + s9(i >> 9) + s9(q >> 9)), clamp8(y + s9(i) + s9(q)), 255);
}
static uint32_t pal(int v) { uint32_t p = palette[v]; return rgba(p >> 16 & 255, p >> 8 & 255, p & 255, 255); }
static uint32_t with_a(uint32_t c, int a) { return (c & 0xffffff) | (uint32_t)a << 24; }

static uint32_t texel8(int fmt, int v) {
    switch (fmt) {
    case 0x0: return rgb332(v);
    case 0x1: return yiq(v);
    case 0x2: return rgba(v, v, v, v);
    case 0x3: return rgba(v, v, v, 255);
    case 0x4: { int i = (v & 15) * 17; return rgba(i, i, i, (v >> 4) * 17); }
    case 0x5: return pal(v);
    }
    return 0xffff00ff;
}
static uint32_t texel16(int fmt, int v) {
    int hi = v >> 8, lo = v & 255;
    switch (fmt) {
    case 0x8: return with_a(rgb332(lo), hi);
    case 0x9: return with_a(yiq(lo), hi);
    case 0xa: { int r = v >> 11, g = v >> 5 & 63, b = v & 31; return rgba(r << 3 | r >> 2, g << 2 | g >> 4, b << 3 | b >> 2, 255); }
    case 0xb: { int r = v >> 10 & 31, g = v >> 5 & 31, b = v & 31; return rgba(r << 3 | r >> 2, g << 3 | g >> 2, b << 3 | b >> 2, v >> 15 ? 255 : 0); }
    case 0xc: return rgba((v >> 8 & 15) * 17, (v >> 4 & 15) * 17, (v & 15) * 17, (v >> 12) * 17);
    case 0xd: return rgba(lo, lo, lo, hi);
    case 0xe: return with_a(pal(lo), hi);
    }
    return 0xffff00ff;
}

static uint32_t tex_size(uint32_t fmt, uint32_t small, uint32_t large) {
    uint32_t n = 0; int w, h;
    for (uint32_t l = large; l <= small; l++) { tex_dims(fmt, l, &w, &h); n += ((uint32_t)(w * h) * ((fmt & 8) ? 2 : 1) + 3) & ~3u; }
    return n;
}

static void tex_free(tex_t *t) { known.tex[0][1] = known.tex[1][1] = ~0u; glDeleteTextures(1, &t->id); tex_bytes -= t->bytes; memset(t, 0, sizeof *t); }

static void halve(const uint32_t *in, int pw, int ph, uint32_t *out, int w, int h) {
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        int x0 = x * pw / w, y0 = y * ph / h, x1 = pw > w ? x0 + 1 : x0, y1 = ph > h ? y0 + 1 : y0;
        uint32_t a = in[y0 * pw + x0], b = in[y0 * pw + x1], c = in[y1 * pw + x0], d = in[y1 * pw + x1], o = 0;
        for (int s = 0; s < 32; s += 8) o |= (((a >> s & 255) + (b >> s & 255) + (c >> s & 255) + (d >> s & 255) + 2) >> 2) << s;
        out[y * w + x] = o;
    }
}
// The same texture, larger: from a pack, or made here. Uploads the levels above the game's own and says how many. Not for light maps
// (they have no mipmaps) or anything that changes as the game goes on.
static int larger(tex_t *t, const uint32_t *px, int w, int h, uint32_t *bytes) {
    if ((!lab.enlarge && !lab.pack && !lab.dump) || (t->fmt >> 8 & 15) <= (t->fmt >> 12 & 15) || t->uploads > 2 || w * h < 64) return 0;
    char path[400]; uint64_t id = picture_id(px, w, h); int bw = 0, bh = 0; uint32_t *big_ = NULL;
    if (lab.dump) { snprintf(path, sizeof path, "%s/%016llx.pam", lab.dump, (unsigned long long)id); pam_save(path, px, w, h); }
    if (lab.pack) { snprintf(path, sizeof path, "%s/%016llx.pam", lab.pack, (unsigned long long)id); big_ = pam_load(path, &bw, &bh); if (big_ && (bw % w || bw / w != bh / h || bh % h || (bw / w & (bw / w - 1)))) { free(big_); big_ = NULL; } }
    if (!big_ && lab.enlarge && w <= 256 && h <= 256) { bw = w * lab.enlarge; bh = h * lab.enlarge;
        if (lab.now) { big_ = malloc((size_t)(bw * bh) * 4); enlarge(px, w, h, lab.enlarge, true, true, big_); }
        else if (!(big_ = enlarge_later(id, px, w, h, lab.enlarge))) t->want = id; }
    if (!big_) return 0;
    int level = 0;
    for (; bw > w; level++) {
        glTexImage2D(GL_TEXTURE_2D, level, GL_RGBA, bw, bh, 0, GL_RGBA, GL_UNSIGNED_BYTE, big_); *bytes += (uint32_t)(bw * bh * 4);
        halve(big_, bw, bh, big_, bw / 2, bh / 2); bw /= 2; bh /= 2;
    }
    free(big_); return level;
}
// 16-bit pixels as a table for each half: every bit of the result hangs on one half only, so the two go together with an exclusive or.
static const uint32_t (*halves(int f))[256] {
    static uint32_t tab[16][2][256]; static bool made[16];
    if (f == 9 || f == 14) return NULL;        // these also hang on a palette or an NCC table
    if (!made[f]) { made[f] = true; for (int i = 0; i < 256; i++) { tab[f][0][i] = texel16(f, i); tab[f][1][i] = texel16(f, i << 8) ^ texel16(f, 0); } }
    return (const uint32_t (*)[256])tab[f];
}
// One level of a texture, at p, as GL has it.
static void tex_pixels(int f, const uint8_t *p, int w, int h, uint32_t *img) {
    int n = w * h;
    if (f < 8) { uint32_t lut[256]; for (int i = 0; i < 256; i++) lut[i] = texel8(f, i); for (int i = 0; i < n; i++) img[i] = lut[p[i]]; }
    else for (int i = 0; i < n; i++) img[i] = texel16(f, p[2 * i] | p[2 * i + 1] << 8);
}
static void tex_upload(tex_t *t, uint32_t small, uint32_t large, bool mips) {
    static uint32_t img[256 * 256]; t->sheet = 0; t->since = frame_no;
    int f = t->fmt & 15, w, h, level = 0;
    uint32_t addr = t->addr, total = 0, lut[256];
    if (f < 8) for (int i = 0; i < 256; i++) lut[i] = texel8(f, i);
    const uint32_t (*half)[256] = f < 8 ? NULL : halves(f);
    tex_dims(t->fmt, large, &w, &h);
    if ((f == 9 || f == 14) && w * h >= 256) {     // and those with a palette or an NCC table, as Blood's: made for this one texture
        static uint32_t own[2][256]; for (int i = 0; i < 256; i++) { own[0][i] = texel16(f, i); own[1][i] = texel16(f, i << 8) ^ own[0][0]; }
        half = (const uint32_t (*)[256])own;
    }
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    for (uint32_t l = large; ; l++, level++) {
        tex_dims(t->fmt, l, &w, &h);
        int n = w * h;
        if (l <= small) {
            const uint8_t *p = texmem + addr;
            if (f < 8) for (int i = 0; i < n; i++) img[i] = lut[p[i]];
            else if (half) for (int i = 0; i < n; i++) img[i] = half[0][p[2 * i]] ^ half[1][p[2 * i + 1]];
            else for (int i = 0; i < n; i++) img[i] = texel16(f, p[2 * i] | p[2 * i + 1] << 8);
            addr += ((uint32_t)n * (f < 8 ? 1 : 2) + 3) & ~3u;
        } else {                               // GL needs every level: average the ones Glide left out
            int pw, ph; tex_dims(t->fmt, l - 1, &pw, &ph); halve(img, pw, ph, img, w, h);
        }
        if (l == large) { t->uploads++; level = t->times = larger(t, img, w, h, &total); }
        glTexImage2D(GL_TEXTURE_2D, level, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, img);
        total += (uint32_t)n * 4;
        if ((!mips && !t->times) || (w == 1 && h == 1)) break;
    }
    tex_bytes += total - t->bytes;
    t->bytes = total; t->mips = mips;
    rstats.tex_uploads++;
}

static void bind_texture(int unit) {
    const uint32_t *q = &reg[unit ? GS_R_TEXADDR1 : GS_R_TEXADDR];
    uint32_t addr = q[0] & ~3u, fmt = q[1] & 0x7ff0f, mode = q[2], small = q[1] >> 8 & 15, large = q[1] >> 12 & 15;
    palette = palettes[unit]; ncc = nccs[unit];
    glActiveTexture(unit ? GL_TEXTURE2 : GL_TEXTURE0);
    if (small > 8 || large > small || (fmt >> 16 & 7) > 6 || addr >= GS_TEXMEM_TOTAL || addr + tex_size(fmt, small, large) > GS_TEXMEM_TOTAL) {
        glBindTexture(GL_TEXTURE_2D, white_tex); return;
    }
    fmt |= small << 8 | large << 12 | (uint32_t)unit << 24;
    if (LOOK(GS_LOOK_FILTER)) mode = (mode & ~3u) | (LOOK(GS_LOOK_FILTER) > 1 ? 3 : 0);
    bool mips = (mode >> 4 & 3) != 0 && small > large;
    uint32_t end = addr + tex_size(fmt, small, large);
    tex_t *t = NULL, *lru = NULL;
    // Blood draws one texture with dozens of palettes in every frame, one for each brightness: each pair is kept as a texture of its own.
    uint32_t f = fmt & 15, pid = f == 5 || f == 14 ? pal_id[unit] : 0, h = (addr >> 3) * 2654435761u ^ fmt * 40503u ^ pid * 2246822519u;
    for (int i = 0; i < 16; i++) {
        tex_t *c = &texs[(h + (uint32_t)i) % TEXTURES];
        if (c->used && c->addr == addr && c->fmt == fmt && c->pal == pid) { t = c; break; }
        if (!lru || (lru->used && (!c->used || c->last < lru->last))) lru = c;
    }
    bool fresh = !t;
    if (fresh) {
        t = lru;
        if (t->used) tex_free(t);
        *t = (tex_t){ .used = true, .addr = addr, .fmt = fmt, .pal = pid, .mode = ~0u };
        if (pid) { uint8_t *n = &shades_of[((addr >> 3) * 2654435761u ^ fmt * 40503u) % TEXTURES]; t->uploads = *n; if (*n < 3) ++*n; }
        glGenTextures(1, &t->id);
    }
    glBindTexture(GL_TEXTURE_2D, t->id); const uint32_t last = t->last;
    t->last = frame_no;
    uint32_t seen = mem_stamp + table_stamp;
    if (fresh || t->checked != seen || (mips && !t->mips)) {
        uint64_t st = 0;
        for (uint32_t p = addr / PAGE; p <= (end - 1) / PAGE; p++) if (page_stamp[p] > st) st = page_stamp[p];
        if (f == 1 || f == 9) st |= (uint64_t)ncc_id[unit] << 32;
        if (fresh || st != t->stamp || (mips && !t->mips)) {
            // The Pi's GPU may still be using what is there. Writing over it would wait for that, and make it draw the frame so far first: in parts, each with the whole picture to fetch and put back.
            if (!fresh && frame_no - last < 3) { glDeleteTextures(1, &t->id); glGenTextures(1, &t->id); glBindTexture(GL_TEXTURE_2D, t->id); t->mode = ~0u; known.tex[0][1] = known.tex[1][1] = ~0u; }
            tex_upload(t, small, large, mips);
        }
        t->stamp = st; t->checked = seen;
    }
    if (t->mode != ((mode & 0x3f) | (uint32_t)(t->times > 0) << 8) || fresh) {
        bool lin = mode & 1; if (t->times) mips = true;
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, mips ? (lin && LOOK(GS_LOOK_FILTER) == 3 ? GL_LINEAR_MIPMAP_LINEAR : lin ? GL_LINEAR_MIPMAP_NEAREST : GL_NEAREST_MIPMAP_NEAREST) : lin ? GL_LINEAR : GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, mode & 2 ? GL_LINEAR : GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, mode & 4 ? GL_CLAMP_TO_EDGE : GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, mode & 8 ? GL_CLAMP_TO_EDGE : GL_REPEAT);
        t->mode = (mode & 0x3f) | (uint32_t)(t->times > 0) << 8;
    }
}

// ---------------------------------------------------------------- many textures on one sheet
/* On a Pi another texture means another drawing call, at about 13 us of the processor's time. Need for Speed II SE has 1,400 in a frame, most for two
   triangles. So small textures that have not changed for a few frames are copied to one large one, each with a border of a texel, which is what its
   own edge would be blended with: the other side if it repeats, else the edge itself. While nothing but the texture changes, triangles that stay
   inside theirs are then collected in one batch, with their s and t moved to the sheet.
   It costs a little for every change of texture, and more for every new one on the sheet: Blood, whose light keeps making new palettes, gets slower. So it
   is tried when a game changes texture often, and kept while at least 70% of those changes need no call of their own (sheet_judge).
   Not with mipmaps, where a texel would no longer do as a border, nor with 4 samples, which may look for a colour just outside a triangle. */
#define SHEET 1024
#define ON_SHEET (~1u)                          // for known.tex: no texture has this format
int render_sheet = 1; static bool sheet_in_use, sheet_dry; static uint32_t sheet_asked, sheet_saved, sheet_new;      // since the last look: changes of texture, those that needed no call, and textures put on the sheet
typedef struct { uint32_t addr, fmt, pal, *px; int w, h; uint32_t wrap; } fresh_t;
static GLuint sheet_tex; static uint32_t sheet_age, sheet_no = 1, sheet_full;      // sheet_no: another for each time it is emptied. sheet_full: the frame that was in
static struct { int y, h, x; } rows[SHEET / 4]; static int nrows; static fresh_t fresh_ones[64]; static int nfresh;
static bool sheet_on(void) { return (sheet_in_use || sheet_dry || render_sheet == 2) && !samples && !lab.bump && !lab.detail && !lab.ao && !lab.between && !lab.night && !lab.torch && !lab.enlarge && !lab.pack && !lab.dump; }
static tex_t *tex_find(uint32_t addr, uint32_t fmt, uint32_t pid) {
    uint32_t h = (addr >> 3) * 2654435761u ^ fmt * 40503u ^ pid * 2246822519u;
    for (int i = 0; i < 16; i++) { tex_t *c = &texs[(h + (uint32_t)i) % TEXTURES]; if (c->used && c->addr == addr && c->fmt == fmt && c->pal == pid) return c; }
    return NULL;
}
static void sheet_empty(void) { if (++sheet_no == 0) sheet_no = 1; nrows = 0; }
static bool sheet_room(int w, int h, int *x, int *y) {
    for (int i = 0; i < nrows; i++) if (rows[i].h == h && rows[i].x + w <= SHEET) { *x = rows[i].x; *y = rows[i].y; rows[i].x += w; return true; }
    int at = nrows ? rows[nrows - 1].y + rows[nrows - 1].h : 0; if (at + h > SHEET || nrows == (int)(sizeof rows / sizeof *rows)) return false;
    rows[nrows].y = at; rows[nrows].h = h; rows[nrows++].x = w; *x = 0; *y = at; return true;
}
// Is the texture in use on the sheet, or could it be? NULL: neither. The palette is the one in use too.
static tex_t *sheet_texture(int *w, int *h) {
    const uint32_t *q = &reg[GS_R_TEXADDR]; uint32_t addr = q[0] & ~3u, fmt = q[1] & 0x7ff0f, mode = q[2], small = q[1] >> 8 & 15, large = q[1] >> 12 & 15, f = fmt & 15;
    if (small > 8 || large > small || (fmt >> 16 & 7) > 6 || (mode >> 4 & 3 && small > large)) return NULL;
    if (LOOK(GS_LOOK_FILTER)) mode = LOOK(GS_LOOK_FILTER) > 1 ? mode | 3 : 0;
    tex_dims(fmt, large, w, h); if ((mode & 3) != 3 || *w > 128 || *h > 128) return NULL;
    fmt |= small << 8 | large << 12; tex_t *t = tex_find(addr, fmt, f == 5 || f == 14 ? pal_id[0] : 0); if (!t || t->times || t->mips) return NULL;      // not drawn with yet
    uint32_t seen = mem_stamp + table_stamp;
    if (t->checked != seen) {
        uint64_t st = 0; for (uint32_t p = addr / PAGE, end = (addr + tex_size(fmt, small, large) - 1) / PAGE; p <= end; p++) if (page_stamp[p] > st) st = page_stamp[p];
        if (f == 1 || f == 9) st |= (uint64_t)ncc_id[0] << 32;
        if (st != t->stamp) return NULL;
        t->checked = seen;
    }
    if (t->sheet == sheet_no) { if (t->wrap != (mode & 12)) return NULL; t->last = frame_no; return t; }
    t->wrap = mode & 12; return t;
}
// The triangles since the last change of texture: batch[placed] on. True: they are on the sheet now, as is the whole batch.
static int placed; static bool from_sheet;
static bool place(void) {                       // sheet_dry: only says whether they could be
    if (nbatch == placed) return nbatch > 0;
    if (batch_mode != GL_TRIANGLES || !sheet_on() || unit1_on()) return false;
    int w, h; tex_t *t = sheet_texture(&w, &h); if (!t) return false;
    for (int i = placed; i < nbatch; i++) { const vert_t *v = &batch[i]; float least = -1e-4f * v->oow, most = 1.0001f * v->oow; if (!(v->s >= least && v->s <= most && v->t >= least && v->t <= most)) return false; }
    if (sheet_dry) return true;
    if (t->sheet != sheet_no) {
        if (frame_no - t->since < 4 || nfresh == (int)(sizeof fresh_ones / sizeof *fresh_ones)) return false;
        for (int i = 0; i < nfresh; i++) if (fresh_ones[i].addr == t->addr && fresh_ones[i].fmt == t->fmt && fresh_ones[i].pal == t->pal) return false;
        uint32_t *px = malloc((size_t)(w * h) * 4); if (!px) return false;
        palette = palettes[0]; ncc = nccs[0]; tex_pixels((int)(t->fmt & 15), texmem + t->addr, w, h, px);
        sheet_new++; fresh_ones[nfresh++] = (fresh_t){ t->addr, t->fmt, t->pal, px, w, h, t->wrap }; return false;
    }
    const float su = (float)w / SHEET, sv = (float)h / SHEET, s0 = (float)t->sx / SHEET, t0 = (float)t->sy / SHEET;
    for (vert_t *v = batch + placed; v < batch + nbatch; v++) { v->s = v->s * su + s0 * v->oow; v->t = v->t * sv + t0 * v->oow; }
    placed = nbatch; return true;
}
static void sheet_judge(void) {                 // once a frame
    enum { OFTEN = 100, WARM = 16 }; static uint32_t from, again, wait = 300, look_for;      // a short trial, as it may cost; then a look now and then
    if (render_sheet != 1) { sheet_in_use = sheet_dry = false; sheet_asked = sheet_saved = sheet_new = 0; return; }
    if (!sheet_in_use) {                        // first a frame in which it is only worked out
        const bool often = sheet_asked >= OFTEN && frame_no >= again, fits = sheet_saved * 4 > sheet_asked * 3;
        if (!sheet_dry) sheet_dry = often;
        else { sheet_dry = false; if (often && fits) { sheet_in_use = true; sheet_empty(); from = frame_no + WARM; look_for = 8; } else if (often) again = frame_no + 60; }
        sheet_asked = sheet_saved = sheet_new = 0; return;
    }
    if ((int32_t)(frame_no - from) <= 0) { sheet_asked = sheet_saved = sheet_new = 0; return; }        // the textures are still going to the sheet
    if (frame_no - from < look_for) return;
    const bool worth = (uint64_t)sheet_saved * 10 > (uint64_t)sheet_asked * 7 + (uint64_t)sheet_new * 50;      // a new texture on the sheet costs about as much as 5 calls
    if (sheet_asked < OFTEN * look_for / 2 || !worth) { sheet_in_use = false; again = frame_no + wait; if (wait < 5000) wait *= 2; } else wait = 300;
    from = frame_no; look_for = 32; sheet_asked = sheet_saved = sheet_new = 0;
}
// Once a frame, before anything of the next one is drawn: changing the sheet may have to wait for the picture that uses it.
static void sheet_fill(void) {
    static uint32_t last; static uint32_t px[130 * 130];
    if (!nfresh || (frame_no - last < 8 && nfresh < (int)(sizeof fresh_ones / sizeof *fresh_ones))) return;
    last = frame_no; known.all = false; glActiveTexture(GL_TEXTURE0); glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    if (!sheet_tex || sheet_age != gl_age) {
        sheet_age = gl_age; sheet_empty(); glGenTextures(1, &sheet_tex); glBindTexture(GL_TEXTURE_2D, sheet_tex); glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, SHEET, SHEET, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    } else glBindTexture(GL_TEXTURE_2D, sheet_tex);
    bool full = false;
    for (int i = 0; i < nfresh; i++) {
        const fresh_t *n = &fresh_ones[i]; tex_t *t = tex_find(n->addr, n->fmt, n->pal); int x, y, w = n->w, h = n->h;
        if (!full && t && t->sheet != sheet_no && frame_no - t->since >= 4) {       // not if it has changed since
            if (!sheet_room(w + 2, h + 2, &x, &y)) full = true;
            else {
                #define AT(i, n, clamps) ((i) < 0 ? (clamps) ? 0 : (n) - 1 : (i) >= (n) ? (clamps) ? (n) - 1 : 0 : (i))
                for (int b = -1; b <= h; b++) for (int a = -1; a <= w; a++) px[(b + 1) * (w + 2) + a + 1] = n->px[AT(b, h, n->wrap & 8) * w + AT(a, w, n->wrap & 4)];
                glTexSubImage2D(GL_TEXTURE_2D, 0, x, y, w + 2, h + 2, GL_RGBA, GL_UNSIGNED_BYTE, px); t->sheet = sheet_no; t->sx = (uint16_t)(x + 1); t->sy = (uint16_t)(y + 1); t->wrap = (uint16_t)n->wrap;
            }
        }
        free(n->px);
    }
    nfresh = 0; if (full && frame_no - sheet_full > 300) { sheet_full = frame_no; sheet_empty(); }        // start again with what is in use now, but not all the time
}

static void trim_textures(void) {              // once a frame
    uint64_t id = lab.enlarge && !lab.now ? enlarge_tick() : 0;      // at most one new one a frame: sending it to the GPU takes a while too
    if (id) for (int i = 0; i < TEXTURES; i++) if (texs[i].used && texs[i].want == id) { texs[i].want = 0; texs[i].stamp = ~0ull; texs[i].checked = 0; texs[i].uploads--; }
    while (tex_bytes > TEX_BUDGET) {
        tex_t *old = NULL;
        for (int i = 0; i < TEXTURES; i++) if (texs[i].used && texs[i].last != frame_no && (!old || texs[i].last < old->last)) old = &texs[i];
        if (!old) return;
        tex_free(old);
    }
}

// ---------------------------------------------------------------- drawing
static void set_view(int i) {
    view = i; known.all = false;
    glViewport(i & 1 ? scr_w : 0, i & 2 ? scr_h : 0, pw, ph);
}
// Where the T-buffer's four samples are, in pixels: a square turned by about 27 degrees, as on the Voodoo 5.
static const float turned[4][2] = { { -0.125f, -0.375f }, { 0.375f, -0.125f }, { -0.375f, 0.125f }, { 0.125f, 0.375f } };
static void bind_draw(int i) { known.all = false; glBindFramebuffer(GL_FRAMEBUFFER, samples == 2 ? ms_fbo[i] : fbo[i]); }
static void (*blit_fb)(GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum);
static void resolve(int i) {                   // so that fb_tex[i] is what was drawn
    if (samples != 2) return;
    glDisable(GL_SCISSOR_TEST); glColorMask(1, 1, 1, 1);
    glBindFramebuffer(0x8CA8 /* GL_READ_FRAMEBUFFER */, ms_fbo[i]); glBindFramebuffer(0x8CA9 /* GL_DRAW_FRAMEBUFFER */, fbo[i]);
    blit_fb(0, 0, pw, ph, 0, 0, pw, ph, GL_COLOR_BUFFER_BIT, GL_NEAREST);
}
static void apply_clip(void) {
    int x0 = s16(reg[GS_R_CLIPMIN]), y0 = s16(reg[GS_R_CLIPMIN] >> 16), x1 = s16(reg[GS_R_CLIPMAX]), y1 = s16(reg[GS_R_CLIPMAX] >> 16);
    if (R(GS_R_MISC, 6, 1)) { int t = scr_h - y1; y1 = scr_h - y0; y0 = t; }
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > scr_w) x1 = scr_w;
    if (y1 > scr_h) y1 = scr_h;
    glEnable(GL_SCISSOR_TEST);
    glScissor(at(x0) + (view & 1 ? scr_w : 0), at(y0) + (view & 2 ? scr_h : 0), x1 > x0 ? at(x1) - at(x0) : 0, y1 > y0 ? at(y1) - at(y0) : 0);
}
static void apply_masks(void) {
    GLboolean rgb = R(GS_R_MISC, 4, 1), a = R(GS_R_MISC, 5, 1);
    glColorMask(rgb, rgb, rgb, a);
    glDepthMask(R(GS_R_DEPTH, 8, 1));
}
static GLenum blend(uint32_t f, bool src) {
    static const GLenum s[8] = { GL_ZERO, GL_SRC_ALPHA, GL_DST_COLOR, GL_DST_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE_MINUS_DST_COLOR, GL_ONE_MINUS_DST_ALPHA };
    static const GLenum d[8] = { GL_ZERO, GL_SRC_ALPHA, GL_SRC_COLOR, GL_DST_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE_MINUS_SRC_COLOR, GL_ONE_MINUS_DST_ALPHA };
    if (f == 15) return src ? GL_SRC_ALPHA_SATURATE : GL_SRC_COLOR; // without fog there is no difference
    return f < 8 ? (src ? s : d)[f] : GL_ZERO;
}
static void apply_blend(void) {
    uint32_t b = reg[GS_R_BLEND] & 0xffff;
    if (b == 0x0404) glDisable(GL_BLEND);
    else { glEnable(GL_BLEND); glBlendFuncSeparate(blend(b & 15, true), blend(b >> 4 & 15, false), blend(b >> 8 & 15, true), blend(b >> 12 & 15, false)); }
}
static void pointers(const vert_t *v) {
    known.all = false;
    glVertexAttribPointer(A_POS, 3, GL_FLOAT, GL_FALSE, sizeof *v, &v->x);
    glVertexAttribPointer(A_COL, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof *v, v->c);
    glVertexAttribPointer(A_TEX, 3, GL_FLOAT, GL_FALSE, sizeof *v, &v->s);
    glVertexAttribPointer(A_TEX1, 3, GL_FLOAT, GL_FALSE, sizeof *v, &v->s1);
}

static void draw_batch(void);
static void night_note(const vert_t *v, int n, uint32_t flags);
static uint32_t made_size;                      // counts set_size() making new pictures
static void attach_depth(void);
static float depth_value(uint32_t v);
static bool has_stencil, depth_is_w;
static GLuint new_tex(int w, int h, GLenum fmt, const void *px, GLenum filter);
static void quad(GLuint tex, float x0, float y0, float x1, float y1, float v0, float v1, bool smooth, float gamma, bool holes, uint32_t pipe);
// Blending with the colour before fog: a light map over a fogged wall. GL has no such factor, so draw twice:
// first multiply the picture by the plain colour, then add the fogged one.
static bool hold_on(void); static void hold(void);
static void draw_now(void) {
    if (hold_on()) { hold(); return; }
    int n = nbatch; uint32_t blend = reg[GS_R_BLEND], fog = reg[GS_R_FOGMODE], depth = reg[GS_R_DEPTH];
    if ((blend >> 4 & 15) == 15 && fog & 0xff) {
        reg[GS_R_BLEND] = (blend & 0xff00) | 0x20; reg[GS_R_FOGMODE] = 0; reg[GS_R_DEPTH] = depth & ~0x100u;
        draw_batch();
        nbatch = n; reg[GS_R_BLEND] = (blend & ~0xf0u) | 0x40; reg[GS_R_FOGMODE] = fog; reg[GS_R_DEPTH] = depth;
        draw_batch();
        reg[GS_R_BLEND] = blend;
    } else draw_batch();
}
static void flush(void) {
    if (!nbatch) return;
    if (!sheet_dry) place();
    int on = placed, rest = nbatch - on; placed = 0;
    if (on) { nbatch = on; from_sheet = true; draw_now(); from_sheet = false; memmove(batch, batch + on, (size_t)rest * sizeof *batch); }
    if (rest) { nbatch = rest; draw_now(); }
}
// Another texture, and nothing else, comes next.
static void flush_texture(void) { if (!nbatch) return; sheet_asked++; if (sheet_on() && place()) { sheet_saved++; if (!sheet_dry) return; } flush(); }
static void draw_view(uint32_t mode) {
    if (mode < 3) { glDrawArrays(batch_mode, 0, nbatch); rstats.draws++; return; }
    // "Compare to bias": a fixed value is compared with the buffer, but the real depth is what gets stored. GL cannot do that
    // in one go. For each shape: draw it with the fixed value and mark where it passed, then store its depth there.
    float fixed = depth_value(reg[GS_R_DEPTH] >> 16);
    int step = !R(GS_R_DEPTH, 8, 1) || !has_stencil ? nbatch : batch_mode == GL_TRIANGLES ? 3 : batch_mode == GL_LINES ? 2 : 1;
    for (int i = 0; i < nbatch; i += step) {
        glDepthRangef(fixed, fixed);
        if (step < nbatch || has_stencil) { glDepthMask(0); glEnable(GL_STENCIL_TEST); glStencilFunc(GL_ALWAYS, 1, 1); glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE); }
        glDrawArrays(batch_mode, i, step); rstats.draws++;
        glDepthRangef(0, 1);
        if (!has_stencil) continue;
        glColorMask(0, 0, 0, 0); glDepthMask(R(GS_R_DEPTH, 8, 1)); glDepthFunc(GL_ALWAYS); glStencilFunc(GL_EQUAL, 1, 1); glStencilOp(GL_KEEP, GL_KEEP, GL_ZERO);
        glDrawArrays(batch_mode, i, step); rstats.draws++;
        glDisable(GL_STENCIL_TEST); glDepthFunc(GL_NEVER + R(GS_R_DEPTH, 4, 3)); apply_masks();
    }
}
// ---------------------------------------------------------------- experiments: see lab.h
static frame_t kept[3]; static int kept_now; static bool making; static bool ao_done; static int deep;
static void keep_in(frame_t *f) {
    if (f->nb == f->mb) f->b = realloc(f->b, (size_t)(f->mb = f->mb * 2 + 100) * sizeof *f->b);
    if (f->nv + nbatch > f->mv) f->v = realloc(f->v, (size_t)(f->mv = (f->nv + nbatch) * 2) * sizeof *f->v);
    batch_t *b = &f->b[f->nb++]; memcpy(b->reg, reg, sizeof b->reg); b->first = f->nv; b->n = nbatch; b->mode = batch_mode; b->flat = !R(GS_R_DEPTH, 0, 4);
    memcpy(f->v + f->nv, batch, (size_t)nbatch * sizeof *batch); f->nv += nbatch;
}
static void keep_batch(void) { keep_in(&kept[kept_now]); }
static GLuint small_buf(int i, int w, int h, GLuint *tex) {
    static GLuint t[2], f[2]; static int sw[2], sh[2]; static uint32_t made; if (made != gl_age) { made = gl_age; t[0] = t[1] = f[0] = f[1] = 0; sw[0] = sw[1] = 0; }
    if (!f[i]) { t[i] = new_tex(0, 0, GL_RGBA, NULL, GL_LINEAR); glGenFramebuffers(1, &f[i]); }
    if (sw[i] != w || sh[i] != h) { glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, t[i]); glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, sw[i] = w, sh[i] = h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL); glBindFramebuffer(GL_FRAMEBUFFER, f[i]); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t[i], 0); }
    *tex = t[i]; return f[i];
}
// Ambient occlusion: less light reaches a point when other things stand close in front of its surface. Worked out at a third of the size from
// the depth of the 3D scene, smoothed, and multiplied into the picture before the game draws its text and status bar.
static const char fs_ao[] = "precision highp float; varying highp vec2 v_uv; uniform highp sampler2D u_tex; uniform vec4 u_v; uniform float u_k;\n"
    "vec3 at(vec2 p) { return vec3((p - 0.5) * u_v.zw, 1.0) / max(1.0 - texture2D(u_tex, p).r, 0.00002); }\n"
    // One point: k is where, in a circle. The circle is turned differently for each of 4x4 pixels, which are blended afterwards.
    "float near(vec2 k, vec2 cs, vec3 P, vec3 N, float reach) { vec3 d = at(v_uv + vec2(k.x * cs.x - k.y * cs.y, (k.x * cs.y + k.y * cs.x) * u_v.z / u_v.w)) - P; float l2 = dot(d, d), i = inversesqrt(l2 + 0.000001);\n"
    " return max(dot(N, d) * i - 0.12, 0.0) * clamp(1.6 - l2 * i * reach, 0.0, 1.0); }\n"
    "void main() {\n vec3 P = at((floor(v_uv * u_v.xy) + 0.5) / u_v.xy), N = normalize(cross(dFdx(P), dFdy(P))); if (dot(N, P) > 0.0) N = -N;\n"
    " vec2 q = mod(floor(gl_FragCoord.xy), 4.0); float t = (q.x * 4.0 + q.y * 9.0) * 0.3927, reach = 5.0 / P.z; vec2 cs = vec2(cos(t), sin(t));\n"
    " float sum = near(vec2(0.0075, 0.0), cs, P, N, reach) + near(vec2(-0.01475, 0.01351), cs, P, N, reach) + near(vec2(0.00284, -0.03237), cs, P, N, reach) + near(vec2(0.02738, 0.03571), cs, P, N, reach)\n"
    "  + near(vec2(-0.05662, -0.01001), cs, P, N, reach) + near(vec2(0.05908, -0.03758), cs, P, N, reach) + near(vec2(-0.0214, 0.0797), cs, P, N, reach) + near(vec2(-0.04383, -0.08428), cs, P, N, reach);\n sum *= 0.5;\n"
    " gl_FragColor = vec4(vec3(clamp(1.0 - sum * 0.25 * u_k, 0.0, 1.0)), 1.0); }\n";
static const char fs_ao2[] = "precision highp float; varying highp vec2 v_uv; uniform sampler2D u_tex; uniform vec4 u_v;\n"      // the mean of 4x4: each look, at a corner, is already the mean of four
    "void main() { vec2 a = floor(v_uv * u_v.zw) * u_v.xy, b = a + 2.0 * u_v.xy; gl_FragColor = vec4(vec3(0.25 * (texture2D(u_tex, a).r + texture2D(u_tex, b).r + texture2D(u_tex, vec2(a.x, b.y)).r + texture2D(u_tex, vec2(b.x, a.y)).r)), 1.0); }\n";
static void ao(void) {
    static GLuint p1, p2; static uint32_t made; ao_done = true; if (!depth_tex || !depth_is_w) return;
    if (made != gl_age) { made = gl_age; p1 = link_prog(vs_blit, fs_ao); p2 = link_prog(vs_blit, fs_ao2); }
    static const float amount[4] = { 0, 1.6f, 2.6f, 4.0f }; int w = (pw + 2) / 3, h = (ph + 2) / 3; GLuint t; GLuint f = small_buf(0, w, h, &t);
    glDisable(GL_DEPTH_TEST); glDisable(GL_BLEND); glDisable(GL_SCISSOR_TEST); glColorMask(1, 1, 1, 1); glDepthMask(0); glActiveTexture(GL_TEXTURE0);
    glBindFramebuffer(GL_FRAMEBUFFER, f); glViewport(0, 0, w, h); glUseProgram(p1); glBindTexture(GL_TEXTURE_2D, depth_tex);
    glUniform4f(glGetUniformLocation(p1, "u_v"), (float)pw, (float)ph, 2, 2.0f * scr_h / scr_w); glUniform1f(glGetUniformLocation(p1, "u_k"), amount[lab.ao]); post_quad(0, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo[back]); set_view(0); glUseProgram(p2); glBindTexture(GL_TEXTURE_2D, t); glUniform4f(glGetUniformLocation(p2, "u_v"), 1.0f / w, 1.0f / h, w, h);
    glEnable(GL_BLEND); glBlendFunc(GL_ZERO, GL_SRC_COLOR); post_quad(0, 0); glDisable(GL_BLEND);
    bind_draw(back ^ to_front);
}
unsigned lab_middle_fbo; void (*lab_middle)(uint32_t); static GLuint mid_tex;
static void middle(const frame_t *a, const frame_t *b, GLuint last_picture) {
    static vert_t *v, *va; static int room, rooma; static uint32_t made; static GLuint depth; static int w, h; between_t r = { 0 };
    if (room < b->nv) v = realloc(v, (size_t)(room = b->nv * 2) * sizeof *v);
    if (rooma < a->nv) va = realloc(va, (size_t)(rooma = a->nv * 2) * sizeof *va);
    if (made != gl_age || w != pw || h != ph) { made = gl_age; w = pw; h = ph; mid_tex = new_tex(w, h, GL_RGBA, NULL, GL_NEAREST); glGenFramebuffers(1, &lab_middle_fbo); glGenRenderbuffers(1, &depth); glBindRenderbuffer(GL_RENDERBUFFER, depth); glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24_OES, w, h);
        glBindFramebuffer(GL_FRAMEBUFFER, lab_middle_fbo); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, mid_tex, 0); glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth); }
    r = between_make(a, b, v, va); if (lab.between == 2) fprintf(stderr, "frame %u: %d triangles, %d found again, %d moving, fit %.2f%s\n", rstats.swaps, r.tris, r.matched, r.moving, r.error, r.good ? "" : ", NOT USED");
    // First the last frame's world: it fills the edges that are no longer in view. Then this frame's over it.
    static uint32_t saved[GS_REGS]; memcpy(saved, reg, sizeof saved); GLenum bm = batch_mode; render_stats_t st = rstats; making = true;
    glBindFramebuffer(GL_FRAMEBUFFER, lab_middle_fbo); set_view(0); glDisable(GL_SCISSOR_TEST); glColorMask(1, 1, 1, 1); quad(last_picture, -1, -1, 1, 1, 0, 1, false, 1, false, 0);       // games do not draw their status bar every time
    glDisable(GL_SCISSOR_TEST); glDepthMask(1); glClearDepthf(1); glClear(GL_DEPTH_BUFFER_BIT);      // once: what was near then still hides what is far now
    for (int which = r.good ? 0 : 1; which < 2; which++) {
        const frame_t *f = which ? b : a; const vert_t *from = !which ? va : r.good ? v : b->v;
        for (int i = 0; i < f->nb; i++) {
            if (!which && (f->b[i].flat || (f->b[i].reg[GS_R_BLEND] & 0xffff) != 0x0404)) continue;
            memcpy(reg, f->b[i].reg, sizeof f->b[i].reg); batch_mode = f->b[i].mode; nbatch = f->b[i].n; memcpy(batch, from + f->b[i].first, (size_t)nbatch * sizeof *batch); draw_batch();
        }
    }
    memcpy(reg, saved, sizeof saved); batch_mode = bm; nbatch = 0; rstats = st; making = false;
}
static void draw_batch(void) {
    if (!making && lab.between) keep_batch();
    if (!making && lab.ao && views == 1 && !samples && !to_front) { if (R(GS_R_DEPTH, 0, 4)) deep++; else if (deep >= 8 && !ao_done) ao(); }
    shader_t *sh = get_shader(); bool all = !known.all || views > 1;
    if (all || known.prog != sh->prog) glUseProgram(known.prog = sh->prog);
    float lod = (LOOK(GS_LOOK_FILTER) == 3 ? 0 : 0.49f) + 0.5f * (float)LOOK(GS_LOOK_SHARP);
    uint32_t k = reg[GS_R_CONSTCOLOR], fog = reg[GS_R_FOGCOLOR], ck = reg[GS_R_CHROMA];
    // The Voodoo goes to the next smaller level only once it is a whole level away. GL goes half-way.
    float u[22] = { 2.0f / scr_w, 2.0f / scr_h, (k >> 16 & 255) / 255.0f, (k >> 8 & 255) / 255.0f, (k & 255) / 255.0f, (k >> 24) / 255.0f, (fog >> 16 & 255) / 255.0f, (fog >> 8 & 255) / 255.0f, (fog & 255) / 255.0f,
        (ck >> 16 & 255) / 255.0f, (ck >> 8 & 255) / 255.0f, (ck & 255) / 255.0f, (float)R(GS_R_ALPHATEST, 8, 8), s16(reg[GS_R_TEXMODE] >> 16) / 4.0f - lod, s16(reg[GS_R_TEXMODE1] >> 16) / 4.0f - lod };
    if (lab.bump || lab.detail) {
        uint32_t wf = reg[wall_unit() ? GS_R_TEXFORMAT1 : GS_R_TEXFORMAT], lf = reg[wall_unit() ? GS_R_TEXFORMAT : GS_R_TEXFORMAT1];
        int tw, th, lw, lh; tex_dims(wf & 0x7ff0f, wf >> 12 & 15, &tw, &th); tex_dims(lf & 0x7ff0f, lf >> 12 & 15, &lw, &lh);
        u[15] = 1.0f / tw; u[16] = 1.0f / th; u[17] = 0.4f / lw; u[18] = 0.4f / lh;
    }
#define NEW(from, n) (!sh->set || memcmp(u + (from), sh->now + (from), (n) * sizeof *u))
    if (!sh->set || memcmp(u, sh->now, sizeof u)) {
        if (NEW(0, 2)) glUniform2f(sh->u_size, u[0], u[1]);
        if (NEW(2, 4)) glUniform4f(sh->u_const, u[2], u[3], u[4], u[5]);
        if (NEW(6, 3)) glUniform3f(sh->u_fog, u[6], u[7], u[8]);
        if (NEW(9, 3)) glUniform3f(sh->u_key, u[9], u[10], u[11]);
        if (NEW(12, 1)) glUniform1f(sh->u_aref, u[12]);
        if (NEW(13, 1)) glUniform1f(sh->u_bias, u[13]);
        if (sh->unit1 && NEW(14, 1)) glUniform1f(sh->u_bias1, u[14]);
        if (NEW(15, 4)) glUniform4f(sh->u_texel, u[15], u[16], u[17], u[18]);
        memcpy(sh->now, u, sizeof u);
    }
#undef NEW
    if (all || known.mem != mem_stamp || known.table != table_stamp) { known.tex[0][1] = known.tex[1][1] = ~0u; known.mem = mem_stamp; known.table = table_stamp; }    // ~0: no such format
    for (int unit = sh->unit1; unit >= 0; unit--) {
        const uint32_t *q = &reg[unit ? GS_R_TEXADDR1 : GS_R_TEXADDR];
        if (!unit && from_sheet) { if (known.tex[0][1] != ON_SHEET) { glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, sheet_tex); known.tex[0][1] = ON_SHEET; } continue; }
        if (memcmp(known.tex[unit], q, sizeof known.tex[0])) { bind_texture(unit); if (unit) glActiveTexture(GL_TEXTURE0); memcpy(known.tex[unit], q, sizeof known.tex[0]); }
    }
    uint32_t mode = R(GS_R_DEPTH, 0, 4), misc = reg[GS_R_MISC], depth = reg[GS_R_DEPTH], blending = reg[GS_R_BLEND];
    if (all || known.misc != misc || known.depth != depth) {
        apply_masks();
        if (mode) { glEnable(GL_DEPTH_TEST); glDepthFunc(GL_NEVER + R(GS_R_DEPTH, 4, 3)); } else glDisable(GL_DEPTH_TEST);
    }
    if (night_on()) { glUniform1f(sh->u_night, night_kind); glColorMask(1, 1, 1, night_kind < NIGHT_FLAT); known.misc = misc = ~0u; }
    if (all || known.blend != blending) apply_blend();
    if (all) pointers(batch);
    if (cutout()) glEnable(GL_SAMPLE_ALPHA_TO_COVERAGE);
    for (int i = 0; i < views; i++) {
        if (all) set_view(i);
        if (all || known.misc != misc || memcmp(known.clip, &reg[GS_R_CLIPMIN], sizeof known.clip)) apply_clip();
        if (views > 1 || !sh->set) glUniform2f(sh->u_shift, (views > 1 ? turned[i][0] * 2.0f / scr_w : 0) - 1.0f, (views > 1 ? turned[i][1] * 2.0f / scr_h : 0) - 1.0f);
        if (sh->u_torch >= 0 && (views > 1 || sh->torch_age != torch_now.age)) {       // its first line counts the game's pixels. A view may be a quarter of a larger picture, or have big x big pixels for each
            float v[6][4], k = torch_now.v[0][0]; memcpy(v, torch_now.v, sizeof v); int bx = views > 1 ? i % 2 * scr_w : 0, by = views > 1 ? i / 2 * scr_h : 0;
            if (views > 1) { v[0][1] -= (float)bx * k; v[0][2] -= (float)by * k; } else v[0][0] = k / big;
            glUniform4fv(sh->u_torch, 6, v[0]); sh->torch_age = torch_now.age;
        }
        draw_view(mode);
    }
    if (samples) glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE);
    known.misc = misc; known.depth = depth; known.blend = blending; memcpy(known.clip, &reg[GS_R_CLIPMIN], sizeof known.clip);
    known.all = mode < 3; sh->set = views == 1;       // draw_view() leaves other things behind in the fixed depth modes
    nbatch = 0;
}

static float w16(uint32_t v) { return (1.0f + (v & 0xfff) / 4096.0f) * (float)(1u << (v >> 12)); } // 4.12 float
static float depth_value(uint32_t v) {         // a 16-bit clear or bias value as GL depth
    uint32_t m = R(GS_R_DEPTH, 0, 4);
    if (m) depth_is_w = m == 2 || m == 4;      // while depth is off, as it was last
    if (depth_is_w) return v >= 0xffff ? 1.0f : 1.0f - 1.0f / w16(v);
    return v / 65535.0f;
}

static void clear_buf(uint32_t argb, uint32_t depth) {
    flush(); known.all = false; apply_masks();
    glClearColor((argb >> 16 & 255) / 255.0f, (argb >> 8 & 255) / 255.0f, (argb & 255) / 255.0f, (argb >> 24) / 255.0f);
    glClearDepthf(depth_value(depth & 0xffff));
    for (int i = 0; i < views; i++) { set_view(i); apply_clip(); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT); }
}

// A plain textured quad: LFB writes (gamma 1) and showing the finished frame. pipe: LFB flags, for writes that blend and so on.
static void quad(GLuint tex, float x0, float y0, float x1, float y1, float v0, float v1, bool smooth, float gamma, bool holes, uint32_t pipe) {
    vert_t q[4] = { { x0, y0, 0, {0}, 0, v0, 1, 0, 0, 1 }, { x1, y0, 0, {0}, 1, v0, 1, 0, 0, 1 }, { x0, y1, 0, {0}, 0, v1, 1, 0, 0, 1 }, { x1, y1, 0, {0}, 1, v1, 1, 0, 0, 1 } };
    glUseProgram(blit_prog); glUniform3f(blit_gamma, 1.0f / gamma, holes ? 0.5f : -1.0f, pipe & GS_LFB_PIPE && !(pipe & GS_LFB_OPAQUE) ? R(GS_R_LFB, 16, 8) / 255.0f : 1.0f);
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, smooth ? GL_LINEAR : GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, smooth ? GL_LINEAR : GL_NEAREST);
    glDisable(GL_DEPTH_TEST); glDisable(GL_BLEND); glDisable(GL_SCISSOR_TEST);
    glColorMask(1, 1, 1, 1); glDepthMask(0);
    if (pipe & GS_LFB_PIPE) {
        float z = depth_value(R(GS_R_LFB, 0, 16));
        apply_clip(); apply_masks(); apply_blend();
        if (R(GS_R_DEPTH, 0, 4)) { glEnable(GL_DEPTH_TEST); glDepthFunc(GL_NEVER + R(GS_R_DEPTH, 4, 3)); glDepthRangef(z, z); }
    }
    pointers(q);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    if (pipe & GS_LFB_PIPE) glDepthRangef(0, 1);
}

void post_strip(const vert_t *v, int n) { pointers(v); glDrawArrays(GL_TRIANGLE_STRIP, 0, n); }
void post_quad(int pos, int tex) {
    static const vert_t q[4] = { { -1, -1, 0, {0}, 0, 0, 1, 0, 0, 1 }, { 1, -1, 0, {0}, 1, 0, 1, 0, 0, 1 }, { -1, 1, 0, {0}, 0, 1, 1, 0, 0, 1 }, { 1, 1, 0, {0}, 1, 1, 1, 0, 0, 1 } };
    (void)pos; (void)tex; pointers(q); glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}
// Depth of field and cel shading need to know how far away each pixel is. It goes where the alpha was, as one of 24 steps, two for twice as far.
static void depth_to_alpha(void) {
    glUseProgram(blit_prog); glUniform3f(blit_gamma, 1, -1, 0);
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, white_tex);
    glDisable(GL_BLEND); glDisable(GL_SCISSOR_TEST); glDepthMask(0); glColorMask(0, 0, 0, 1); glEnable(GL_DEPTH_TEST);
    glViewport(0, 0, BUF_W, BUF_H);
    for (int k = 0; k <= 24; k++) {
        float iw = exp2f(-(float)k / 2), z = depth_is_w ? 1 - iw : iw;       // 1/w falls as things get farther
        if (k) glDepthFunc(depth_is_w ? GL_LEQUAL : GL_GEQUAL); else glDepthFunc(GL_ALWAYS);
        glUniform3f(blit_gamma, 1, -1, (float)k / 24); glDepthRangef(z, z); post_quad(A_POS, A_TEX);
    }
    glDepthRangef(0, 1);
}
// The same in one go, where the depth can be read as a texture: a copy of the picture with the steps as its alpha.
static bool want_steps(void) { return LOOK(GS_LOOK_DOF) || LOOK(GS_LOOK_STYLE) == 4; }
static const char fs_steps[] = "precision highp float; varying highp vec2 v_uv; uniform sampler2D u_tex; uniform highp sampler2D u_depth; uniform float u_w;\n"
    "void main() { float d = texture2D(u_depth, v_uv).r, iw = u_w > 0.5 ? 1.0 - d : d;\n"
    " gl_FragColor = vec4(texture2D(u_tex, v_uv).rgb, clamp(floor(-2.0 * log2(max(iw, 0.0001)) + 0.0001), 0.0, 24.0) / 24.0); }\n";
static GLuint steps_tex;                       // 0 = the steps are in the picture's own alpha
static void take_steps(int i) {
    static GLuint p, t, f; static uint32_t made; static int w, h; int bw = BUF_W, bh = BUF_H;
    if (made != gl_age) { made = gl_age; w = h = 0; p = link_prog(vs_blit, fs_steps); t = new_tex(0, 0, GL_RGBA, NULL, GL_NEAREST); glGenFramebuffers(1, &f); }
    glActiveTexture(GL_TEXTURE0);
    if (w != bw || h != bh) { glBindTexture(GL_TEXTURE_2D, t); glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w = bw, h = bh, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL); glBindFramebuffer(GL_FRAMEBUFFER, f); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t, 0); }
    glBindFramebuffer(GL_FRAMEBUFFER, f); glViewport(0, 0, w, h);
    glDisable(GL_DEPTH_TEST); glDisable(GL_BLEND); glDisable(GL_SCISSOR_TEST); glColorMask(1, 1, 1, 1); glDepthMask(0);
    glUseProgram(p); glUniform1i(glGetUniformLocation(p, "u_depth"), 2); glUniform1f(glGetUniformLocation(p, "u_w"), depth_is_w);
    glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D, depth_tex); glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, fb_tex[i]);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    post_quad(A_POS, A_TEX); steps_tex = t;
    glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D, 0); glActiveTexture(GL_TEXTURE0);       // it is about to be drawn into again
}
static bool show_middle;                       // the made-up frame, not the real one
static bool finished;                          // the last frame went through post_frame()
static int fin_w, fin_h;                       // and came out this large
intro_fn render_intro, render_speed;
static void middle_4_3(int *x, int *y, int *w, int *h) {                 // whatever the display
    if (out_w * 3 > out_h * 4) { *w = out_h * 4 / 3; *h = out_h; } else { *w = out_w; *h = out_w * 3 / 4; }
    *x = (out_w - *w) / 2; *y = (out_h - *h) / 2;
}
// Our own things, over the finished picture. The texture's top left part, up to u, v.
static void on_top(GLuint t, int x, int y, int w, int h, float u, float v, bool smooth) {
    vert_t q[4]; for (int i = 0; i < 4; i++) q[i] = (vert_t){ .x = i & 1 ? 1 : -1, .y = i & 2 ? 1 : -1, .s = i & 1 ? u : 0, .t = i & 2 ? 0 : v, .oow = 1, .fogw = 1 };
    glViewport(x, y, w, h); glUseProgram(blit_prog); glUniform3f(blit_gamma, 1, smooth ? 0.5f : -1, 1); glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, t);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, smooth ? GL_LINEAR : GL_NEAREST); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, smooth ? GL_LINEAR : GL_NEAREST);
    pointers(q); glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}
static void show(int vsyncs, bool counted) {
    int x, y, w, h, f = back ^ 1; middle_4_3(&x, &y, &w, &h);
    if (render_intro) render_intro(0);
    resolve(f);
    // Drawn larger and nothing else to do: straight to the display, which gets every pixel it has room for.
    bool whole = big > 1 && !post_wanted(look & ~(uint32_t)ANY_SIZE);
    fin_w = scr_w; fin_h = scr_h;                       // with GS_LOOK_SIZE the effects are as fine as the picture, as far as the display can show it
    if (LOOK(GS_LOOK_SIZE) && big > 1 && h > scr_h) { if (h < ph || pw * ph > READ_MOST) { fin_h = h < 768 ? h : 768; fin_w = (int)lrintf((float)pw * (float)fin_h / (float)ph); } else { fin_w = pw; fin_h = ph; } }
    finished = post_wanted(look) && !whole;
    GLuint drawn = show_middle ? mid_tex : finished && steps_tex ? steps_tex : fb_tex[f], tex = finished ? post_frame(look, drawn, fin_w, fin_h, views > 1) : drawn;
    glBindFramebuffer(GL_FRAMEBUFFER, out_fbo);
    glViewport(0, 0, out_w, out_h);
    glDisable(GL_SCISSOR_TEST); glColorMask(1, 1, 1, 1);
    glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT);
    int tw = whole ? pw : finished ? fin_w : scr_w, th = whole ? ph : finished ? fin_h : scr_h;
    glViewport(x, y, w, h);
    quad(tex, -1, -1, 1, 1, 1, 0, w != tw || h != th, gamma_, false, 0);
    if (counted && !post_show(look)) post_busy = false;
    if (counted && (post_show(look) || lab.badge)) {
        int sw, sh, k = h / 240 ? h / 240 : 1;
        if (post_show(look)) {
            GLuint t = post_stats(post_show(look), look, rstats.tris - rstats.culled, rstats.dwords, &sw, &sh);
            if (sh) on_top(t, x + 8 * k, y + h - (8 + sh) * k, sw * k, sh * k, (float)sw / POST_STATS_W, (float)sh / POST_STATS_H, false);
        }
        if (lab.badge) {                                // 22 lines of 240 high, so a quarter of what is in badge.h
            GLuint t = post_badge(post_better(look), &sw, &sh); int bw = sw * k / 4, bh = sh * k / 4;
            on_top(t, lab.badge == 2 ? x + w - 8 * k - bw : x + 8 * k, lab.badge == 2 ? y + h - 8 * k - bh : y + 8 * k, bw, bh, 1, 1, true);
        }
    }
    if (present_cb) present_cb(vsyncs, counted);
    front_drawn = false;
    bind_draw(back ^ to_front);
    set_view(0);
}

void render_put(unsigned tex, int tw, int th) {
    int x, y, w, h; middle_4_3(&x, &y, &w, &h);
    glBindFramebuffer(GL_FRAMEBUFFER, out_fbo); glViewport(0, 0, out_w, out_h); glDisable(GL_SCISSOR_TEST); glColorMask(1, 1, 1, 1);
    glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT);
    glViewport(x, y, w, h); quad(tex, -1, -1, 1, 1, 0, 1, w != tw || h != th, 1, false, 0);
    if (present_cb) present_cb(1, false);
    if (scr_w) { bind_draw(back ^ to_front); set_view(0); }
}
unsigned render_age(void) { return gl_age; }

// Depths written directly, such as a cockpit's outline. Rows of equal values become rectangles, drawn one value at a time.
typedef struct { uint16_t x0, x1, y0, y1; uint32_t v; } run_t;
static int by_value(const void *a, const void *b) { uint32_t x = ((const run_t *)a)->v, y = ((const run_t *)b)->v; return (x > y) - (x < y); }
static void depth_write(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t row, const uint32_t *px, bool keyed, uint32_t key) {
    static run_t *runs; static vert_t *v; static uint32_t room, vroom;
    uint32_t n = 0, above = 0, start;
    for (uint32_t j = 0; j < h; j++) {
        const uint16_t *s = (const uint16_t *)(px + j * row); start = n;
        if (n + w > room) { room = (n + w) * 2; runs = realloc(runs, room * sizeof *runs); if (!runs) abort(); }
        for (uint32_t i = 0, e; i < w; i = e) {
            for (e = i + 1; e < w && s[e] == s[i]; e++) {}
            if (keyed && s[i] == key) continue;
            while (above < start && (runs[above].y1 != y + j || runs[above].x0 < x + i)) above++;       // joins the rectangle just above it?
            if (above < start && runs[above].x0 == x + i && runs[above].x1 == x + e && runs[above].v == s[i]) { run_t r = runs[above]; r.y1++; runs[above].y1 = runs[above].y0; runs[n++] = r; }
            else runs[n++] = (run_t){ (uint16_t)(x + i), (uint16_t)(x + e), (uint16_t)(y + j), (uint16_t)(y + j + 1), s[i] };
        }
        above = start;
    }
    uint32_t k = 0; for (uint32_t i = 0; i < n; i++) if (runs[i].y1 > runs[i].y0) runs[k++] = runs[i];
    if (!(n = k)) return;
    qsort(runs, n, sizeof *runs, by_value);
    if (n * 6 > vroom) { vroom = n * 12; v = realloc(v, vroom * sizeof *v); if (!v) abort(); }
    float sx = 2.0f / scr_w, sy = 2.0f / scr_h;
    for (uint32_t i = 0; i < n; i++) for (int c = 0; c < 6; c++) {
        bool right = c == 1 || c == 2 || c == 4, low = c == 2 || c == 4 || c == 5;
        v[i * 6 + (uint32_t)c] = (vert_t){ .x = (right ? runs[i].x1 : runs[i].x0) * sx - 1, .y = (low ? runs[i].y1 : runs[i].y0) * sy - 1, .oow = 1, .fogw = 1 };
    }
    glUseProgram(blit_prog); glUniform3f(blit_gamma, 1, -1, 1);
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, white_tex);
    glEnable(GL_DEPTH_TEST); glDepthFunc(GL_ALWAYS); glDepthMask(1); glDisable(GL_BLEND); glDisable(GL_SCISSOR_TEST); glColorMask(0, 0, 0, 0);
    pointers(v);
    for (uint32_t i = 0, e; i < n; i = e) {
        for (e = i + 1; e < n && runs[e].v == runs[i].v; e++) {}
        float z = depth_value(runs[i].v); glDepthRangef(z, z);
        for (int k = 0; k < views; k++) { set_view(k); glDrawArrays(GL_TRIANGLES, (GLint)(i * 6), (GLsizei)((e - i) * 6)); rstats.draws++; }
    }
    glDepthRangef(0, 1);
}

// Each picture has a texture of its own: writing over one that the GPU may still be using makes it draw the frame so far first. Those the PC may ask for again (GS_LFB_KEEP) stay, until
// their rows are overwritten or there are too many.
static struct { GLuint id; uint32_t at, n, w, h, how, last; } lfb_kept[64]; static uint32_t lfb_bytes, lfb_age, lfb_turn;
static void lfb_forget(uint32_t at, uint32_t n) {
    if (lfb_age != gl_age) { memset(lfb_kept, 0, sizeof lfb_kept); lfb_bytes = 0; lfb_age = gl_age; }
    for (int i = 0; i < 64; i++) if (lfb_kept[i].id && lfb_kept[i].at < at + n && at < lfb_kept[i].at + lfb_kept[i].n) { glDeleteTextures(1, &lfb_kept[i].id); lfb_kept[i].id = 0; lfb_bytes -= lfb_kept[i].w * lfb_kept[i].h * 4; }
}
static int lfb_find(uint32_t at, uint32_t w, uint32_t h, uint32_t how) {
    lfb_forget(0, 0); for (int i = 0; i < 64; i++) if (lfb_kept[i].id && lfb_kept[i].at == at && lfb_kept[i].w == w && lfb_kept[i].h == h && lfb_kept[i].how == how) { lfb_kept[i].last = ++lfb_turn; return i; }
    return -1;
}
static void lfb_store(GLuint id, uint32_t at, uint32_t n, uint32_t w, uint32_t h, uint32_t how) {
    for (;;) {
        int free_ = -1, old = -1;
        for (int i = 0; i < 64; i++) { if (!lfb_kept[i].id) free_ = i; else if (old < 0 || lfb_kept[i].last < lfb_kept[old].last) old = i; }
        if (free_ >= 0 && (lfb_bytes < 8u << 20 || old < 0)) { lfb_kept[free_].id = id; lfb_kept[free_].at = at; lfb_kept[free_].n = n; lfb_kept[free_].w = w; lfb_kept[free_].h = h; lfb_kept[free_].how = how; lfb_kept[free_].last = ++lfb_turn; lfb_bytes += w * h * 4; return; }
        glDeleteTextures(1, &lfb_kept[old].id); lfb_kept[old].id = 0; lfb_bytes -= lfb_kept[old].w * lfb_kept[old].h * 4;
    }
}
static void lfb_write(uint32_t flags, const uint32_t *p, uint32_t len, bool again) {
    static uint32_t keep[GS_KEEP];
    static uint32_t img[MAX_SIZE * MAX_SIZE];
    uint32_t x = p[0] & 0xffff, y = p[0] >> 16, w = p[1] & 0xffff, h = p[1] >> 16, fmt = p[2] & 0xffff, key = p[2] >> 16, row = (w + 1) / 2;
    if (!w || !h || w > MAX_SIZE || h > MAX_SIZE || fmt > 2) { rstats.bad++; return; }
    const uint32_t *px = p + 3;
    if (again || flags & GS_LFB_KEEP) {
        if (len != (again ? 4 : 4 + row * h) || p[3] > GS_KEEP || row * h > GS_KEEP - p[3]) { rstats.bad++; return; }
        px = keep + p[3];
        if (!again) { memcpy(keep + p[3], p + 4, row * h * 4); lfb_forget(p[3], row * h); }
    } else if (len != 3 + row * h) { rstats.bad++; return; }
    flush();
    if (flags & GS_LFB_DEPTH) { depth_write(x, y, w, h, row, px, flags & 4, key); return; }
    const bool kept_ = again || flags & GS_LFB_KEEP; const uint32_t how = (flags & 4 ? key | 1u << 16 : 0) | fmt << 17; int have = kept_ ? lfb_find(p[3], w, h, how) : -1; GLuint tex = have < 0 ? 0 : lfb_kept[have].id;
    glActiveTexture(GL_TEXTURE0);
    if (!tex) {
        const uint32_t (*half)[256] = halves(fmt ? 0xb : 0xa), opaque = rgba(0, 0, 0, 255);
        for (uint32_t j = 0; j < h; j++) {
            const uint8_t *s = (const uint8_t *)(px + j * row); uint32_t *o = img + j * w;
            if (flags & 4) for (uint32_t i = 0; i < w; i++) o[i] = (s[2 * i] | (uint32_t)s[2 * i + 1] << 8) == key ? 0 : (half[0][s[2 * i]] ^ half[1][s[2 * i + 1]]) | opaque;
            else for (uint32_t i = 0; i < w; i++) o[i] = (half[0][s[2 * i]] ^ half[1][s[2 * i + 1]]) | opaque;
        }
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4); tex = new_tex((int)w, (int)h, GL_RGBA, img, GL_NEAREST);
        if (kept_) lfb_store(tex, p[3], row * h, w, h, how);
    }
    bind_draw(flags & 1 ? back ^ 1 : back);
    float sx = 2.0f / scr_w, sy = 2.0f / scr_h; bool uneven = big != floorf(big) && !(flags & (4 | GS_LFB_PIPE | GS_LFB_DEPTH));     // some of its pixels would come out wider than others: blend them
    for (int i = 0; i < views; i++) { set_view(i); quad(tex, x * sx - 1, y * sy - 1, (x + w) * sx - 1, (y + h) * sy - 1, 0, 1, uneven, 1.0f, flags & 4, flags); }
    if (!kept_) glDeleteTextures(1, &tex);
    bind_draw(back ^ to_front);
    if (flags & 2) show(0, false);
}

// Blood draws strips one pixel wide, as triangles with their corners exactly on the pixels' centres. A Voodoo then draws what lies on the left
// and top edges, not on the right and bottom ones. The Pi would let rounding decide, and it rounds towards the middle of the screen. So a corner
// on a centre goes 1/16 of a pixel left and up, and a triangle that covers one row or column of centres is drawn as all of that row or column.
static bool centred;                           // the command being drawn has a corner on a centre
static inline bool half(float v) { return ((int)(v * 16) & 15) == 8; }         // exact: these came as sixteenths
static inline bool on_centre(const vert_t *v) { return half(v->x) && half(v->y); }
static float off_centre(float v, int size) { return v - (v < size / 2 ? 3 / 32.0f : 1 / 32.0f); }
static void add_centred(const vert_t *a, const vert_t *b, const vert_t *c) {
    const vert_t *v[3] = { a, b, c }; vert_t o[4]; bool on[3] = { on_centre(a), on_centre(b), on_centre(c) };
    if (nbatch + 6 > BATCH_MAX) flush();
    for (int across = on[0] && on[1] && on[2] ? 1 : -1; across >= 0; across--) for (int i = 0; i < 3; i++) {
        const vert_t *p = v[i], *q = v[(i + 1) % 3], *r = v[(i + 2) % 3]; float at = across ? p->y : p->x, tip = across ? r->y : r->x;
        if (at != (across ? q->y : q->x) || fabsf(tip - at) != 1) continue;
        if (tip < at) return;                  // the edge is a right or bottom one
        for (int k = 0; k < 4; k++) {
            o[k] = k & 1 ? *q : *p;
            if (across) { o[k].x = off_centre(o[k].x, scr_w); o[k].y = at + (k & 2 ? 0.5f : -0.5f); } else { o[k].y = off_centre(o[k].y, scr_h); o[k].x = at + (k & 2 ? 0.5f : -0.5f); }
        }
        static const uint8_t order[6] = { 0, 1, 2, 1, 3, 2 }; for (int k = 0; k < 6; k++) batch[nbatch++] = o[order[k]];
        return;
    }
    for (int i = 0; i < 3; i++) { vert_t *w = &batch[nbatch++]; *w = *v[i]; if (on[i]) { w->x = off_centre(w->x, scr_w); w->y = off_centre(w->y, scr_h); } }
}
static void add_tri(const vert_t *a, const vert_t *b, const vert_t *c, bool flip) {
    float area = (b->x - a->x) * (c->y - a->y) - (b->y - a->y) * (c->x - a->x);
    if (R(GS_R_MISC, 6, 1)) area = -area;      // y was already turned over: judge the PC's coordinates
    if (flip) area = -area;
    uint32_t cull = R(GS_R_MISC, 0, 2);
    rstats.tris++;
    if (area == 0 || (cull == 1 && area < 0) || (cull == 2 && area > 0)) { rstats.culled++; return; }
    if (centred) { add_centred(a, b, c); return; }
    if (nbatch + 3 > BATCH_MAX) flush();
    batch[nbatch++] = *a; batch[nbatch++] = *b; batch[nbatch++] = *c;
}

static void scales(uint32_t fmt, float *su, float *sv) {  // Glide counts 0-256 along the longer side
    int aspect = fmt >> 16 & 7;
    *su = *sv = 1 / 256.0f;
    if (aspect < 3) *sv *= (float)(1 << (3 - aspect));
    if (aspect > 3) *su *= (float)(1 << (aspect - 3));
}

// How the current state turns a corner from the stream into one for GL. It is the same for a whole command.
typedef struct { uint32_t flags, dmode; bool two, own, lower; float su, sv, su1, sv1, wscale, bias; } corner_t;
static corner_t corner_now(uint32_t flags, bool two, bool own_fogw) {
    corner_t k = { .flags = flags, .dmode = R(GS_R_DEPTH, 0, 4), .two = two, .own = own_fogw, .lower = R(GS_R_MISC, 6, 1) }; int bias = s16(reg[GS_R_DEPTH] >> 16);
    scales(reg[GS_R_TEXFORMAT], &k.su, &k.sv); scales(reg[GS_R_TEXFORMAT1], &k.su1, &k.sv1);
    k.wscale = bias > -4096 ? 1.0f / (1.0f + bias / 4096.0f) : 1.0f; k.bias = (float)bias; return k;
}
static inline const uint32_t *corner(const corner_t *k, const uint32_t *p, vert_t *o) {
    uint32_t c = 0xffffffff, flags = k->flags; float ooz = 0, s = 0, t = 0;
    o->x = s16(*p) / 16.0f; o->y = s16(*p >> 16) / 16.0f; if ((*p & 0xf000f) == 0x80008) centred = true;
    p++;
    if (k->lower) o->y = scr_h - o->y;
    o->oow = 1;
    if (flags & GS_V_COLOR) c = *p++;
    if (flags & GS_V_OOW) o->oow = clampf(f32(*p++), 1e-6f, 1e6f);
    if (flags & GS_V_OOZ) ooz = f32(*p++);
    o->fogw = k->own ? clampf(f32(*p++), 1e-6f, 1e6f) : o->oow;
    if (flags & GS_V_ST16) { s = s16(*p) / 16.0f * o->oow; t = s16(*p >> 16) / 16.0f * o->oow; p++; }
    if (flags & GS_V_STF) { s = f32(p[0]); t = f32(p[1]); p += 2; }
    o->s = s * k->su; o->t = t * k->sv;
    if (k->two && flags & GS_V_ST16) { s = s16(*p) / 16.0f * o->oow; t = s16(*p >> 16) / 16.0f * o->oow; p++; }
    if (k->two && flags & GS_V_STF) { s = f32(p[0]); t = f32(p[1]); p += 2; }
    o->s1 = s * k->su1; o->t1 = t * k->sv1;
    o->c[0] = c >> 16; o->c[1] = c >> 8; o->c[2] = c; o->c[3] = c >> 24;
    o->z = k->dmode == 1 ? (ooz + k->bias) / 65535.0f : k->dmode == 2 ? 1.0f - o->fogw * k->wscale : k->dmode == 3 ? ooz / 65535.0f : k->dmode == 4 ? 1.0f - o->fogw : 0;
    o->z = clampf(o->z, 0, 1);
    return p;
}
static void draw(uint32_t flags, const uint32_t *p, uint32_t len, bool two) {
    static vert_t v[65536];
    uint32_t size = 1 + !!(flags & GS_V_COLOR) + !!(flags & GS_V_OOW) + !!(flags & GS_V_OOZ) + !!(flags & GS_V_ST16) + (flags & GS_V_STF ? 2 : 0);
    if (two) size += !!(flags & GS_V_ST16) + (flags & GS_V_STF ? 2 : 0);
    if (len % size || (flags & 0xe0) > GS_P_POINTS) { rstats.bad++; return; }
    centred = false; int n = (int)(len / size); const corner_t k = corner_now(flags, two, false);
    for (int i = 0; i < n; i++) p = corner(&k, p, &v[i]);
    night_note(v, n, flags);
    uint32_t shape = flags & 0xe0;
    GLenum mode = shape == GS_P_LINES ? GL_LINES : shape == GS_P_POINTS ? GL_POINTS : GL_TRIANGLES;
    if (mode != batch_mode) { flush(); batch_mode = mode; }
    switch (shape) {
    case GS_P_LIST: for (int i = 0; i + 2 < n; i += 3) add_tri(&v[i], &v[i + 1], &v[i + 2], false); break;
    case GS_P_FAN: for (int i = 1; i + 1 < n; i++) add_tri(&v[0], &v[i], &v[i + 1], false); break;
    case GS_P_STRIP: for (int i = 0; i + 2 < n; i++) add_tri(&v[i], &v[i + 1], &v[i + 2], i & 1); break;
    default: {
        int step = shape == GS_P_LINES ? 2 : 1;
        for (int i = 0; i + step <= n; i += step) {
            if (nbatch + step > BATCH_MAX) flush();
            for (int k = 0; k < step; k++) { batch[nbatch] = v[i + k]; batch[nbatch].x += 0.5f; batch[nbatch++].y += 0.5f; }
        }
    } }
}

// Unpacks triangles and draws them. A corner that several share is worked out once. False if the bytes make no sense.
typedef struct { const uint8_t *p, *end; } bytes_t;
static uint32_t take(bytes_t *b, int n) {           // n bytes, lowest first. Past the end: zeros, and p goes past the end
    uint32_t v = 0;
    if (b->end - b->p >= n) for (int i = 0; i < n; i++) v |= (uint32_t)b->p[i] << (8 * i);
    b->p += n; return v;
}
static uint32_t get_pair(bytes_t *b, int code, uint32_t old) {
    if (code == 3) return take(b, 4);
    if (!code) return old;
    uint32_t v = take(b, code + 1); int bits = code == 1 ? 8 : 12, sh = 32 - bits;
    int x = (int32_t)(v << sh) >> sh, y = (int32_t)(v >> bits << sh) >> sh;
    return ((old + (uint32_t)x) & 0xffff) | ((old >> 16) + (uint32_t)y) << 16;
}
static uint32_t get_long(bytes_t *b, int code, uint32_t old) {
    if (code == 3) return take(b, 4);
    if (!code) return old;
    int sh = code == 1 ? 16 : 8;
    return old + (uint32_t)((int32_t)(take(b, code + 1) << sh) >> sh);
}
static uint32_t get_step(bytes_t *b, int code, uint32_t old) {       // GS_K_STEPS
    if (!code) return old;
    if (code == 3) return take(b, 3) << 10;
    int sh = code == 1 ? 24 : 16;
    return old + ((uint32_t)((int32_t)(take(b, code) << sh) >> sh) << 10);
}
// Night in GTA (lab.night): the picture's alpha, which the game does not use, holds how far away each pixel is.
static char name_[GS_NAME_MAX + 1];
static bool night_on(void) { return lab.night && views == 1 && !samples && !to_front && !making && night_game(name_); }
// Tomb Raider's torch (lab.torch) is drawn by the game's own shaders, with torch.h's lines in them while it shines
static bool torch_here(void) { return lab.torch && torch_game(name_); }
static bool torch_on(void) { return lab.torch && torch_lit() && torch_game(name_); }
static int kind_was;
static void torch_note(bool changed) { if (changed) { torch_t t = torch_now; torch_now = torch_was; flush(); torch_now = t; } torch_was = torch_now; kind_was = torch_kind(); }
// Its shadows (lab.torch == 2). A shadow can only be drawn once everything that casts one is known, so a frame's shapes are held until the frame is finished, or until the game
// does something other than drawing. Then the scene is drawn from the torch, only to know how far away things are, and after that as the game wanted it.
static frame_t held; static bool playing; static GLuint shade_tex, shot_tex; static uint32_t shade_age;
static bool hold_on(void) { return lab.torch == 2 && !playing && !making && !to_front && torch_game(name_); }
static bool shade_on(void) { return playing && shade_tex && shade_age == gl_age && torch_on(); }
static void hold(void) { keep_in(&held); held.b[held.nb - 1].kind = kind_was; nbatch = 0; }
static bool casts(const batch_t *b, bool shot) { return b->mode == GL_TRIANGLES && !b->flat && (b->reg[GS_R_BLEND] & 0xffff) == 0x0404 && torch_casts(b->kind, shot); }
static GLuint shade_fbo(int w, int h, GLuint *depth) {
    GLuint f, colour; glActiveTexture(GL_TEXTURE0); *depth = new_tex(0, 0, GL_RGBA, NULL, GL_NEAREST); glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT, w, h, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, NULL); colour = new_tex(w, h, GL_RGBA, NULL, GL_NEAREST);
    glGenFramebuffers(1, &f); glBindFramebuffer(GL_FRAMEBUFFER, f); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, colour, 0); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, *depth, 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) { fprintf(stderr, "no picture for the torch's shadows: drawn without\n"); *depth = 0; }
    return f;
}
static struct { GLuint prog; GLint key, see, at, x, y, z; } sm;
// What is seen from `at`, looking along z: x and y are right and up, as long as the picture is wide. Nothing nearer than `near`. see[]: which batches can be in it, or NULL for all
#define LARA_DEEP 56.0f
static void shade_view(const float *at, const float *x, const float *y, const float *z, float near, bool shot, const uint8_t *see, int face) {
    glUniform4f(sm.at, at[0], at[1], at[2], near); glUniform3fv(sm.x, 1, x); glUniform3fv(sm.y, 1, y); glUniform3fv(sm.z, 1, z);
    #define IN(i) (casts(&held.b[i], shot) && (!see || see[i] >> face & 1))
    for (int i = 0; i < held.nb;) {
        const batch_t *b = &held.b[i]; if (!IN(i)) { i++; continue; }
        // Leaves and railings have holes: pixels of the key colour. Tomb Raider switches that on for everything, so every texture has to be looked at
        uint32_t k = b->reg[GS_R_CHROMA]; bool her = !torch_casts(b->kind, false), holes = !her && k >> 24 & 1 && (b->reg[GS_R_COLORCOMBINE] >> 16 & 3) == 1; int first = b->first, n = 0;
        glUniform4f(sm.key, (float)(k >> 16 & 255) / 255, (float)(k >> 8 & 255) / 255, (float)(k & 255) / 255, holes);
        if (holes) { memcpy(reg, b->reg, sizeof b->reg); bind_texture(0); }
        for (; i < held.nb && IN(i) && torch_casts(held.b[i].kind, false) != her && (her || (held.b[i].reg[GS_R_CHROMA] == k && !memcmp(&held.b[i].reg[GS_R_TEXADDR], &b->reg[GS_R_TEXADDR], 12) && held.b[i].reg[GS_R_COLORCOMBINE] == b->reg[GS_R_COLORCOMBINE])); i++) n += held.b[i].n;
        // The game sends only the half of Lara that faces the camera. Drawn a few times, each a little farther away, she is as thick as she should be. She has no holes, so she goes in one piece
        if (!her) { glDrawArrays(GL_TRIANGLES, first, n); continue; }
        float l = 1 / sqrtf(at[0] * at[0] + at[1] * at[1] + at[2] * at[2]);
        for (int c = 0; c < 8; c++) { float m = 1 - LARA_DEEP / 7 * (float)c * l; glUniform4f(sm.at, at[0] * m, at[1] * m, at[2] * m, near); glDrawArrays(GL_TRIANGLES, first, n); }
        glUniform4f(sm.at, at[0], at[1], at[2], near);
    }
    #undef IN
}
static void shade_map(void) {
    static GLuint f, shot_f; static const char vs[] = TORCH_HEAD "uniform highp vec4 u_at; uniform highp vec3 u_x, u_y, u_z; attribute vec3 a_pos; attribute vec3 a_tex; varying highp vec3 v_tex;\n"
        "void main() { v_tex = a_tex; vec3 q = vec3(a_pos.xy * u_torch[0].x + u_torch[0].yz, 1.0) / a_tex.z - u_at.xyz; float z = dot(q, u_z); gl_Position = vec4(dot(q, u_x), dot(q, u_y), z - 2.0 * u_at.w, z); }\n";
    if (shade_age != gl_age) {
        const char *ext = (const char *)glGetString(GL_EXTENSIONS); shade_age = gl_age; shade_tex = 0;
        if (!strstr(ext, "GL_OES_depth_texture") && !strstr(ext, "GL_ARB_depth_texture")) { fprintf(stderr, "this GPU driver cannot do the torch's shadows: drawn without\n"); return; }
        f = shade_fbo(TORCH_MAP, TORCH_MAP, &shade_tex); shot_f = shade_fbo(3 * TORCH_MAP_GUN, 2 * TORCH_MAP_GUN, &shot_tex); if (!shot_tex) shade_tex = 0;
        if (!shade_tex) return;
        sm.prog = link_prog(vs, "precision highp float; varying highp vec3 v_tex; uniform sampler2D u_tex; uniform vec4 u_key;\n"
            "void main() { if (u_key.a > 0.0) { vec3 k = abs(texture2D(u_tex, v_tex.xy / v_tex.z).rgb - u_key.rgb); if (max(k.r, max(k.g, k.b)) < 0.002) discard; } gl_FragColor = vec4(1.0); }\n");
        glUseProgram(sm.prog); glUniform1i(glGetUniformLocation(sm.prog, "u_tex"), 0); sm.key = glGetUniformLocation(sm.prog, "u_key"); sm.see = glGetUniformLocation(sm.prog, "u_torch");
        sm.at = glGetUniformLocation(sm.prog, "u_at"); sm.x = glGetUniformLocation(sm.prog, "u_x"); sm.y = glGetUniformLocation(sm.prog, "u_y"); sm.z = glGetUniformLocation(sm.prog, "u_z");
    }
    if (!shade_tex) return;
    static uint32_t saved[GS_REGS]; memcpy(saved, reg, sizeof saved); const float (*t)[4] = (const float (*)[4])torch_now.v;
    glBindFramebuffer(GL_FRAMEBUFFER, f); glViewport(0, 0, TORCH_MAP, TORCH_MAP); glDisable(GL_SCISSOR_TEST); glDisable(GL_BLEND); glColorMask(0, 0, 0, 0); glDepthMask(1); glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LESS); glClearDepthf(1); glClear(GL_DEPTH_BUFFER_BIT);
    glUseProgram(sm.prog); glUniform4fv(sm.see, 6, t[0]); pointers(held.v); shade_view(t[1], t[3], t[4], t[2], TORCH_NEAR, false, NULL, 0);
    if (torch_flash()) {
        // Six ways from the gun. Most of the scene is in one or two of them, so first which: a batch is left out when all of it is beyond the same edge
        static uint8_t *see; static int room; float a[3][3], deep = LARA_DEEP / sqrtf(t[5][0] * t[5][0] + t[5][1] * t[5][1] + t[5][2] * t[5][2]);
        if (held.nb > room) { uint8_t *p = realloc(see, (size_t)held.nb * 2); if (!p) { fprintf(stderr, "out of memory\n"); exit(1); } see = p; room = held.nb * 2; }
        for (int k = 0; k < 3; k++) { a[0][k] = t[3][k] * TORCH_WIDE; a[1][k] = t[4][k] * TORCH_WIDE; a[2][k] = t[2][k]; }
        static const uint8_t way[3][3] = { { 0, 1, 2 }, { 2, 1, 0 }, { 0, 2, 1 } };          // what is right, up and ahead, as in TORCH_SHOT
        for (int i = 0; i < held.nb; i++) {
            const batch_t *b = &held.b[i]; see[i] = 0; if (!casts(b, true)) continue;
            uint8_t in[6] = { 0 }; int her = !torch_casts(b->kind, false);          // of Lara, the nearest copy and the farthest
            for (int c = b->first << her; c < (b->first + b->n) << her; c++) {
                const vert_t *v = &held.v[c >> her]; float z = 1 / v->oow, m = her && c & 1 ? 1 - deep : 1, q[3] = { (v->x * t[0][0] + t[0][1]) * z - t[5][0] * m, (v->y * t[0][0] + t[0][2]) * z - t[5][1] * m, z - t[5][2] * m }, d[3];
                for (int k = 0; k < 3; k++) d[k] = q[0] * a[k][0] + q[1] * a[k][1] + q[2] * a[k][2];
                for (int k = 0; k < 6; k++) { float x = d[way[k % 3][0]], y = d[way[k % 3][1]], w = k < 3 ? d[way[k % 3][2]] : -d[way[k % 3][2]]; in[k] |= (uint8_t)((w > 0) | (x < w) << 1 | (-x < w) << 2 | (y < w) << 3 | (-y < w) << 4); }
            }
            for (int k = 0; k < 6; k++) see[i] |= (uint8_t)((in[k] == 31) << k);
        }
        glBindFramebuffer(GL_FRAMEBUFFER, shot_f); glClear(GL_DEPTH_BUFFER_BIT);
        for (int k = 0; k < 6; k++) {
            float s = k < 3 ? 1 : -1; const float *z = a[way[k % 3][2]], ahead[3] = { z[0] * s, z[1] * s, z[2] * s };
            glViewport(k % 3 * TORCH_MAP_GUN, k / 3 * TORCH_MAP_GUN, TORCH_MAP_GUN, TORCH_MAP_GUN); shade_view(t[5], a[way[k % 3][0]], a[way[k % 3][1]], ahead, TORCH_NEAR_GUN, true, see, k);
        }
        glActiveTexture(GL_TEXTURE4); glBindTexture(GL_TEXTURE_2D, shot_tex);
    }
    memcpy(reg, saved, sizeof saved); known.all = false;
    glActiveTexture(GL_TEXTURE3); glBindTexture(GL_TEXTURE_2D, shade_tex); glActiveTexture(GL_TEXTURE0);
}
static void play_held(void) {
    static uint32_t saved[GS_REGS]; if (!held.nb) return;
    memcpy(saved, reg, sizeof saved); GLenum bm = batch_mode; int kind = torch_kind(); playing = true;
    if (torch_lit()) { torch_use(0); shade_map(); bind_draw(back); set_view(0); }
    for (int i = 0; i < held.nb; i++) {
        const batch_t *b = &held.b[i]; torch_use(b->kind);
        memcpy(reg, b->reg, sizeof b->reg); batch_mode = b->mode; nbatch = b->n; memcpy(batch, held.v + b->first, (size_t)nbatch * sizeof *batch); flush();
    }
    memcpy(reg, saved, sizeof saved); batch_mode = bm; nbatch = 0; held.nb = held.nv = 0; playing = false; torch_use(kind); torch_was = torch_now;
}
static void settle(void) { if (hold_on() || held.nb) { if (nbatch) hold(); play_held(); } }
static void night_note(const vert_t *v, int n, uint32_t flags) {
    if (torch_here()) torch_note(torch_shape(v, n, !(flags & (GS_V_COLOR | GS_V_ST16 | GS_V_STF)), (reg[GS_R_BLEND] & 0xffff) != 0x0404));
    if (!night_on()) return;
    uint32_t a = reg[GS_R_TEXADDR] & ~3u, f = reg[GS_R_TEXFORMAT]; int size = 256 >> (f >> 12 & 15); uint32_t len = (uint32_t)(size * size * 2); bool whole = (f & 15) == 0xb && (size == 64 || size == 128) && (f >> 16 & 7) == 3 && a + len <= GS_TEXMEM_TOTAL;
    uint32_t st = 0; if (whole) for (uint32_t p = a / PAGE; p <= (a + len - 1) / PAGE; p++) if (page_stamp[p] > st) st = page_stamp[p];
    float k = night_shape(v, n, whole ? (const uint16_t *)(texmem + a) : NULL, size, st, a);
    if (k != night_kind) { flush(); night_kind = k; }
}
// The night is drawn from fbo[i] into a picture of its own, and the two change places.
static void night_picture(int i) {
    static GLuint f, t; static uint32_t made, shape; static int w, h; int bw = pw, bh = ph;
    if (made != gl_age || w != bw || h != bh || shape != made_size) {
        if (made == gl_age && f) { glDeleteFramebuffers(1, &f); glDeleteTextures(1, &t); } else night_lost();
        made = gl_age; w = bw; h = bh; shape = made_size; t = new_tex(bw, bh, GL_RGBA, NULL, GL_NEAREST); glGenFramebuffers(1, &f); glBindFramebuffer(GL_FRAMEBUFFER, f);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t, 0); attach_depth();
    }
    night_frame(fb_tex[i], f, bw, bh, big);
    GLuint a = f; f = fbo[i]; fbo[i] = a; a = t; t = fb_tex[i]; fb_tex[i] = a; bind_draw(back ^ to_front); set_view(0);
}
static void add_tris(const vert_t *v, const uint16_t *at, int n) {
    if (batch_mode != GL_TRIANGLES) { flush(); batch_mode = GL_TRIANGLES; }
    for (int i = 0; i < n; i += 3) add_tri(&v[at[i]], &v[at[i + 1]], &v[at[i + 2]], false);
}
static float depth_line[2]; // GS_DEPTHLINE
// With GS_K_FROMW: the low bits of c are how the colour comes, and bits 3-2 = 2 that 3 is only a grey and an alpha
static uint32_t get_colour(bytes_t *b, uint32_t c, uint32_t old) {
    switch (c & 3) {
    case 1: return (old & 0xff000000) | take(b, 1) * 0x010101u;
    case 2: return (old & 0xff000000) | take(b, 3);
    case 3: if ((c >> 2 & 3) == 2) { uint32_t v = take(b, 2); return v >> 8 << 24 | (v & 255) * 0x010101u; } return take(b, 4);
    }
    return old;
}
static uint32_t on_line(uint32_t w) { union { float f; uint32_t u; } z = { .f = depth_line[0] + depth_line[1] * clampf(f32(w), 0, 1e6f) }; return isfinite(z.f) ? z.u : 0; }
// Settings the PC sent once (GS_SET), and going back to them in the middle of a command
static struct { uint8_t first, n; uint32_t v[3]; } sets[GS_SETS];
static bool only_texture(uint32_t first, const uint32_t *v, uint32_t n) {
    for (uint32_t i = 0; i < n; i++) if (reg[first + i] != v[i] && first + i - GS_R_TEXADDR > 2) return false;
    return true;
}
static void set_regs(uint32_t first, const uint32_t *v, uint32_t n) { if (memcmp(&reg[first], v, n * 4)) { if (only_texture(first, v, n)) flush_texture(); else flush(); memcpy(&reg[first], v, n * 4); } }
static bool use_set(uint32_t nr) {
    if (nr >= GS_SET_PALETTE) { nr -= GS_SET_PALETTE; if (nr >= 2 * GS_PALETTES) return false; set_palette(nr >= GS_PALETTES, kept_pals[nr % GS_PALETTES]); return true; }
    if (!sets[nr].n) return false;
    set_regs(sets[nr].first, sets[nr].v, sets[nr].n); return true;
}
static uint32_t moved(uint32_t st, uint32_t by) { return ((st + by) & 0xffff) | ((st >> 16) + (by >> 16)) << 16; }
static uint32_t gone(uint32_t to, uint32_t from) { return ((to - from) & 0xffff) | ((to >> 16) - (from >> 16)) << 16; }
static int pixels(bytes_t *b, uint32_t how) { return how == 3 ? (int8_t)take(b, 1) * 16 : how == 2 ? -16 : (int)how * 16; }
static bool draw_packed(uint32_t flags, const uint32_t *d, uint32_t len) {
    enum { MOST = 10, OUT = 3 * 1024, LINES = 400 };
    static uint32_t seen[GS_K_MAX + 1][MOST], line[3][MOST]; static vert_t done[GS_K_MAX + 1 + 3 * LINES]; static uint16_t out[OUT];
    uint16_t tri[3] = { 0 }; uint32_t f = flags & 31; bool two = flags & GS_K_TWO, own = flags & GS_K_FOGW, steps = flags & GS_K_STEPS; int nseen = 0, corners = 0, nout = 0;
    bool from_w = (f & GS_K_FROMW) == GS_K_FROMW;
    if (from_w) { if (!steps || !(f & GS_V_OOW)) return false; f &= ~(uint32_t)GS_V_STF; }
    if (steps && f & GS_V_STF) return false;
    const int at_w = 1 + !!(f & GS_V_COLOR), at_z = at_w + 1, at_own = at_z + !!(f & GS_V_OOZ), at_st = at_own + own;      // with from_w
    int st = f & GS_V_STF ? two ? 4 : 2 : f & GS_V_ST16 ? two ? 2 : 1 : 0, size = 1 + !!(f & GS_V_COLOR) + !!(f & GS_V_OOW) + !!(f & GS_V_OOZ) + own + st;
    corner_t k = corner_now(f, two, own); centred = false; int noted = 0, first = 0;      // first: new vertices before it are not seen again
    bytes_t b = { (const uint8_t *)d, (const uint8_t *)(d + len) };
    bool lined = false; int nline = 0; uint32_t move = 0;      // line[] holds the last line, and its corners are done[] after GS_K_MAX
    memset(seen[0], 0, sizeof seen[0]);              // seen[n] is new vertex n - 1; seen[0] is what the first one is compared with
    while (b.p < b.end && *b.p) {
        uint32_t one = take(&b, 1), join = one >> 6; int now;
        if ((one & 0x33) == 3) {                     // other settings
            if (join || corners % 3) return false;
            uint32_t nr = (one >> 2 & 3) << 8 | take(&b, 1); if (b.p > b.end) return false;
            if (nseen > noted) night_note(done + 1 + noted, nseen - noted, f);
            if (nline) night_note(done + GS_K_MAX + 1, nline, f);
            if (nout) add_tris(done, out, nout);
            nline = 0; lined = false;
            if (!use_set(nr)) rstats.bad++;          // the command that gave it was lost: the triangles are still worth drawing
            nout = corners = 0; first = noted = nseen; k = corner_now(f, two, own); centred = false; continue;
        }
        if ((one & 0x33) == 2 && !from_w) {          // a line one pixel wide
            if (corners != 3 || join > 1 || !(f & GS_V_ST16)) return false;
            if (!lined) { for (int i = 0; i < 3; i++) memcpy(line[i], seen[tri[i]], sizeof line[i]); lined = true; move = 0; }
            if (nline == 3 * LINES) { night_note(done + GS_K_MAX + 1, nline, f); add_tris(done, out, nout); nline = nout = 0; }
            const int at = size - 1 - two; uint32_t c = take(&b, 1), *v = line[0], st = line[1][at]; int along = join ? 0 : 16, across = 16 - along;
            int p = (v[0] >> along) + pixels(&b, c & 3), q = (line[2][0] >> along) + pixels(&b, c >> 2 & 3), x = (v[0] >> across) + 16;
            if (one >> 2 & 3) { uint32_t now = get_pair(&b, one >> 2 & 3, v[at]); move = gone(now, v[at]); v[at] = now; }
            else { if (c >> 7) move = 0; v[at] = moved(v[at], move); }
            switch (c >> 4 & 7) {
            case 0: st = moved(st, move); break;
            case 1: st = moved(st, (move & 0xffff0000) | (((take(&b, 1) ^ 128) - 128) & 0xffff)); break;
            case 2: st = moved(st, (move & 0xffff) | ((take(&b, 1) ^ 128) - 128) << 16); break;
            case 3: case 4: case 5: st = get_pair(&b, (c >> 4 & 7) - 2, st); break;
            default: return false;
            }
            if (b.p > b.end) return false;
            memcpy(line[1], v, sizeof line[1]); memcpy(line[2], v, sizeof line[2]); line[1][at] = line[2][at] = st;
            v[0] = (uint32_t)(x & 0xffff) << across | (uint32_t)(p & 0xffff) << along;
            line[1][0] = (uint32_t)((x + 16) & 0xffff) << across | (uint32_t)((join ? q : p) & 0xffff) << along;
            line[2][0] = (uint32_t)(x & 0xffff) << across | (uint32_t)(q & 0xffff) << along;
            for (int i = 0; i < 3; i++) { corner(&k, line[i], &done[GS_K_MAX + 1 + nline]); out[nout++] = (uint16_t)(GS_K_MAX + 1 + nline++); }
            if (nout == OUT) { night_note(done + GS_K_MAX + 1, nline, f); add_tris(done, out, nout); nline = nout = 0; }
            continue;
        }
        if (join && (corners != 3 || lined)) return false;
        lined = false;
        if (!(one >> 4 & 3)) {
            int back = (int)take(&b, 1);
            if (!back || back > nseen - first) return false;
            now = nseen + 1 - back;
            if (from_w && (one & 3) == 2) {
                if (nseen == GS_K_MAX) return false;
                uint32_t c = take(&b, 1), *v = seen[nseen + 1]; memcpy(v, seen[now], sizeof seen[0]); now = ++nseen;
                if (f & GS_V_COLOR) v[1] = get_colour(&b, c, v[1]);
                v[at_st] = get_pair(&b, one >> 2 & 3, v[at_st]); if (two) v[at_st + 1] = get_pair(&b, c >> 4 & 3, v[at_st + 1]);
                corner(&k, v, &done[now]);
            }
        } else if (from_w) {
            if (nseen == GS_K_MAX) return false;
            uint32_t c = take(&b, 1); const uint32_t *old = seen[nseen]; uint32_t *v = seen[now = ++nseen];
            v[0] = get_pair(&b, one >> 4 & 3, old[0]);
            if (f & GS_V_COLOR) v[1] = get_colour(&b, c, old[1]);
            v[at_w] = get_step(&b, one >> 2 & 3, old[at_w]);
            uint32_t whole = (c >> 2 & 3) == 3 ? take(&b, 4) : 0;
            if (own) v[at_own] = c >> 6 ? get_step(&b, c >> 6, old[at_own]) : v[at_w];
            if (f & GS_V_OOZ) v[at_z] = (c >> 2 & 3) == 3 ? whole : (c >> 2 & 3) == 1 ? old[at_z] : on_line(v[own ? at_own : at_w]);
            v[at_st] = get_pair(&b, one & 3, old[at_st]); if (two) v[at_st + 1] = get_pair(&b, c >> 4 & 3, old[at_st + 1]);
            corner(&k, v, &done[now]);
        } else {
            uint32_t c = f & (GS_V_COLOR | GS_V_OOZ) || two || own ? take(&b, 1) : 0; const uint32_t *old = seen[nseen]; int o = 1;
            if (nseen == GS_K_MAX) return false;
            uint32_t *v = seen[now = ++nseen];
            v[0] = get_pair(&b, one >> 4 & 3, old[0]);
            if (f & GS_V_COLOR) {
                int how = c & 3; v[1] = old[1]; o++;
                if (how == 1) v[1] = (old[1] & 0xff000000) | take(&b, 1) * 0x010101u; else if (how == 2) v[1] = (old[1] & 0xff000000) | take(&b, 3); else if (how == 3) v[1] = take(&b, 4);
            }
            if (f & GS_V_OOW) { v[o] = (steps ? get_step : get_long)(&b, one >> 2 & 3, old[o]); o++; }
            if (f & GS_V_OOZ) { v[o] = get_long(&b, c >> 2 & 3, old[o]); o++; }
            if (own) { v[o] = (steps ? get_step : get_long)(&b, c >> 6, old[o]); o++; }
            if (f & GS_V_ST16) { v[o] = !two && c & 0x20 ? (one & 1) * 0xff0u | (one >> 1 & 1) * 0xff00000u : get_pair(&b, one & 3, old[o]); o++; if (two) { v[o] = get_pair(&b, c >> 4 & 3, old[o]); o++; } }
            else while (o < size) v[o++] = take(&b, 4);
            corner(&k, v, &done[now]);
        }
        if (b.p > b.end) return false;
        if (join) {
            if (join == 2) { tri[0] = tri[1]; tri[1] = tri[2]; }
            if (join == 3) { tri[1] = tri[0]; tri[0] = tri[2]; }
            tri[2] = (uint16_t)now;
        } else { if (corners == 3) corners = 0; tri[corners++] = (uint16_t)now; }
        if (corners < 3) continue;
        memcpy(out + nout, tri, sizeof tri);
        if ((nout += 3) == OUT) { if (nline) night_note(done + GS_K_MAX + 1, nline, f); add_tris(done, out, nout); nout = nline = 0; }
    }
    if (nseen > noted) night_note(done + 1 + noted, nseen - noted, f);
    if (nline) night_note(done + GS_K_MAX + 1, nline, f);
    if (nout) add_tris(done, out, nout);
    return corners == 0 || corners == 3;
}

// Shapes the PC sent once (GS_SHAPE). They become ordinary triangles here, worked out as the PC's OpenGL layer does it, so everything after this treats them alike.
static struct { uint32_t first; uint8_t n, fan; } shapes[GS_SHAPE_NUMBERS]; static uint32_t nshapes, ncorners; static float model[GS_M_VALUES];
static struct { uint8_t at[4]; int16_t s, t; } shape_corner[GS_SHAPE_CORNERS]; static uint8_t shape_light[GS_SHAPE_CORNERS]; static float light_table[GS_LIGHT_TABLES][256]; static bool light_known[GS_LIGHT_TABLES];
typedef struct { float x, y, z, w, s, t, c; } clip_t;
static uint32_t nwalls;
static uint32_t spark_colour[256];                      // see GS_SPARKS
static void forget_shapes(void) { memset(sets, 0, sizeof sets); nshapes = ncorners = nwalls = 0; memset(model, 0, sizeof model); memset(spark_colour, 0, sizeof spark_colour); memset(light_table, 0, sizeof light_table); memset(light_known, 0, sizeof light_known); }
static bool keep_lights(const uint32_t *p, uint32_t len) {
    if (len != 1 + GS_NORMALS || p[0] >= GS_LIGHT_TABLES) return false;
    for (int i = 0; i < GS_NORMALS; i++) { float v = f32(p[1 + i]); light_table[p[0]][i] = isfinite(v) ? clampf(v, -1e6f, 1e6f) : 0; }
    return light_known[p[0]] = true;
}
// Shapes and walls are numbered from 0, one after another. If a block was lost on its way, only what was in it is left out, not all that comes after it.
#define GAP(nr, table, count, size, empty) if ((nr) != count && (nr) < (size)) { rstats.bad++; if ((nr) < count) { count = 0; empty; } while (count < (nr)) { table[count].n = 0; table[count++].first = 0; } }
static bool keep_shape(const uint32_t *p, uint32_t len) {
    uint32_t nr = p[0] & ~(uint32_t)GS_SHAPE_FAN, n = len / 2;
    if (!nr) nshapes = ncorners = 0;
    if (!(len & 1) || n < 3 || n > GS_SHAPE_MOST || nr >= GS_SHAPE_NUMBERS) return false;
    GAP(nr, shapes, nshapes, GS_SHAPE_NUMBERS, ncorners = 0)
    if (ncorners + n > GS_SHAPE_CORNERS) return false;
    shapes[nr].first = ncorners; shapes[nr].n = (uint8_t)n; shapes[nr].fan = p[0] >> 31; nshapes++; p++;
    for (uint32_t i = 0; i < n; i++, p += 2, ncorners++) {
        for (int k = 0; k < 4; k++) shape_corner[ncorners].at[k] = (uint8_t)(p[0] >> 8 * k);
        shape_corner[ncorners].s = s16(p[1]); shape_corner[ncorners].t = s16(p[1] >> 16); shape_light[ncorners] = 255;
    }
    return true;
}
static inline float beyond(const clip_t *p, int k) { return k == 0 ? p->z + p->w : k == 1 ? p->w + p->x : k == 2 ? p->w - p->x : k == 3 ? p->w + p->y : p->w - p->y; }
static inline int nearest(float v) { v += 0.5f; int i = (int)v; return i - ((float)i > v); }    // floorf, lrintf and fmaxf are calls into the library on the Pi
static inline float above_0(float w) { return w > 1e-6f ? w : 1e-6f; }
// On which sides of the view: bit k is set unless beyond(k) >= 0
#define SIDES(x, y, z, w) (uint8_t)((!((z) + (w) >= 0)) | (!((w) + (x) >= 0)) << 1 | (!((w) - (x) >= 0)) << 2 | (!((w) + (y) >= 0)) << 3 | (!((w) - (y) >= 0)) << 4)
typedef struct { int x, y; } spot_t;                                                  // on the screen, in sixteenths of a pixel, as the PC sends it
static inline spot_t spot(const clip_t *p) {
    const float *m = model; float w = 1 / above_0(p->w);
    return (spot_t){ nearest(clampf(m[0] + p->x * w * m[1], -2000, 2000) * 16), nearest(clampf(m[2] - p->y * w * m[3], -2000, 2000) * 16) };
}
static void finish(const corner_t *k, const clip_t *p, spot_t at, vert_t *o) {        // the rest, for corners of triangles that can be seen
    union { float f; uint32_t u; } d = { .f = model[4] / above_0(p->w) }; uint32_t v[4];
    v[0] = (uint32_t)(at.x & 0xffff) | (uint32_t)at.y << 16; v[1] = 0xff000000u | (uint32_t)nearest(clampf(p->c, 0, 255)) * 0x010101u;
    v[2] = GS_STEP(d.u) << 10; v[3] = ((uint32_t)nearest(clampf(p->s, -32768, 32767)) & 0xffff) | (uint32_t)nearest(clampf(p->t, -32768, 32767)) << 16;
    corner(k, v, o);
}
static bool faces_us(spot_t a, spot_t b, spot_t c, uint32_t cull) {                   // as Glide's culling, from the PC's own coordinates
    int area = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
    if (area && !(cull == 1 && area < 0) && !(cull == 2 && area > 0)) return true;
    rstats.tris++; rstats.culled++; return false;
}
static void clipped(const corner_t *k, const clip_t *const *in, int sides, uint32_t cull) {
    clip_t room[2][3 + 5], *a = room[0], *o; vert_t v[3 + 5]; spot_t at[3 + 5]; int n = 3;
    for (int i = 0; i < 3; i++) a[i] = *in[i];
    for (int e = 0; e < 5; e++) if (sides >> e & 1) {
        int m = 0; const clip_t *s = &a[n - 1]; float ds = beyond(s, e); o = a == room[0] ? room[1] : room[0];
        for (int i = 0; i < n; i++) {
            const clip_t *p = &a[i]; float dp = beyond(p, e);
            if ((dp >= 0) != (ds >= 0) && m < 8) { float f = ds / (ds - dp); for (int j = 0; j < 7; j++) (&o[m].x)[j] = (&s->x)[j] + f * ((&p->x)[j] - (&s->x)[j]); m++; }
            if (dp >= 0 && m < 8) o[m++] = *p;
            s = p; ds = dp;
        }
        a = o; n = m; if (n < 3) return;
    }
    for (int i = 0; i < n; i++) { at[i] = spot(&a[i]); finish(k, &a[i], at[i], &v[i]); }
    for (int i = 1; i + 1 < n; i++) if (faces_us(at[0], at[i], at[i + 1], cull)) add_tri(&v[0], &v[i], &v[i + 1], false);
}
static bool draw_shapes(uint32_t flags, const uint32_t *p, uint32_t len) {
    uint32_t nr = p[0] & 0xffff, end = nr + (p[0] >> 16), cull = flags & 3, n = 0; const uint8_t *light = (const uint8_t *)(p + 1);
    if (end > nshapes || end == nr) return false;
    for (uint32_t i = nr; i < end; i++) n += shapes[i].n;
    if (flags & GS_SHAPES_LIT ? len != 3 : flags & GS_SHAPES_SAME ? len != 1 : len != 1 + (n + 3) / 4) return false;
    if (flags & GS_SHAPES_LIT) {
        const float by = f32(p[2]); if (p[1] >= GS_LIGHT_TABLES || !isfinite(by)) return false;
        const float *t = light_table[p[1]]; uint32_t at = shapes[nr].first;
        if (!light_known[p[1]]) rstats.bad++;                                       // lost on its way: as light as last time
        else for (uint32_t i = 0; i < n; i++, at++) { float l = t[shape_corner[at].at[3]] * by; shape_light[at] = (uint8_t)nearest(l > 0 ? l < 255 ? l : 255 : 0); }
    } else if (len > 1) memcpy(shape_light + shapes[nr].first, light, n);
    if (cull == 3) return true;
    const corner_t k = corner_now(GS_V_COLOR | GS_V_OOW | GS_V_ST16, false, false); const float *m = model + GS_M_MATRIX; centred = false;
    if (batch_mode != GL_TRIANGLES) { flush(); batch_mode = GL_TRIANGLES; }
    for (; nr < end; nr++) {
        static clip_t c[GS_SHAPE_MOST]; static vert_t v[GS_SHAPE_MOST]; static spot_t on[GS_SHAPE_MOST]; uint8_t out[GS_SHAPE_MOST]; int count = shapes[nr].n; uint32_t at = shapes[nr].first;
        for (int i = 0; i < count; i++, at++) {
            float x = shape_corner[at].at[0], y = shape_corner[at].at[1], z = shape_corner[at].at[2];
            c[i] = (clip_t){ m[0] * x + m[4] * y + m[8] * z + m[12], m[1] * x + m[5] * y + m[9] * z + m[13], m[2] * x + m[6] * y + m[10] * z + m[14],
                m[3] * x + m[7] * y + m[11] * z + m[15], shape_corner[at].s, shape_corner[at].t, shape_light[at] };
            out[i] = SIDES(c[i].x, c[i].y, c[i].z, c[i].w);
            if (!out[i]) { on[i] = spot(&c[i]); out[i] = 0x80; }
        }
        for (int i = 0; i + 2 < count; i++) {
            int a = shapes[nr].fan ? 0 : i + (i & 1), b = shapes[nr].fan ? i + 1 : i + 1 - (i & 1), d = i + 2;
            if (out[a] & out[b] & out[d] & 0x1f) continue;
            int any = (out[a] | out[b] | out[d]) & 0x1f;
            if (any) { const clip_t *in[3] = { &c[a], &c[b], &c[d] }; clipped(&k, in, any, cull); continue; }
            if (!faces_us(on[a], on[b], on[d], cull)) continue;
            for (int j = 0, q[3] = { a, b, d }; j < 3; j++) if (out[q[j]] & 0x80) { finish(&k, &c[q[j]], on[q[j]], &v[q[j]]); out[q[j]] = 0; }
            add_tri(&v[a], &v[b], &v[d], false);
        }
    }
    return true;
}

// Walls the PC sent once (GS_WALL): flat polygons with exact corners and up to two textures.
static struct { uint32_t first; uint8_t n, two; float by[2]; } walls[GS_WALL_NUMBERS]; static uint32_t nwall_floats; static float wall_floats[GS_WALL_FLOATS];
typedef struct { float x, y, z, w, st[4]; } wclip_t;
static bool keep_wall(const uint32_t *p, uint32_t len) {
    bool two = p[0] >> 31; uint32_t nr = p[0] & 0x7fffffffu, size = two ? 7 : 5, n = --len / size;
    if (!nr) nwalls = nwall_floats = 0;
    if (len % size || n < 3 || n > GS_WALL_MOST || nr >= GS_WALL_NUMBERS) return false;
    GAP(nr, walls, nwalls, GS_WALL_NUMBERS, nwall_floats = 0)
    if (nwall_floats + len > GS_WALL_FLOATS) return false;
    float *o = wall_floats + nwall_floats;
    for (uint32_t i = 0; i < len; i++) { float v = f32(p[i + 1]); o[i] = isfinite(v) ? clampf(v, -1e6f, 1e6f) : 0; }
    // Far from 0, s and t lose digits on the GPU. A texture looks the same a whole number of times 256 further on.
    walls[nr].by[0] = walls[nr].by[1] = 0;
    for (uint32_t k = 3; k < size; k++) if (fabsf(o[k]) > 2048) { float by = floorf(o[k] / 256) * 256; if (k < 5) walls[nr].by[k - 3] = by; for (uint32_t i = 0; i < n; i++) o[i * size + k] -= by; }
    walls[nr].first = nwall_floats; walls[nr].n = (uint8_t)n; walls[nr].two = two; nwalls++; nwall_floats += len; return true;
}
static inline float past(const wclip_t *p, int k) { return k == 0 ? p->z + p->w : k == 1 ? p->w + p->x : k == 2 ? p->w - p->x : k == 3 ? p->w + p->y : p->w - p->y; }
static bool draw_walls(uint32_t flags, const uint32_t *p, uint32_t len, bool flows) {
    const float *m = model + GS_M_MATRIX; uint32_t cull = flags & 3;
    corner_t one = corner_now(GS_V_OOW | GS_V_STF, false, false), both = corner_now(GS_V_OOW | GS_V_STF, true, false); centred = false;
    if (batch_mode != GL_TRIANGLES) { flush(); batch_mode = GL_TRIANGLES; }
    float phase = 0, eye[3] = { 0 }; const uint32_t how = flows ? 0 : flags & (GS_WALLS_WAVE | GS_WALLS_WATER | GS_WALLS_SKY); const bool wave = how == GS_WALLS_WAVE, water = how == GS_WALLS_WATER, sky = how == GS_WALLS_SKY;
    if (how) {
        if (!wave && !water && !sky) return false;
        if (len < (sky ? 5u : 2u)) return false;
        for (int i = 0; sky && i < 3; i++) { eye[i] = f32(*p++); len--; if (!isfinite(eye[i])) return false; }
        phase = f32(*p++); len--; if (!isfinite(phase)) return false;
    }
    for (uint32_t i = 0; i < 2 * len; i++) {             // for flows, i counts halves as well
        static wclip_t room[2][GS_WALL_MOST + 5]; static vert_t v[GS_WALL_MOST + 5]; static spot_t at[GS_WALL_MOST + 5];
        uint32_t nr = p[i / 2] >> (i & 1 ? 16 : 0) & 0xffff; if (nr == GS_WALL_NONE && i == 2 * len - 1) break;
        if (!flows && nr >> 14 == GS_WALL_SET >> 14) {
            if (!use_set(nr & 0x3fff)) rstats.bad++;
            one = corner_now(GS_V_OOW | GS_V_STF, false, false); both = corner_now(GS_V_OOW | GS_V_STF, true, false); continue;
        }
        if (nr >= nwalls || !walls[nr].n) { if (flows) return false; rstats.bad++; continue; }      // it was lost on its way
        if (flows) {
            const uint32_t *st = p + i / 2 + 1, c = walls[nr].n; float *o = wall_floats + walls[nr].first;
            if (walls[nr].two || i / 2 + 1 + c > len) return false;
            for (uint32_t j = 0; j < c; j++, o += 5) { o[3] = s16(st[j]) / 16.0f; o[4] = s16(st[j] >> 16) / 16.0f; }
            i += 2 * c + 1;
        }
        if ((water || sky) && walls[nr].two) return false;
        int n = walls[nr].n, two = walls[nr].two, all = 31, any = 0; const float *f = wall_floats + walls[nr].first; wclip_t *a = room[0];
        for (int j = 0; j < n; j++, f += two ? 7 : 5) {
            wclip_t *c = &a[j]; float x = f[0], y = f[1], z = f[2]; int out = 0;
            if (wave) { float d = 8 * sinf(z * 0.05f + phase), e = sinf(y * 0.05f + phase); y += d * sinf(x * 0.05f + phase); x += d * e; }
            c->x = m[0] * x + m[4] * y + m[8] * z + m[12]; c->y = m[1] * x + m[5] * y + m[9] * z + m[13];
            c->z = m[2] * x + m[6] * y + m[10] * z + m[14]; c->w = m[3] * x + m[7] * y + m[11] * z + m[15];
            c->st[0] = f[3]; c->st[1] = f[4];
            if (water) { c->st[0] += 32 * sinf((f[4] + walls[nr].by[1]) * 0.03125f + phase); c->st[1] += 32 * sinf((f[3] + walls[nr].by[0]) * 0.03125f + phase); }
            else if (sky) { float d = f[0] - eye[0], e = f[1] - eye[1], h = (f[2] - eye[2]) * 3, l = 756 / sqrtf(d * d + e * e + h * h + 1e-6f); c->st[0] = phase + d * l; c->st[1] = phase + e * l; }
            c->st[2] = two ? f[5] : 0; c->st[3] = two ? f[6] : 0;
            out = SIDES(c->x, c->y, c->z, c->w);
            all &= out; any |= out;
        }
        if (all) continue;
        const int parts = wave && any ? n - 2 : 1; static wclip_t whole[GS_WALL_MOST]; if (parts > 1) memcpy(whole, a, (size_t)n * sizeof *a);
        for (int part = 0; part < parts; part++) {       // one that wobbles is not flat, so its triangles are cut one by one
        if (parts > 1) { a = room[0]; n = 3; a[0] = whole[0]; a[1] = whole[part + 1]; a[2] = whole[part + 2]; }
        for (int e = 0; e < 5 && n >= 3; e++) if (any >> e & 1) {
            wclip_t *o = a == room[0] ? room[1] : room[0]; const wclip_t *s = &a[n - 1]; float ds = past(s, e); int k = 0;
            for (int j = 0; j < n; j++) {
                const wclip_t *q = &a[j]; float dq = past(q, e);
                if ((dq >= 0) != (ds >= 0) && k < GS_WALL_MOST + 5) { float g = ds / (ds - dq); for (int h = 0; h < 8; h++) (&o[k].x)[h] = (&s->x)[h] + g * ((&q->x)[h] - (&s->x)[h]); k++; }
                if (dq >= 0 && k < GS_WALL_MOST + 5) o[k++] = *q;
                s = q; ds = dq;
            }
            a = o; n = k;
        }
        if (n < 3) continue;
        for (int j = 0; j < n; j++) {
            float w = 1 / above_0(a[j].w); union { float f; uint32_t u; } d = { .f = model[4] * w }, t; uint32_t c[6];
            at[j] = (spot_t){ nearest(clampf(model[0] + a[j].x * w * model[1], -2000, 2000) * 16), nearest(clampf(model[2] - a[j].y * w * model[3], -2000, 2000) * 16) };
            c[0] = (uint32_t)(at[j].x & 0xffff) | (uint32_t)at[j].y << 16; c[1] = d.u = GS_STEP(d.u) << 10;
            for (int h = 0; h < 4; h++) { t.f = a[j].st[h] * clampf(d.f, 1e-6f, 1e6f); c[2 + h] = t.u; }
            corner(two ? &both : &one, c, &v[j]);
        }
        for (int j = 1; j + 1 < n; j++) if (faces_us(at[0], at[j], at[j + 1], cull)) add_tri(&v[0], &v[j], &v[j + 1], false);
        }
    }
    return true;
}

// Quake's particles (GS_SPARKS).
static bool draw_sparks(uint32_t flags, const uint32_t *p, uint32_t len) {
    if (len < 3 || !(len & 1)) return false;
    const corner_t k = corner_now(GS_V_COLOR | GS_V_OOW | GS_V_ST16, false, false); centred = false;
    if (batch_mode != GL_TRIANGLES) { flush(); batch_mode = GL_TRIANGLES; }
    for (uint32_t i = 3; i < len; i += 2) {
        uint32_t size = p[i + 1] & 255, colour = p[i + 1] >> 8 & 255, oow = GS_SPARK_OOW | p[i + 1] >> 16 << 11; vert_t v[3];
        if (!size) { spark_colour[colour] = p[i]; continue; }
        int x = s16(p[i]), y = s16(p[i] >> 16), by = (int)size * 2;
        for (int j = 0; j < 3; j++) {
            int cx = j == 2 ? flags & GS_SPARK_LEFT ? x - by : x + by : x, cy = j == 1 ? flags & GS_SPARK_DOWN ? y + by : y - by : y;
            const uint32_t c[4] = { ((uint32_t)cx & 0xffff) | (uint32_t)cy << 16, spark_colour[colour], oow, p[j] }; corner(&k, c, &v[j]);
        }
        add_tri(&v[0], &v[1], &v[2], false);
    }
    return true;
}

// ---------------------------------------------------------------- set-up and decoding
static GLuint new_tex(int w, int h, GLenum fmt, const void *px, GLenum filter) {
    GLuint t; glGenTextures(1, &t); glBindTexture(GL_TEXTURE_2D, t);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    if (w) glTexImage2D(GL_TEXTURE_2D, 0, fmt, w, h, 0, fmt, GL_UNSIGNED_BYTE, px);
    return t;
}

static void make_objects(void);
static void attach_depth(void) {
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, fb_depth);
    if (has_stencil) glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_STENCIL_ATTACHMENT, GL_RENDERBUFFER, fb_depth);
    if (depth_tex) { glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, depth_tex, 0); if (has_stencil) glFramebufferTexture2D(GL_FRAMEBUFFER, GL_STENCIL_ATTACHMENT, GL_TEXTURE_2D, depth_tex, 0); }
}
static uint32_t shape_now(void) { return (look & (GS_LOOK_PUT(7, GS_LOOK_AA) | ANY_SIZE)) | (uint32_t)(lab.ao > 0) << 31 | (uint32_t)(lab.bump || lab.detail || lab.torch) << 30 | (uint32_t)want_steps() << 29; }
static uint32_t game_look; static bool forced;     // what the game's settings file asked for, and whether the web page has the last word
static void new_context(unsigned f) {          // everything in the old one is gone
    out_fbo = f; for (int i = 0; i < TEXTURES; i++) texs[i].used = false;
    tex_bytes = 0; depth_tex = steps_tex = 0; memset(shaders, 0, sizeof shaders); post_lost(); make_objects();
}
static void set_size(int w, int h) {
    uint32_t shape = shape_now();
    if (w != scr_w || h != scr_h || shape != made_look) {
        if (scr_w) {
            glDeleteFramebuffers(2, fbo); glDeleteTextures(2, fb_tex); glDeleteRenderbuffers(1, &fb_depth);
            if (samples == 2) { glDeleteFramebuffers(2, ms_fbo); glDeleteRenderbuffers(2, ms_col); }
        }
        scr_w = w; scr_h = h; made_look = shape; made_size++; samples = 0; views = 1; big = 1;
        GLint most = 0; glGetIntegerv(GL_MAX_TEXTURE_SIZE, &most);
        bool fits = w * 2 <= most && h * 2 <= most;
        unsigned size = LOOK(GS_LOOK_SIZE); bool twice = size == 3 || (!size && LOOK(GS_LOOK_DOUBLE)); int lines = size == 1 ? 600 : size == 2 ? 768 : 0;
        if (LOOK(GS_LOOK_AA) == 3 && fits) views = 4; else if (twice && fits) big = 2; else if (lines > h && w * lines / h <= most) big = (float)lines / (float)h;
        pw = at(w); ph = at(h);
        if ((LOOK(GS_LOOK_AA) == 3 || twice) && !fits) fprintf(stderr, "%dx%d is too large to draw at twice the size\n", w, h);
        if (LOOK(GS_LOOK_AA) == 2) {
            bool fresh; unsigned f = out_fbo;
            samples = output_samples(&fresh, &f);
            if (fresh) new_context(f);
            if (!samples) fprintf(stderr, "this GPU driver has no multisampling: drawn without\n");
        }
        if ((lab.ao || lab.bump || lab.detail || lab.torch) && !strstr((const char *)glGetString(GL_EXTENSIONS), "GL_OES_standard_derivatives") && !output_desktop()) {
            unsigned f = out_fbo;
            if (output_go_desktop(&f)) new_context(f); else fprintf(stderr, "this GPU driver cannot do bump mapping, detail textures, the torch or ambient occlusion\n");
        }
        int bw = BUF_W, bh = BUF_H;
        const char *ext = (const char *)glGetString(GL_EXTENSIONS);
        void (*rb)(GLenum, GLsizei, GLenum, GLsizei, GLsizei) = NULL; void (*attach)(GLenum, GLenum, GLenum, GLuint, GLint, GLsizei) = NULL;
        if (samples == 1) { *(void **)&rb = output_proc("glRenderbufferStorageMultisampleEXT"); *(void **)&attach = output_proc("glFramebufferTexture2DMultisampleEXT"); }
        if (samples == 2) { *(void **)&rb = output_proc("glRenderbufferStorageMultisampleEXT"); *(void **)&blit_fb = output_proc("glBlitFramebufferEXT"); }
        if (samples && (!rb || (samples == 1 ? !attach : !blit_fb))) { fprintf(stderr, "multisampling functions are missing: drawn without\n"); samples = 0; }
        glActiveTexture(GL_TEXTURE0);
        glGenRenderbuffers(1, &fb_depth); glBindRenderbuffer(GL_RENDERBUFFER, fb_depth);
        has_stencil = strstr(ext, "GL_OES_packed_depth_stencil") || strstr(ext, "GL_EXT_packed_depth_stencil");
        GLenum df = has_stencil ? GL_DEPTH24_STENCIL8_OES : strstr(ext, "GL_OES_depth24") ? GL_DEPTH_COMPONENT24_OES : GL_DEPTH_COMPONENT16;
        if (depth_tex) { glDeleteTextures(1, &depth_tex); depth_tex = 0; }
        if (((lab.ao && views == 1) || want_steps()) && !samples && (strstr(ext, "GL_OES_depth_texture") || strstr(ext, "GL_ARB_depth_texture"))) { depth_tex = new_tex(0, 0, GL_RGBA, NULL, GL_NEAREST); if (has_stencil) glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_STENCIL_OES, bw, bh, 0, GL_DEPTH_STENCIL_OES, GL_UNSIGNED_INT_24_8_OES, NULL); else glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT, bw, bh, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, NULL); }
        else if (lab.ao) fprintf(stderr, "ambient occlusion does not work with multisampling or the T-buffer: drawn without\n");
        if (samples) rb(GL_RENDERBUFFER, 4, df, bw, bh); else glRenderbufferStorage(GL_RENDERBUFFER, df, bw, bh);
        glGenFramebuffers(2, fbo);
        if (samples == 2) { glGenFramebuffers(2, ms_fbo); glGenRenderbuffers(2, ms_col); }
        for (int i = 0; i < 2; i++) {
            fb_tex[i] = new_tex(bw, bh, GL_RGBA, NULL, GL_NEAREST);
            glBindFramebuffer(GL_FRAMEBUFFER, fbo[i]);
            if (samples == 1) attach(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, fb_tex[i], 0, 4);
            else glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, fb_tex[i], 0);
            if (samples == 2) {
                if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) fprintf(stderr, "frame buffer %d is not complete\n", i);
                glBindRenderbuffer(GL_RENDERBUFFER, ms_col[i]); rb(GL_RENDERBUFFER, 4, GL_RGBA8_OES, bw, bh);
                glBindFramebuffer(GL_FRAMEBUFFER, ms_fbo[i]); glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, ms_col[i]);
            }
            attach_depth();
            if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) fprintf(stderr, "frame buffer %d is not complete\n", i);
        }
    }
    glDisable(GL_SCISSOR_TEST); glColorMask(1, 1, 1, 1); glDepthMask(1); glClearColor(0, 0, 0, 1); glClearDepthf(1);
    for (int i = 0; i < 2; i++) { bind_draw(i); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT); }
    post_forget();
    back = 1; depth_is_w = false; to_front = front_drawn = false; bind_draw(back); set_view(0);
}

static void hello(int w, int h) {
    memset(reg, 0, sizeof reg);
    reg[GS_R_COLORCOMBINE] = reg[GS_R_ALPHACOMBINE] = 1;                 // the vertex colour
    reg[GS_R_TEXCOMBINE] = 1 | 1 << 16;                                  // the texture as it is
    reg[GS_R_BLEND] = 0x0404; reg[GS_R_ALPHATEST] = 7; reg[GS_R_DEPTH] = 7 << 4;
    reg[GS_R_CLIPMAX] = (uint32_t)w | (uint32_t)h << 16;
    reg[GS_R_CONSTCOLOR] = 0xffffffff; reg[GS_R_LFB] = 255u << 16; reg[GS_R_MISC] = 1 << 4;
    reg[GS_R_TEXFORMAT] = reg[GS_R_TEXFORMAT1] = 0xa | 3 << 16;
    gamma_ = 1; nbatch = placed = 0; finished = false;
    // Texture memory stays: POD loads its textures, then opens the display again.
    for (int i = 0; i < TEXTURES; i++) if (texs[i].used) tex_free(&texs[i]);
    memset(shades_of, 0, sizeof shades_of);
    game_look = render_default_look; if (!forced) look = game_look;
    set_size(w, h);
    session = true;
}

// Payload dwords each command needs, or -1 if it varies.
answer_fn render_answer;
// Makes picture i readable at the game's own size.
static void plain(int i) {
    resolve(i);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo[i]);
    if (views == 1 && big == 1) return;
    static GLuint t, f; static int w, h; static uint32_t made;
    if (!f || made != gl_age) { t = new_tex(0, 0, GL_RGBA, NULL, GL_NEAREST); glGenFramebuffers(1, &f); w = 0; made = gl_age; }
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, t);
    if (w != scr_w || h != scr_h) glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w = scr_w, h = scr_h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glBindFramebuffer(GL_FRAMEBUFFER, f); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t, 0);
    glViewport(0, 0, w, h);
    // The first of the T-buffer's pictures is close enough to compare with what the game drew itself.
    if (views > 1) { glViewport(0, 0, w * 2, h * 2); quad(fb_tex[i], -1, -1, 1, 1, 0, 1, false, 1, false, 0); } else quad(fb_tex[i], -1, -1, 1, 1, 0, 1, true, 1, false, 0);
}
static void read_back(int front, int x, int y, int w, int h) {
    static uint8_t rgba[1024 * 768 * 4]; static uint32_t out[1024 * 768 / 2 + 1];
    if (w < 1 || h < 1 || x + w > scr_w || y + h > scr_h || w * h > 1024 * 768) { rstats.bad++; return; }
    if (!render_answer) return;
    flush();
    plain(front ? back ^ 1 : back);
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    glReadPixels(x, y, w, h, GL_RGBA, GL_UNSIGNED_BYTE, rgba);        // row 0 is the top line
    bind_draw(back ^ to_front); set_view(0);
    int n = w * h;
    out[n / 2] = 0;
    for (int i = 0; i < n; i++) {
        const uint8_t *p = rgba + i * 4; uint32_t c = (uint32_t)(p[0] >> 3) << 11 | (uint32_t)(p[1] >> 2) << 5 | p[2] >> 3;
        if (i & 1) out[i / 2] |= c << 16; else out[i / 2] = c;
    }
    render_answer(out, (uint32_t)(n + 1) / 2);
}

const char *render_name(void) { return name_; }
// What show() does to each colour, for pictures that do not go to the monitor
void render_light(uint8_t to[256]) {
    static uint8_t light[256]; static float was; if (was != gamma_) { was = gamma_; for (int i = 0; i < 256; i++) light[i] = (uint8_t)(powf((float)i / 255, 1 / was) * 255 + 0.5f); }
    memcpy(to, light, sizeof light);
}
static int want_len(uint32_t op) {
    switch (op) {
    case GS_HELLO: return 3; case GS_SWAP: return 1; case GS_CLEAR: case GS_DEPTHLINE: case GS_READ: return 2; case GS_PALAGAIN: return 1; case GS_COPY: return 3;
    case GS_NCC: return 12; case GS_FOGTABLE: return 16; case GS_GAMMA: case GS_TARGET: return 1;
    }
    return -1;
}

static void command(uint32_t hdr, const uint32_t *p) {
    uint32_t what = hdr >> 24; if (what != GS_STATE && what != GS_SET && what >> 2 != GS_USE >> 2 && what != GS_TRIS && what != GS_TRIS2 && what != GS_PACKED && what != GS_DEPTHLINE && what != GS_SWAP && what != GS_SHAPE && what != GS_MODEL && what != GS_SHAPES && what != GS_LIGHTS && what != GS_WALL && what != GS_WALLS && what != GS_FLOWS && what != GS_SPARKS) settle();
    uint32_t op = hdr >> 24, flags = hdr >> 16 & 0xff, len = hdr & 0xffff;
    if (op != GS_HELLO && !session) return;
    int want = want_len(op);
    if (want >= 0 && (uint32_t)want != len) { rstats.bad++; return; }
    switch (op) {
    case GS_HELLO: {
        int w = p[2] & 0xffff, h = p[2] >> 16;
        if (p[0] != GS_MAGIC || p[1] != GS_VERSION || w < 1 || h < 1 || w > MAX_SIZE || h > MAX_SIZE) {
            fprintf(stderr, "HELLO not understood: magic %08x, version %u, %dx%d\n", p[0], p[1], w, h);
            rstats.bad++; session = false; return;
        }
        forget_shapes(); depth_line[0] = depth_line[1] = 0; name_[0] = 0; torch_new(); torch_was = torch_now; hello(w, h); if (render_speed) render_speed(-1); if (render_intro) render_intro(-1);
        break; }
    case GS_SWAP:
        if (hold_on()) { if (nbatch) hold(); torch_size(scr_w, scr_h); torch_frame(); torch_was = torch_now; kind_was = torch_kind(); }
        settle(); flush();
        if (night_on()) night_picture(back);
        if (torch_here() && lab.torch != 2) { torch_size(scr_w, scr_h); torch_frame(); torch_was = torch_now; }
        steps_tex = 0; if (want_steps()) { if (depth_tex) take_steps(back); else { bind_draw(back); depth_to_alpha(); } }
        if (lab.ao && !ao_done && deep >= 8) ao();
        ao_done = false; deep = 0;
        back ^= 1; rstats.swaps++; frame_no++;
        if (lab.between && views == 1 && !samples) {      // fbo[back] is now the picture before this one
            const frame_t *b = &kept[kept_now], *a = &kept[(kept_now + (lab.between == 2 ? 1 : 2)) % 3];
            GLuint last = fb_tex[back];
            if (lab.between == 2) {                       // the one before the last is no longer there: keep copies
                static int o; static GLuint exact[2]; static int ew, eh; if (ew != pw || eh != ph || !exact[0]) { ew = pw; eh = ph; for (int i = 0; i < 2; i++) exact[i] = new_tex(ew, eh, GL_RGBA, NULL, GL_NEAREST); }
                o ^= 1; last = exact[o]; glBindFramebuffer(GL_FRAMEBUFFER, fbo[back]); glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, exact[o ^ 1]); glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, ew, eh);
            }
            if (a->nb && b->nb) { middle(a, b, last); if (lab_middle) lab_middle(rstats.swaps); if (lab.between == 1) { show_middle = true; show(1, false); show_middle = false; } }
            kept_now = (kept_now + 1) % 3; kept[kept_now].nb = kept[kept_now].nv = 0;
        }
        show(p[0] > 8 ? 8 : (int)p[0], true);
        trim_textures(); sheet_judge(); sheet_fill();
        break;
    case GS_LOOK:
        if (!len) { rstats.bad++; return; }
        game_look = p[0];
        if (!forced && p[0] != look) { flush(); look = p[0]; set_size(scr_w, scr_h); }
        break;
    case GS_SPEED: if (!len) rstats.bad++; else if (render_speed) { flush(); render_speed((int)p[0]); known.all = false; } break;
    case GS_INTRO: if (!len || !p[0] || p[0] > 2) rstats.bad++; else if (render_intro) render_intro((int)p[0]); break;
    case GS_CLEAR: clear_buf(p[0], p[1]); front_drawn |= to_front; break;
    case GS_STATE:
        if (flags + len > GS_REGS) { rstats.bad++; return; }
        set_regs(flags, p, len); break;
    case GS_USE: case GS_USE + 1: case GS_USE + 2: case GS_USE + 3: if (len || !use_set((op - GS_USE) << 8 | flags)) rstats.bad++; break;
    case GS_SET:
        if (len < 2 || len > 4 || p[0] >= GS_SETS || flags + len - 1 > GS_REGS) { rstats.bad++; return; }
        sets[p[0]].first = (uint8_t)flags; sets[p[0]].n = (uint8_t)(len - 1); memcpy(sets[p[0]].v, p + 1, (len - 1) * 4); set_regs(flags, p + 1, len - 1); break;
    case GS_TRIS: case GS_TRIS2: draw(flags, p, len, op == GS_TRIS2); front_drawn |= to_front; break;
    case GS_PACKED: if (!draw_packed(flags, p, len)) rstats.bad++;
        front_drawn |= to_front; break;
    case GS_DEPTHLINE: for (int i = 0; i < 2; i++) { float v = f32(p[i]); depth_line[i] = isfinite(v) ? v : 0; } break;
    case GS_SHAPE: if (!len || !keep_shape(p, len)) rstats.bad++; break;
    case GS_MODEL:
        if (!len || flags + len > GS_M_VALUES) { rstats.bad++; return; }
        for (uint32_t i = 0; i < len; i++) { float f = f32(p[i]); model[flags + i] = isfinite(f) ? f : 0; }
        break;
    case GS_WALL: if (!len || !keep_wall(p, len)) rstats.bad++; break;
    case GS_WALLS: if (!len || !draw_walls(flags, p, len, false)) rstats.bad++;
        front_drawn |= to_front; break;
    case GS_FLOWS: if (!len || !draw_walls(flags, p, len, true)) rstats.bad++;
        front_drawn |= to_front; break;
    case GS_SPARKS: if (!draw_sparks(flags, p, len)) rstats.bad++;
        front_drawn |= to_front; break;
    case GS_LIGHTS: if (!keep_lights(p, len)) rstats.bad++; break;
    case GS_SHAPES: if (!len || !draw_shapes(flags, p, len)) rstats.bad++;
        front_drawn |= to_front; break;
    case GS_TEXMEM: {
        if (!len) { rstats.bad++; return; }
        uint32_t a = p[0], n = (len - 1) * 4;
        if (a & 3 || a > GS_TEXMEM_TOTAL || n > GS_TEXMEM_TOTAL - a) { rstats.bad++; return; }
        if (!n) return;
        flush();
        memcpy(texmem + a, p + 1, n);
        mem_stamp++;
        for (uint32_t i = a / PAGE; i <= (a + n - 1) / PAGE; i++) page_stamp[i] = mem_stamp;
        break; }
    case GS_PALETTE:
        if (len != (flags & GS_PAL_KEEP ? 257 : 256) || (flags & GS_PAL_KEEP && p[0] >= GS_PALETTES)) { rstats.bad++; return; }
        if (flags & GS_PAL_KEEP) { memcpy(kept_pals[p[0]], p + 1, sizeof kept_pals[0]); p++; }
        set_palette(flags & 1, p);
        break;
    case GS_PALAGAIN: if (p[0] >= GS_PALETTES) rstats.bad++; else set_palette(flags & 1, kept_pals[p[0]]); break;
    case GS_NCC: if (memcmp(nccs[flags & 1], p, sizeof nccs[0])) { flush(); memcpy(nccs[flags & 1], p, sizeof nccs[0]); ncc_id[flags & 1] = content_id(p, 12); table_stamp++; } break;
    case GS_FOGTABLE:
        flush(); glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, fog_tex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_ALPHA, 64, 1, 0, GL_ALPHA, GL_UNSIGNED_BYTE, p);
        glActiveTexture(GL_TEXTURE0);
        break;
    case GS_LFB: if (len < 3) rstats.bad++; else if (torch_here()) torch_note(torch_picture((int)(p[1] & 0xffff), (int)(p[1] >> 16))), lfb_write(flags, p, len, false); else lfb_write(flags, p, len, false); break;
    case GS_LFBAGAIN: if (len != 4) rstats.bad++; else lfb_write(flags, p, len, true); break;
    case GS_READ: read_back(flags & 1, p[0] & 0xffff, p[0] >> 16, p[1] & 0xffff, p[1] >> 16); break;
    case GS_COPY: {
        int x = p[0] & 0xffff, y = p[0] >> 16, w = p[1] & 0xffff, h = p[1] >> 16, dx = p[2] & 0xffff, dy = p[2] >> 16, from = flags & 1 ? back ^ 1 : back;
        if (x + w > scr_w || dx + w > scr_w || y + h > scr_h || dy + h > scr_h || !w || !h) { rstats.bad++; break; }
        flush();
        if (samples) {                         // the other picture is not only its texture: draw the piece into it
            resolve(from); bind_draw(from ^ 1); set_view(0);
            float sx = 2.0f / (float)scr_w, sy = 2.0f / (float)scr_h, u = 1.0f / (float)scr_w, v = 1.0f / (float)scr_h;
            vert_t q[4]; for (int i = 0; i < 4; i++) { int a = i & 1 ? w : 0, b = i & 2 ? h : 0; q[i] = (vert_t){ .x = (dx + a) * sx - 1, .y = (dy + b) * sy - 1, .s = (x + a) * u, .t = (y + b) * v, .oow = 1, .fogw = 1 }; }
            quad(fb_tex[from], 0, 0, 0, 0, 0, 0, false, 1, false, 0);     // sets everything up, and draws nothing
            pointers(q); glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        } else {
            glBindFramebuffer(GL_FRAMEBUFFER, fbo[from]);
            glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, fb_tex[from ^ 1]);
            for (int i = 0; i < views; i++) { int ox = i & 1 ? scr_w : 0, oy = i & 2 ? scr_h : 0; glCopyTexSubImage2D(GL_TEXTURE_2D, 0, at(dx) + ox, at(dy) + oy, at(x) + ox, at(y) + oy, copy_span(x, w, dx, pw), copy_span(y, h, dy, ph)); }     // rows are stored top first
        }
        bind_draw(back ^ to_front); set_view(0);
        if (!(flags & 1)) { front_drawn = true; if (flags & 2) show(0, false); }
        break; }
    case GS_NAME: {
        uint32_t n = 0; for (; n < len * 4 && n < GS_NAME_MAX; n++) { char c = (char)(p[n / 4] >> n % 4 * 8); if (!c) break; name_[n] = (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || strchr(" ._-@~!()'&+", c) ? c : '_'; }      // it ends up on a web page
        name_[n] = 0; if (!n) rstats.bad++;
        break; }
    case GS_GAMMA: gamma_ = clampf(f32(p[0]), 0.1f, 10.0f); break;
    case GS_TARGET:
        flush();
        to_front = p[0] & 1;
        if (!to_front && front_drawn) show(0, false);
        bind_draw(back ^ to_front);
        break;
    default: rstats.unknown++;
    }
}

static int kind_of(uint32_t op) {              // for rstats.kind. -1: settings and the like
    switch (op) {
    case GS_TRIS: case GS_TRIS2: case GS_PACKED: case GS_DEPTHLINE: case GS_SHAPE: case GS_MODEL: case GS_SHAPES: case GS_LIGHTS: case GS_WALL: case GS_WALLS: case GS_FLOWS: case GS_SPARKS: return 0;
    case GS_TEXMEM: case GS_PALETTE: case GS_PALAGAIN: case GS_NCC: return 1;
    case GS_LFB: case GS_LFBAGAIN: case GS_COPY: return 2;
    }
    return -1;
}
static void run(uint32_t hdr, const uint32_t *p) {
    int k = kind_of(hdr >> 24); if (k >= 0) rstats.kind[k] += (hdr & 0xffff) + 1;
    command(hdr, p); uint32_t op = hdr >> 24;
    if (op != GS_STATE && op != GS_SET && op >> 2 != GS_USE >> 2 && op != GS_TRIS && op != GS_TRIS2 && op != GS_PACKED && op != GS_DEPTHLINE && op != GS_SHAPE && op != GS_MODEL && op != GS_SHAPES && op != GS_LIGHTS && op != GS_WALL && op != GS_WALLS && op != GS_FLOWS && op != GS_SPARKS && op != GS_TEXMEM && op != GS_PALETTE && op != GS_PALAGAIN) known.all = false;
}
static uint32_t cur_hdr, cur_got, cur_len, cur[65536];
static bool in_cmd;

uint32_t render_missing(void) { return in_cmd ? cur_len - cur_got : 0; }
void render_reset(void) { in_cmd = false; session = false; nbatch = placed = 0; }

void render_feed(const uint32_t *w, size_t n) {
    rstats.dwords += n;
    while (n) {
        if (!in_cmd) {
            cur_hdr = *w++; n--;
            if (!cur_hdr) continue;
            cur_len = cur_hdr & 0xffff; cur_got = 0; in_cmd = true;
            if (n >= cur_len) { run(cur_hdr, w); w += cur_len; n -= cur_len; in_cmd = false; continue; }
        }
        size_t take = cur_len - cur_got;
        if (take > n) take = n;
        memcpy(cur + cur_got, w, take * 4);
        cur_got += (uint32_t)take; w += take; n -= take;
        if (cur_got == cur_len) { in_cmd = false; run(cur_hdr, cur); }
    }
}

uint32_t render_look(void) { return look; }
void render_change(uint32_t l, bool force, bool lab_too) {
    static uint8_t px[1024 * 1024 * 4]; int w, h;
    if (!session) { forced = force; if (force) look = l; return; }
    settle(); flush(); known.all = false; forced = force; look = force ? l : game_look;
    if (lab_too) { for (int i = 0; i < 3; i++) kept[i].nb = kept[i].nv = 0;
        for (int i = 0; i < TEXTURES; i++) texs[i].stamp = ~0ull, texs[i].checked = 0; }
    if (shape_now() == made_look) { post_forget(); return; }
    // New buffers. Games do not draw everything every time (Quake's status bar), so what was there goes into the new ones.
    uint32_t t = look; look = 0; finished = false; bool have = render_read_front(px, &w, &h); look = t;
    set_size(scr_w, scr_h);
    if (have) { glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, lfb_tex); glPixelStorei(GL_UNPACK_ALIGNMENT, 4); glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
        for (int i = 0; i < 2; i++) { bind_draw(i); for (int k = 0; k < views; k++) { set_view(k); quad(lfb_tex, -1, -1, 1, 1, 0, 1, true, 1, false, 0); } } bind_draw(back); set_view(0); }
}
unsigned render_out_fbo(void) { return out_fbo; }
void render_out(int w, int h) { out_w = w; out_h = h; }
bool render_wants(int *w, int *h) {
    if (!session) return false;
    int x = scr_w, y = scr_h; if (LOOK(GS_LOOK_SIZE) && big > 1) { x = pw; y = ph; }
    if (x <= *w && y <= *h) return false;                      // small ones are enlarged to the size it started with
    *w = x; *h = y; return true;
}
void render_pause(void) { if (session && front_drawn && !in_cmd) { settle(); flush(); show(0, false); } }

bool render_read_front(uint8_t *px, int *w, int *h) {
    *w = scr_w; *h = scr_h;
    if (!scr_w) return false;
    if (finished) { glBindFramebuffer(GL_FRAMEBUFFER, post_fbo()); *w = fin_w; *h = fin_h; }
    else if (LOOK(GS_LOOK_SIZE) && big > 1 && pw * ph <= READ_MOST) { resolve(back ^ 1); glBindFramebuffer(GL_FRAMEBUFFER, fbo[back ^ 1]); *w = pw; *h = ph; }
    else plain(back ^ 1);
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    glReadPixels(0, 0, *w, *h, GL_RGBA, GL_UNSIGNED_BYTE, px); // row 0 is the top line
    bind_draw(back ^ to_front); set_view(0);
    return true;
}

static void make_objects(void) {
    gl_age++; sheet_empty();
    blit_prog = link_prog(vs_blit, fs_blit); blit_gamma = glGetUniformLocation(blit_prog, "u_gamma");
    static const uint32_t white = 0xffffffff; static const uint8_t nofog[64];
    glActiveTexture(GL_TEXTURE1); fog_tex = new_tex(64, 1, GL_ALPHA, nofog, GL_LINEAR);
    glActiveTexture(GL_TEXTURE0); white_tex = new_tex(1, 1, GL_RGBA, &white, GL_NEAREST);
    lfb_tex = new_tex(0, 0, GL_RGBA, NULL, GL_NEAREST);
    glEnableVertexAttribArray(A_POS); glEnableVertexAttribArray(A_COL); glEnableVertexAttribArray(A_TEX); glEnableVertexAttribArray(A_TEX1);
    glDisable(GL_CULL_FACE); glDisable(GL_DITHER);
}
bool render_init(int ow, int oh, unsigned ofbo, present_fn present) {
    out_w = ow; out_h = oh; out_fbo = ofbo; present_cb = present;
    GLint range[2], prec = 0;
    glGetShaderPrecisionFormat(GL_FRAGMENT_SHADER, GL_HIGH_FLOAT, range, &prec);
    if (prec < 16) { fprintf(stderr, "this GPU has no highp fragment floats\n"); return false; }
    make_objects();
    return glGetError() == GL_NO_ERROR;
}
