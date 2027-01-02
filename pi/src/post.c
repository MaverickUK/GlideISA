#define _GNU_SOURCE
#include "badge.h"
#include "post.h"
#include "lab.h"
#include <GLES2/gl2.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "glide_stream.h"

typedef struct { GLuint tex, fbo; int w, h; } target_t;
static target_t work[2], small[2], done;
static int now_;                                         // work[now_] is the newest
static bool have_last;
static GLuint mix_prog, bright_prog, blur_prog, bits_prog, out_prog, stats_tex, badge_tex[2], old_prog, old_lut;
static unsigned old_style;
static uint32_t mix_key = ~0u, out_key = ~0u;

void post_forget(void) { have_last = false; }
void post_lost(void) {
    memset(work, 0, sizeof work); memset(small, 0, sizeof small); memset(&done, 0, sizeof done);
    mix_prog = bright_prog = blur_prog = bits_prog = out_prog = stats_tex = badge_tex[0] = badge_tex[1] = 0; mix_key = out_key = ~0u; have_last = false; old_prog = old_lut = 0;
}
bool post_wanted(uint32_t l) {
    unsigned aa = GS_LOOK_GET(l, GS_LOOK_AA);
    return aa == 1 || aa == 3 || GS_LOOK_GET(l, GS_LOOK_DOUBLE) || GS_LOOK_GET(l, GS_LOOK_SIZE) || GS_LOOK_GET(l, GS_LOOK_16BIT) || GS_LOOK_GET(l, GS_LOOK_BLUR) || GS_LOOK_GET(l, GS_LOOK_DOF)
        || GS_LOOK_GET(l, GS_LOOK_STYLE) || GS_LOOK_GET(l, GS_LOOK_BLOOM) || GS_LOOK_GET(l, GS_LOOK_VIB);
}
unsigned post_fbo(void) { return done.fbo; }

static void target(target_t *t, int w, int h) {
    if (t->w != w || t->h != h) {
        if (!t->tex) { glGenTextures(1, &t->tex); glGenFramebuffers(1, &t->fbo); }
        glBindTexture(GL_TEXTURE_2D, t->tex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glBindFramebuffer(GL_FRAMEBUFFER, t->fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t->tex, 0);
        t->w = w; t->h = h;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, t->fbo); glViewport(0, 0, w, h);
}
static void input(int unit, GLuint tex, bool smooth) {
    glActiveTexture(GL_TEXTURE0 + (GLenum)unit); glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, smooth ? GL_LINEAR : GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, smooth ? GL_LINEAR : GL_NEAREST);
}
static void u1i(GLuint p, const char *n, int v) { glUniform1i(glGetUniformLocation(p, n), v); }
static void u1f(GLuint p, const char *n, float v) { glUniform1f(glGetUniformLocation(p, n), v); }
static void u2f(GLuint p, const char *n, float a, float b) { glUniform2f(glGetUniformLocation(p, n), a, b); }

static const char vs[] = "attribute vec3 a_pos; attribute vec3 a_tex; varying highp vec2 v_uv;\nvoid main() { gl_Position = vec4(a_pos, 1.0); v_uv = a_tex.xy; }\n";
#define HEAD "precision highp float; varying highp vec2 v_uv; uniform sampler2D u_tex; uniform vec2 u_px;\n"
// One pixel of the picture. The T-buffer's four are the quarters of a texture: the mean of the four is the picture.
#define SRC "vec4 src(vec2 p) {\n" \
    "#ifdef FOUR\n" \
    " vec2 q = clamp(p, u_px * 0.5, 1.0 - u_px * 0.5) * 0.5;\n" \
    " return 0.25 * (texture2D(u_tex, q) + texture2D(u_tex, q + vec2(0.5, 0.0)) + texture2D(u_tex, q + vec2(0.0, 0.5)) + texture2D(u_tex, q + vec2(0.5)));\n" \
    "#else\n return texture2D(u_tex, p);\n#endif\n}\n"

static const char fs_mix[] = HEAD "uniform sampler2D u_last, u_glow; uniform float u_blur, u_bloom, u_vib, u_dof;\n" SRC
    "float luma(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }\n"
    "void main() {\n vec4 c = src(v_uv);\n"
    "#ifdef FXAA\n"
    // Find an edge from the brightness of the corners, then blend along it.
    " { float a = luma(src(v_uv + u_px * vec2(-1.0, -1.0)).rgb), b = luma(src(v_uv + u_px * vec2(1.0, -1.0)).rgb), d = luma(src(v_uv + u_px * vec2(-1.0, 1.0)).rgb), e = luma(src(v_uv + u_px).rgb), m = luma(c.rgb);\n"
    "  float lo = min(m, min(min(a, b), min(d, e))), hi = max(m, max(max(a, b), max(d, e)));\n"
    "  if (hi - lo > max(0.04, hi * 0.125)) {\n"
    "   vec2 dir = vec2((d + e) - (a + b), (a + d) - (b + e));\n"
    "   float damp = max((a + b + d + e) * 0.03125, 0.0078125);\n"
    "   dir = clamp(dir / (min(abs(dir.x), abs(dir.y)) + damp), -8.0, 8.0) * u_px;\n"
    "   vec3 near = 0.5 * (src(v_uv - dir * 0.16667).rgb + src(v_uv + dir * 0.16667).rgb);\n"
    "   vec3 far = near * 0.5 + 0.25 * (src(v_uv - dir * 0.5).rgb + src(v_uv + dir * 0.5).rgb);\n"
    "   float l = luma(far); c.rgb = l < lo || l > hi ? near : far;\n  } }\n"
    "#endif\n"
    "#ifdef DOF\n"
    // Alpha holds the distance: 24 steps, and two of them are twice as far. What is in the middle of the screen is sharp.
    " { float mid = min(min(src(vec2(0.5)).a, src(vec2(0.46, 0.5)).a), min(src(vec2(0.54, 0.5)).a, src(vec2(0.5, 0.54)).a));\n"
    "  float r = clamp(abs(c.a - mid) * 12.0 - 0.3, 0.0, 3.0) * u_dof; vec3 sum = c.rgb; float n = 1.0;\n"
    "  if (r > 0.4) for (int i = 0; i < 12; i++) {\n"
    "   float t = float(i) * 2.39996, k = sqrt((float(i) + 0.7) / 12.0) * r; vec2 p = v_uv + vec2(cos(t), sin(t)) * k * u_px; vec4 s = src(p);\n"
    "   float w = step(0.35 * r, clamp(abs(s.a - mid) * 12.0 - 0.3, 0.0, 3.0) * u_dof); sum += s.rgb * w; n += w; }\n"          // sharp things do not smear into blurred ones
    "  c.rgb = sum / n; }\n"
    "#endif\n"
    "#ifdef BLOOM\n c.rgb = min(c.rgb + texture2D(u_glow, v_uv).rgb * u_bloom, 1.0);\n#endif\n"
    "#ifdef VIB\n { float l = luma(c.rgb); c.rgb = clamp(l + (c.rgb - l) * u_vib, 0.0, 1.0); }\n#endif\n"
    // Cel shading: a few flat bands of each colour, and ink where the brightness or the distance jumps.
    "#if STYLE == 4\n { vec2 d = u_px; vec4 n = src(v_uv - vec2(0.0, d.y)), s = src(v_uv + vec2(0.0, d.y)), w = src(v_uv - vec2(d.x, 0.0)), e = src(v_uv + vec2(d.x, 0.0));\n"
    "  float ink = smoothstep(0.16, 0.34, length(vec2(luma(e.rgb) - luma(w.rgb), luma(s.rgb) - luma(n.rgb))));\n"
    "  ink = max(ink, step(0.12, max(abs(e.a - w.a), abs(s.a - n.a))));\n"
    "  c.rgb = (c.rgb * 2.0 + n.rgb + s.rgb + w.rgb + e.rgb) / 6.0;\n"                         // or grainy textures become dots
    "  float top = max(c.r, max(c.g, c.b)), band = (floor(top * 4.0) + 0.75) / 4.0; c.rgb = clamp(luma(c.rgb) + (c.rgb - luma(c.rgb)) * 1.35, 0.0, 1.0) * min(band, 1.0) / max(top, 0.02);\n"
    "  c.rgb = clamp(c.rgb, 0.0, 1.0) * (1.0 - ink); }\n"
    "#elif STYLE == 1\n c.rgb = vec3(luma(c.rgb));\n#elif STYLE == 2\n c.rgb = luma(c.rgb) * vec3(0.25, 1.0, 0.35);\n#elif STYLE == 3\n c.rgb = luma(c.rgb) * vec3(1.0, 0.7, 0.15);\n#endif\n"
    "#ifdef BLUR\n c.rgb = mix(c.rgb, texture2D(u_last, v_uv).rgb, u_blur);\n#endif\n"
    " gl_FragColor = vec4(c.rgb, 1.0);\n}\n";
static const char fs_bright[] = HEAD SRC
    "void main() { vec3 c = 0.25 * (src(v_uv + u_px * vec2(-1.0, -1.0)).rgb + src(v_uv + u_px * vec2(1.0, -1.0)).rgb + src(v_uv + u_px * vec2(-1.0, 1.0)).rgb + src(v_uv + u_px).rgb);\n"
    " gl_FragColor = vec4(c * clamp((max(c.r, max(c.g, c.b)) * 0.6 + min(c.r, min(c.g, c.b)) * 0.4 - 0.7) * 3.3, 0.0, 1.0), 1.0); }\n";
static const char fs_blur[] = HEAD "uniform vec2 u_dir;\n"
    "void main() { vec3 c = texture2D(u_tex, v_uv).rgb * 0.18; for (int i = 1; i < 6; i++) { float w = 0.16 - float(i) * 0.026; vec2 d = u_dir * (float(i) * 1.6);\n"
    " c += (texture2D(u_tex, v_uv + d).rgb + texture2D(u_tex, v_uv - d).rgb) * w; } gl_FragColor = vec4(c, 1.0); }\n";
// A Voodoo keeps 5, 6 and 5 bits of each colour. It adds a small pattern first, so that shades in between become dots.
// Two passes: the first gives each pixel its 16-bit colour, kept exactly as whole steps in 8 bits. The second is the filter on the way to the monitor.
static const char fs_16bit[] = HEAD
    "void main() {\n vec3 v = floor(texture2D(u_tex, v_uv).rgb * 255.0 + 0.5);\n"
    "#ifdef DITHER\n"
    " vec2 q = mod(floor(v_uv / u_px), 4.0), hi = floor(q * 0.5), lo = q - hi * 2.0;\n"
    " float d = 8.0 * abs(lo.x - lo.y) + 4.0 * lo.y + 2.0 * abs(hi.x - hi.y) + hi.y;\n"
    " v = floor((vec3(2.0, 4.0, 2.0) * v - floor(v / 16.0) + floor(v / vec3(128.0, 64.0, 128.0)) + d) / 16.0);\n"
    "#else\n v = floor(v / vec3(8.0, 4.0, 8.0));\n#endif\n"
    "#if OUT == 0\n gl_FragColor = vec4(v / vec3(31.0, 63.0, 31.0), 1.0);\n"
    "#else\n gl_FragColor = vec4(v * vec3(8.0, 4.0, 8.0) / 255.0, 1.0);\n#endif\n}\n";
// Neighbours that are within a step or so are averaged in.
static const char fs_out[] = HEAD
    "void take(inout vec3 sum, inout vec3 n, vec3 c, vec2 by) { vec3 o = texture2D(u_tex, v_uv + by * u_px).rgb, w = step(abs(o - c), vec3(12.0, 10.0, 12.0) / 255.0); sum += o * w; n += w; }\n"
    "void main() {\n vec3 c = texture2D(u_tex, v_uv).rgb, sum = c, n = vec3(1.0);\n"
    "#if OUT == 1\n take(sum, n, c, vec2(-1.0, 0.0)); take(sum, n, c, vec2(1.0, 0.0)); take(sum, n, c, vec2(2.0, 0.0));\n#endif\n"
    "#if OUT == 2\n take(sum, n, c, vec2(1.0, 0.0)); take(sum, n, c, vec2(0.0, 1.0)); take(sum, n, c, vec2(1.0));\n#endif\n"
    " gl_FragColor = vec4(sum / n * 255.0 / vec3(248.0, 252.0, 248.0), 1.0);\n}\n";

static GLuint build(const char *defs, const char *fs) { static char s[9000]; snprintf(s, sizeof s, "%s%s", defs, fs); return post_program(vs, s); }

// VGA, EGA and CGA: bigger pixels for the last two, a pattern of dots, and then the nearest colour that card had. u_lut has it for 32 steps of red, green and blue.
static const char fs_old[] = HEAD "uniform sampler2D u_lut; uniform vec2 u_cells; uniform float u_dots, u_lift, u_strong;\n"
    "void main() {\n vec2 cell = floor(v_uv * u_cells), q = mod(cell, 4.0), hi = floor(q * 0.5), lo = q - hi * 2.0;\n"
    " float d = 8.0 * abs(lo.x - lo.y) + 4.0 * lo.y + 2.0 * abs(hi.x - hi.y) + hi.y;\n"
    " vec3 c = texture2D(u_tex, (cell + 0.5) / u_cells).rgb;\n"
    " c = pow(clamp(mix(vec3(dot(c, vec3(0.3, 0.59, 0.11))), c, u_strong), 0.0, 1.0), vec3(u_lift)) + (d / 15.0 - 0.5) * u_dots;\n"
    " c = floor(clamp(c, 0.0, 1.0) * 31.0 + 0.5);\n"
    " gl_FragColor = vec4(texture2D(u_lut, vec2((c.b * 32.0 + c.r + 0.5) / 1024.0, (c.g + 0.5) / 32.0)).rgb, 1.0);\n}\n";
enum { VGA = 5, EGA, CGA };
static int old_palette(unsigned style, uint8_t pal[256][3]) {
    static const uint8_t cga[4][3] = { { 0, 0, 0 }, { 85, 255, 255 }, { 255, 85, 255 }, { 255, 255, 255 } };
    int n = 0;
    if (style == CGA) { memcpy(pal, cga, sizeof cga); return 4; }
    if (style == EGA) { for (n = 0; n < 16; n++) for (int c = 0; c < 3; c++) pal[n][c] = (uint8_t)((n >> (2 - c) & 1) * 170 + (n >> 3) * 85); pal[6][1] = 85; return 16; }       // number 6 was brown, not dark yellow
    // A game chose its own 256, mostly ramps from dark to light. This is one set for all: 16 greys, then 12 hues, each pale and strong, in 10 steps. The card had 6 bits for each of red, green and blue.
    for (; n < 16; n++) pal[n][0] = pal[n][1] = pal[n][2] = (uint8_t)((n * 63 + 7) / 15 * 255 / 63);
    for (int hue = 0; hue < 12; hue++) for (int strong = 0; strong < 2; strong++) for (int k = 1; k <= 10; k++, n++) {
        float top = powf((float)k / 10, 1.35f), sat = strong ? 0.9f : 0.35f;
        for (int c = 0; c < 3; c++) {
            float away = fabsf(fmodf((float)hue / 2 + (float)(c * 4) + 3, 6) - 3) - 1, full = away < 0 ? 0 : away > 1 ? 1 : away;      // how much of this one is in the hue
            pal[n][c] = (uint8_t)((int)(top * (1 - sat * (1 - full)) * 63 + 0.5f) * 255 / 63);
        }
    }
    return n;
}
static unsigned old_card(unsigned style, unsigned src, int w, int h) {
    static target_t last; static uint8_t lut[32][1024][3];
    if (!old_prog) { old_prog = build("", fs_old); memset(&last, 0, sizeof last); glGenTextures(1, &old_lut); old_style = 0; }
    if (old_style != style) {
        uint8_t pal[256][3]; int n = old_palette(style, pal), even = style == VGA ? 2 : 0;      // how much more the brightness counts
        for (int g = 0; g < 32; g++) for (int x = 0; x < 1024; x++) {
            int r = (x & 31) * 255 / 31, gg = g * 255 / 31, b = (x >> 5) * 255 / 31, best = 0, least = 1 << 30;
            for (int i = 0; i < n; i++) {
                int dr = r - pal[i][0], dg = gg - pal[i][1], db = b - pal[i][2], l = (dr * 77 + dg * 150 + db * 29) / 256, far = 2 * dr * dr + 3 * dg * dg + 2 * db * db + even * l * l;
                if (far < least) { least = far; best = i; }
            }
            memcpy(lut[g][x], pal[best], 3);
        }
        input(3, old_lut, false); glPixelStorei(GL_UNPACK_ALIGNMENT, 1); glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, 1024, 32, 0, GL_RGB, GL_UNSIGNED_BYTE, lut); glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        old_style = style;
    }
    // EGA and CGA games had 200 lines. 240 go evenly into 480, and the dots stay even.
    int cw = style == VGA ? w < 640 ? w : 640 : 320, ch = style == VGA ? h < 480 ? h : 480 : 240;
    target(&last, w, h); glUseProgram(old_prog); u1i(old_prog, "u_tex", 0); u1i(old_prog, "u_lut", 3); u2f(old_prog, "u_cells", (float)cw, (float)ch);
    // With few colours, the picture is made brighter and its colours stronger first: dark scenes would come out black and grey.
    u1f(old_prog, "u_dots", style == VGA ? 0.06f : style == EGA ? 0.35f : 0.6f); u1f(old_prog, "u_lift", style == VGA ? 0.9f : 0.55f); u1f(old_prog, "u_strong", style == VGA ? 1.1f : 3.5f);
    input(3, old_lut, false); input(0, src, true); post_quad(0, 2); done = last; return last.tex;
}


unsigned post_frame(uint32_t l, unsigned src, int w, int h, bool four) {
    unsigned aa = GS_LOOK_GET(l, GS_LOOK_AA), dof = GS_LOOK_GET(l, GS_LOOK_DOF), bloom = GS_LOOK_GET(l, GS_LOOK_BLOOM), vib = GS_LOOK_GET(l, GS_LOOK_VIB), blur = GS_LOOK_GET(l, GS_LOOK_BLUR);
    static const float trail[4] = { 0, 0.35f, 0.55f, 0.72f }, glow[4] = { 0, 0.5f, 0.9f, 1.5f }, wide[4] = { 0, 1.0f, 1.8f, 2.8f };
    glDisable(GL_DEPTH_TEST); glDisable(GL_BLEND); glDisable(GL_SCISSOR_TEST); glDisable(GL_STENCIL_TEST); glColorMask(1, 1, 1, 1); glDepthMask(0);
    unsigned style = GS_LOOK_GET(l, GS_LOOK_STYLE);
    uint32_t key = (l & (GS_LOOK_PUT(7, GS_LOOK_STYLE) | GS_LOOK_PUT(3, GS_LOOK_DOF) | GS_LOOK_PUT(3, GS_LOOK_BLOOM) | GS_LOOK_PUT(3, GS_LOOK_VIB) | GS_LOOK_PUT(3, GS_LOOK_BLUR))) | (aa == 1) | (uint32_t)four << 1;
    if (key != mix_key) {
        char d[220]; snprintf(d, sizeof d, "#define STYLE %u\n%s%s%s%s%s%s", style, four ? "#define FOUR\n" : "", aa == 1 ? "#define FXAA\n" : "", dof ? "#define DOF\n" : "", bloom ? "#define BLOOM\n" : "", vib ? "#define VIB\n" : "", blur ? "#define BLUR\n" : "");
        if (mix_prog) glDeleteProgram(mix_prog);
        mix_prog = build(d, fs_mix);
        if (bright_prog) glDeleteProgram(bright_prog);
        bright_prog = bloom ? build(four ? "#define FOUR\n" : "", fs_bright) : 0;
        if (bloom && !blur_prog) blur_prog = build("", fs_blur);
        mix_key = key;
    }
    if (bloom) {
        int sw = (w + 3) / 4, sh = (h + 3) / 4;
        target(&small[0], sw, sh); glUseProgram(bright_prog); u1i(bright_prog, "u_tex", 0); u2f(bright_prog, "u_px", 1.0f / (float)w, 1.0f / (float)h); input(0, src, !four); post_quad(0, 2);
        glUseProgram(blur_prog); u1i(blur_prog, "u_tex", 0);
        for (int i = 0; i < 2; i++) { target(&small[i ^ 1], sw, sh); input(0, small[i].tex, true); u2f(blur_prog, "u_dir", i ? 0 : 1.0f / (float)sw, i ? 1.0f / (float)sh : 0); post_quad(0, 2); }
    }
    static const uint32_t bits = GS_LOOK_PUT(1, GS_LOOK_16BIT) | GS_LOOK_PUT(1, GS_LOOK_DITHER) | GS_LOOK_PUT(3, GS_LOOK_OUT);
    bool only_bits = GS_LOOK_GET(l, GS_LOOK_16BIT) && !four && !post_wanted(l & ~bits);     // then the picture can be used as it is
    int to = now_ ^ 1;
    if (!only_bits) {
    target(&work[to], w, h);
    glUseProgram(mix_prog); u1i(mix_prog, "u_tex", 0); u1i(mix_prog, "u_last", 2); u1i(mix_prog, "u_glow", 3); u2f(mix_prog, "u_px", 1.0f / (float)w, 1.0f / (float)h);
    u1f(mix_prog, "u_blur", have_last && work[now_].w == w ? trail[blur] : 0); u1f(mix_prog, "u_bloom", glow[bloom]); u1f(mix_prog, "u_vib", 1.0f + 0.3f * (float)vib); u1f(mix_prog, "u_dof", wide[dof] * (float)h / 480.0f);
    if (blur && work[now_].tex) input(2, work[now_].tex, false);
    if (bloom) input(3, small[0].tex, true);
    input(0, src, !four);
    post_quad(0, 2);
    now_ = to; have_last = true;
    }
    if (style >= VGA) return old_card(style, work[to].tex, w, h);        // before 16 bit, which would change its colours
    if (!GS_LOOK_GET(l, GS_LOOK_16BIT)) { done = work[to]; return work[to].tex; }
    static target_t last, exact;                         // pictures of their own, so that the trail keeps its 24 bits
    unsigned filter = GS_LOOK_GET(l, GS_LOOK_OUT);
    key = l & (GS_LOOK_PUT(1, GS_LOOK_DITHER) | GS_LOOK_PUT(3, GS_LOOK_OUT));
    if (key != out_key) {
        char d[60]; snprintf(d, sizeof d, "%s#define OUT %u\n", GS_LOOK_GET(l, GS_LOOK_DITHER) ? "#define DITHER\n" : "", GS_LOOK_GET(l, GS_LOOK_OUT));
        if (bits_prog) { glDeleteProgram(bits_prog); glDeleteProgram(out_prog); } else { memset(&last, 0, sizeof last); memset(&exact, 0, sizeof exact); }
        bits_prog = build(d, fs_16bit); out_prog = filter ? build(d, fs_out) : 0; out_key = key;
    }
    target(filter ? &exact : &last, w, h); glUseProgram(bits_prog); u1i(bits_prog, "u_tex", 0); u2f(bits_prog, "u_px", 1.0f / (float)w, 1.0f / (float)h); input(0, only_bits ? src : work[to].tex, false); post_quad(0, 2);
    if (filter) { target(&last, w, h); glUseProgram(out_prog); u1i(out_prog, "u_tex", 0); u2f(out_prog, "u_px", 1.0f / (float)w, 1.0f / (float)h); input(0, exact.tex, false); post_quad(0, 2); }
    done = last;
    return last.tex;
}

// ---------------------------------------------------------------- figures
static const char letters[] = "0123456789ABCDEFGHIKLMNOPRSTUW./% VXY-:JQZ";
static const uint8_t glyph[][7] = {                      // 5 x 7, highest bit left
    {14,17,19,21,25,17,14},{4,12,4,4,4,4,14},{14,17,1,2,4,8,31},{31,2,4,2,1,17,14},{2,6,10,18,31,2,2},{31,16,30,1,1,17,14},{6,8,16,30,17,17,14},{31,1,2,4,8,8,8},{14,17,17,14,17,17,14},{14,17,17,15,1,2,12},
    {14,17,17,31,17,17,17},{30,17,17,30,17,17,30},{14,17,16,16,16,17,14},{28,18,17,17,17,18,28},{31,16,16,30,16,16,31},{31,16,16,30,16,16,16},{14,17,16,23,17,17,15},{17,17,17,31,17,17,17},{14,4,4,4,4,4,14},
    {17,18,20,24,20,18,17},{16,16,16,16,16,16,31},{17,27,21,21,17,17,17},{17,25,21,19,17,17,17},{14,17,17,17,17,17,14},{30,17,17,30,16,16,16},{30,17,17,30,20,18,17},{15,16,16,14,1,1,30},{31,4,4,4,4,4,4},{17,17,17,17,17,17,14},{17,17,17,21,21,27,17},
    {0,0,0,0,0,12,12},{1,1,2,4,8,16,16},{24,25,2,4,8,19,3},{0,0,0,0,0,0,0},
    {17,17,17,17,17,10,4},{17,17,10,4,10,17,17},{17,17,10,4,4,4,4},{0,0,0,14,0,0,0},
    {0,12,12,0,12,12,0},{7,2,2,2,2,18,12},{14,17,17,17,21,18,13},{31,1,2,4,8,16,31} };
#define COLS 24
#define ROWS 23                                          // up to six of figures, then what is switched on, one a line
_Static_assert(COLS * 6 + 6 == POST_STATS_W && ROWS * 10 + 3 == POST_STATS_H, "the size in post.h");
static uint32_t pic[(ROWS * 10 + 3) * (COLS * 6 + 6)];
static void text(int row, const char *s) {
    int stride = COLS * 6 + 6;
    for (int i = 0; s[i] && i < COLS; i++) {
        const char *at = strchr(letters, s[i]);
        if (at) for (int y = 0; y < 7; y++) for (int x = 0; x < 5; x++) if (glyph[at - letters][y] >> (4 - x) & 1) pic[(row * 10 + 3 + y) * stride + 4 + i * 6 + x] = 0xff55ff55;
    }
}
void post_text(uint32_t *px, int stride, int x, int y, int size, uint32_t colour, const char *s) {
    for (; *s; s++, x += 6 * size) {
        const char *at = strchr(letters, *s >= 'a' && *s <= 'z' ? *s - 32 : *s);
        if (at) for (int j = 0; j < 7 * size; j++) for (int i = 0; i < 5 * size; i++) if (glyph[at - letters][j / size] >> (4 - i / size) & 1) px[(y + j) * stride + x + i] = colour;
    }
}
static double clock_s(clockid_t c) { struct timespec t; clock_gettime(c, &t); return (double)t.tv_sec + (double)t.tv_nsec * 1e-9; }
const char *post_note = "";
// What is switched on, as the settings have it. That a game leaves nothing for an effect to work with does not show here.
int post_effects(uint32_t l, char out[][COLS + 1]) {
    static const char *aa[] = { 0, "FXAA", "4X MULTISAMPLE", "T-BUFFER" }, *filter[] = { 0, "FILTER PIXELS", "FILTER BILINEAR", "FILTER TRILINEAR" }, *from[] = { 0, "VOODOO 1/2 FILTER", "VOODOO 3 FILTER" },
        *style[] = { 0, "BLACK AND WHITE", "GREEN MONITOR", "AMBER MONITOR", "CEL SHADING", "VGA 256 COLOURS", "EGA 16 COLOURS", "CGA 4 COLOURS" }, *how[] = { 0, "LOW", "MEDIUM", "HIGH" };
    unsigned a = GS_LOOK_GET(l, GS_LOOK_AA), f = GS_LOOK_GET(l, GS_LOOK_FILTER), o = GS_LOOK_GET(l, GS_LOOK_OUT), st = GS_LOOK_GET(l, GS_LOOK_STYLE), sharp = GS_LOOK_GET(l, GS_LOOK_SHARP); int n = 0;
    #define LINE(...) snprintf(out[n++], COLS + 1, __VA_ARGS__)
    if (a && a < 4) LINE("%s", aa[a]);
    static const char *size[] = { 0, "DRAWN AT 800 X 600", "DRAWN AT 1024 X 768", "2X RESOLUTION" };
    if (a != 3 && GS_LOOK_GET(l, GS_LOOK_SIZE)) LINE("%s", size[GS_LOOK_GET(l, GS_LOOK_SIZE)]); else if (GS_LOOK_GET(l, GS_LOOK_DOUBLE) && a != 3) LINE("2X RESOLUTION");
    if (f) LINE("%s", filter[f]);
    if (sharp) LINE("SHARP TEXTURES %u", sharp);
    if (GS_LOOK_GET(l, GS_LOOK_16BIT)) { LINE(GS_LOOK_GET(l, GS_LOOK_DITHER) ? "16 BIT DITHERED" : "16 BIT"); if (o && o < 3) LINE("%s", from[o]); }
    if (st) LINE("%s", style[st]);
    const struct { const char *name; unsigned v; } levels[] = { { "VIBRANCE", GS_LOOK_GET(l, GS_LOOK_VIB) }, { "DEPTH OF FIELD", GS_LOOK_GET(l, GS_LOOK_DOF) }, { "BLOOM", GS_LOOK_GET(l, GS_LOOK_BLOOM) }, { "MOTION BLUR", GS_LOOK_GET(l, GS_LOOK_BLUR) },
        { "BUMP MAPPING", (unsigned)lab.bump }, { "DETAIL TEXTURES", (unsigned)lab.detail }, { "AMBIENT OCCLUSION", a > 1 ? 0 : (unsigned)lab.ao } };        // the last not with these two: set_size()
    for (unsigned i = 0; i < sizeof levels / sizeof *levels; i++) if (levels[i].v) LINE("%s %s", levels[i].name, how[levels[i].v & 3]);
    if (lab.night) LINE("NIGHT");
    if (lab.torch) LINE(lab.torch == 2 ? "TORCH WITH SHADOWS" : "TORCH");
    if (lab.between == 1) LINE("FRAME GENERATION");
    if (lab.enlarge) LINE("TEXTURES ENLARGED %dX", lab.enlarge);
    #undef LINE
    return n;
}
int post_show(uint32_t l) {
    static const int as_set[4] = { 0, SHOW_FPS, SHOW_ALL, SHOW_ALL };
    return lab.show & SHOW_AS_SET ? as_set[GS_LOOK_GET(l, GS_LOOK_STATS)] : lab.show & SHOW_ALL;
}
_Atomic int post_cpu = -1, post_gpu = -1; _Atomic bool post_busy;
unsigned post_stats(int show, uint32_t l, uint32_t tris, uint64_t dwords, int *w, int *h) {
    static double t0, cpu0; static uint32_t frames, tris0; static uint64_t d0; static int rows, wide, shown;
    double t = clock_s(CLOCK_MONOTONIC); frames++; post_busy = show & (SHOW_CPU | SHOW_GPU);
    if (!stats_tex || t - t0 >= 0.5 || show != shown) {
        char s[ROWS][COLS + 1]; double dt = t - t0, cpu = clock_s(CLOCK_THREAD_CPUTIME_ID), kb = (double)(dwords - d0) / 256; int n = 0;
        bool first = !t0 || dt > 5 || dt < 0.1; if (first) dt = 1;
        #define LINE(...) snprintf(s[n++], COLS + 1, __VA_ARGS__)
        if (show & SHOW_FPS) { if (first) LINE("FPS"); else if (show == SHOW_FPS) LINE("%.0f FPS", frames / dt); else LINE("%.0f FPS  %.1f MS", frames / dt, dt * 1000 / frames); }
        if (show & SHOW_BUS) LINE("ISA %.1f MB/S  %.0f KB", first ? 0 : kb / 1024 / dt, first ? 0 : kb / frames);
        if (show & SHOW_TRIS) LINE("%.0f TRIANGLES", first ? 0 : (double)(tris - tris0) / frames);
        if (show & SHOW_CPU) { int busy = post_cpu; LINE("CPU %.0f%%", busy >= 0 ? busy : first ? 0 : (cpu - cpu0) * 100 / dt); }
        if (show & SHOW_GPU) { int busy = post_gpu; if (busy >= 0) LINE("GPU %d%%", busy); else LINE("GPU -"); }
        if (show & SHOW_TEMP) {
            int temp = 0; FILE *f = fopen("/sys/class/thermal/thermal_zone0/temp", "r"); if (f) { if (fscanf(f, "%d", &temp) != 1) temp = 0; fclose(f); }
            if (temp) LINE("PI %u C  %.12s", (unsigned)temp / 1000 % 1000, post_note); else LINE("PI - C  %.12s", post_note);
        }
        #undef LINE
        if (show & SHOW_ON) n += post_effects(l, s + n);
        for (unsigned i = 0; i < sizeof pic / sizeof *pic; i++) pic[i] = 0xff000000;
        rows = n; if (show != shown) wide = 0;           // it grows, but does not jump back and forth with the figures
        for (int i = 0; i < n; i++) { int k = (int)strlen(s[i]); if (k > wide) wide = k; text(i, s[i]); }
        t0 = t; cpu0 = cpu; frames = 0; tris0 = tris; d0 = dwords; shown = show;
        glActiveTexture(GL_TEXTURE0);
        if (!stats_tex) glGenTextures(1, &stats_tex);
        glBindTexture(GL_TEXTURE_2D, stats_tex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, COLS * 6 + 6, ROWS * 10 + 3, 0, GL_RGBA, GL_UNSIGNED_BYTE, pic);
    }
    *w = wide * 6 + 6 < 48 ? 48 : wide * 6 + 6;
    *h = rows ? rows * 10 + 3 : 0;
    return stats_tex;
}
// The colours of a Voodoo are not an improvement, but part of the 1990s: they alone leave the badge at OFF.
bool post_better(uint32_t l) {
    char on[ROWS][COLS + 1]; return post_effects(l & ~(GS_LOOK_PUT(1, GS_LOOK_16BIT) | GS_LOOK_PUT(1, GS_LOOK_DITHER) | GS_LOOK_PUT(3, GS_LOOK_OUT)), on) > 0;
}
unsigned post_badge(bool on, int *w, int *h) {
    *w = on ? BADGE_ON_W : BADGE_OFF_W; *h = BADGE_H;
    if (!badge_tex[on]) {
        const uint8_t *p = on ? badge_on : badge_off, *end = p + (on ? sizeof badge_on : sizeof badge_off); const uint32_t *c = on ? badge_on_colours : badge_off_colours;
        static uint32_t px[(BADGE_ON_W > BADGE_OFF_W ? BADGE_ON_W : BADGE_OFF_W) * BADGE_H]; int n = 0; for (; p < end; p++) for (int k = *p >> 4; k >= 0; k--) px[n++] = c[*p & 15];
        glActiveTexture(GL_TEXTURE0); glGenTextures(1, &badge_tex[on]); glBindTexture(GL_TEXTURE_2D, badge_tex[on]); glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, *w, *h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    }
    return badge_tex[on];
}
