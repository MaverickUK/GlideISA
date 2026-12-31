/* A small OpenGL on top of Glide 2.x, with what Quake-family games need, like 3dfx's own MiniGL.
 * Used by games/quake for DOS and by driver/windows as opengl32.dll.
 * Vertices are transformed and clipped here. A w buffer is used, so depth costs no extra data over ISA. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "GL/gl.h"
#include "glide_calls.h"
#include "shape_api.h"
#if defined __WATCOMC__ && !defined MGL_DLL
#include "loadovl.h"
#define X(r, n, a) n##_t p_##n;
GLIDE_CALLS(X)
#undef X
static void connect_glide(void) {
    static const struct { const char *n; void *p; } t[] = {
#define X(r, n, a) { #n, &p_##n },
        GLIDE_CALLS(X)
#undef X
    }; int i;
    ovl_load("GLIDE2X.OVL");
    for (i = 0; i < (int)(sizeof t / sizeof *t); i++) *(void **)t[i].p = ovl_find(t[i].n);
}
#else
static void connect_glide(void) { }
#endif

static int scr_w, scr_h, opened;
static float to_x = 1, to_y = 1;                 /* window pixels to card pixels */
static int sci[4], sci_on, view[4], reversed, half_range;

/* ------------------------------------------------------------------ matrices */
static float mat[2][16][16], mvp[16]; static int top[2], cur, mvp_ok, model_sent;
static void mul(float *o, const float *a, const float *b) { int i, j; float r[16]; for (i = 0; i < 4; i++) for (j = 0; j < 4; j++) r[i * 4 + j] = a[j] * b[i * 4] + a[4 + j] * b[i * 4 + 1] + a[8 + j] * b[i * 4 + 2] + a[12 + j] * b[i * 4 + 3]; memcpy(o, r, sizeof r); }
#define M mat[cur][top[cur]]
static void apply(const float *b) { mul(M, M, b); mvp_ok = 0; }
void APIENTRY glMatrixMode(GLenum m) { cur = m == GL_PROJECTION; }
void APIENTRY glLoadIdentity(void) { int i; for (i = 0; i < 16; i++) M[i] = i % 5 == 0; mvp_ok = 0; }
void APIENTRY glLoadMatrixf(const GLfloat *m) { memcpy(M, m, 64); mvp_ok = 0; }
void APIENTRY glLoadMatrixd(const GLdouble *m) { int i; for (i = 0; i < 16; i++) M[i] = (float)m[i]; mvp_ok = 0; }
void APIENTRY glMultMatrixf(const GLfloat *m) { apply(m); }
void APIENTRY glPushMatrix(void) { if (top[cur] < 15) { memcpy(mat[cur][top[cur] + 1], M, 64); top[cur]++; } }
void APIENTRY glPopMatrix(void) { if (top[cur]) top[cur]--; mvp_ok = 0; }
void APIENTRY glGetFloatv(GLenum p, GLfloat *v) { if (p == GL_MODELVIEW_MATRIX) memcpy(v, mat[0][top[0]], 64); else if (p == GL_PROJECTION_MATRIX) memcpy(v, mat[1][top[1]], 64); else if (p == GL_MAX_TEXTURE_SIZE) *v = 256; }
void APIENTRY glTranslatef(GLfloat x, GLfloat y, GLfloat z) { float b[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 }; b[12] = x; b[13] = y; b[14] = z; apply(b); }
void APIENTRY glScalef(GLfloat x, GLfloat y, GLfloat z) { float b[16] = { 0 }; b[0] = x; b[5] = y; b[10] = z; b[15] = 1; apply(b); }
void APIENTRY glRotatef(GLfloat a, GLfloat x, GLfloat y, GLfloat z) {
    float l = (float)sqrt(x * x + y * y + z * z), c = (float)cos(a * 3.14159265358979 / 180), s = (float)sin(a * 3.14159265358979 / 180), k = 1 - c, b[16] = { 0 };
    if (!l) return;
    x /= l; y /= l; z /= l;
    b[0] = x * x * k + c; b[1] = y * x * k + z * s; b[2] = x * z * k - y * s; b[4] = x * y * k - z * s; b[5] = y * y * k + c; b[6] = y * z * k + x * s;
    b[8] = x * z * k + y * s; b[9] = y * z * k - x * s; b[10] = z * z * k + c; b[15] = 1; apply(b);
}
void APIENTRY glFrustum(GLdouble l, GLdouble r, GLdouble b, GLdouble t, GLdouble n, GLdouble f) {
    float m[16] = { 0 }; m[0] = (float)(2 * n / (r - l)); m[5] = (float)(2 * n / (t - b)); m[8] = (float)((r + l) / (r - l)); m[9] = (float)((t + b) / (t - b));
    m[10] = (float)(-(f + n) / (f - n)); m[11] = -1; m[14] = (float)(-2 * f * n / (f - n)); apply(m);
}
void APIENTRY glOrtho(GLdouble l, GLdouble r, GLdouble b, GLdouble t, GLdouble n, GLdouble f) {
    float m[16] = { 0 }; m[0] = (float)(2 / (r - l)); m[5] = (float)(2 / (t - b)); m[10] = (float)(-2 / (f - n));
    m[12] = (float)(-(r + l) / (r - l)); m[13] = (float)(-(t + b) / (t - b)); m[14] = (float)(-(f + n) / (f - n)); m[15] = 1; apply(m);
}
static float vpx, vpy, vpw, vph, wscale = 1;
static void state_dirty(void);
static int px(float v) { return (int)(v + 0.5f); }
static void clip(void) {
    int x0 = view[0], y0 = view[1], x1 = x0 + view[2], y1 = y0 + view[3], a, b, c, d;
    if (sci_on) { if (sci[0] > x0) x0 = sci[0]; if (sci[1] > y0) y0 = sci[1]; if (sci[0] + sci[2] < x1) x1 = sci[0] + sci[2]; if (sci[1] + sci[3] < y1) y1 = sci[1] + sci[3]; }
    a = px(x0 * to_x); c = px(x1 * to_x); b = scr_h - px(y1 * to_y); d = scr_h - px(y0 * to_y);
    if (a < 0) a = 0;
    if (b < 0) b = 0;
    if (c > scr_w) c = scr_w;
    if (d > scr_h) d = scr_h;
    if (c < a) c = a;
    if (d < b) d = b;
    if (opened) G(grClipWindow)(a, b, c, d);
}
void APIENTRY glViewport(GLint x, GLint y, GLsizei w, GLsizei h) {
    view[0] = x; view[1] = y; view[2] = w; view[3] = h;
    vpx = (x + w * 0.5f) * to_x; vpy = scr_h - (y + h * 0.5f) * to_y; vpw = w * 0.5f * to_x; vph = h * 0.5f * to_y; model_sent = 0;
    clip();
}
void APIENTRY glScissor(GLint x, GLint y, GLsizei w, GLsizei h) { sci[0] = x; sci[1] = y; sci[2] = w; sci[3] = h; if (sci_on) clip(); }
static void clear_depth(void);
/* With a w buffer, a shorter depth range (the gun in your hand) means drawing it nearer.
 * Quake's gl_ztrick uses half the range each frame, turned round every other frame, to avoid clearing. A clear costs us nothing, so do that. */
void APIENTRY glDepthRange(GLclampd n, GLclampd f) {
    double d = f - n; int rev = d < 0, half;
    if (rev) d = -d;
    half = (n == 0 || n == 1) && d > 0.49 && d < 0.51;
    if (rev != reversed) { reversed = rev; state_dirty(); }
    if (half && half_range != 1 + rev) { half_range = 1 + rev; clear_depth(); } else if (d > 0.99) half_range = 0;
    if (half_range) d *= 2;
    wscale = d > 0.01 && d < 0.99 ? (float)d : 1; model_sent = 0;
}

/* ------------------------------------------------------------------ textures */
#define TEXTURES 2048
typedef struct { void *lev[9]; int w, h, large, small_, aspect, fmt, addr[2], size, min, mag, clamp; float ss, ts; } tex_t;
static tex_t tex[TEXTURES]; static tex_t *bounds[2] = { tex, tex };
/* OpenGL's texture units. While both are on, OpenGL's first is the chip's second, because the chip's second comes first. */
static int act, units = 1, two;
#define bound bounds[act]
static int next_addr[2], tmu_size;
#define DIRTY_TEX 1
#define DIRTY_STATE 2
static int dirty = 3;

void APIENTRY glBindTexture(GLenum t, GLuint n) { (void)t; if (n < TEXTURES && bound != &tex[n]) { bound = &tex[n]; dirty |= DIRTY_TEX; } }
void APIENTRY glTexParameterf(GLenum t, GLenum p, GLfloat v) {
    int i = (int)v; (void)t;
    if (p == GL_TEXTURE_MIN_FILTER) bound->min = i; else if (p == GL_TEXTURE_MAG_FILTER) bound->mag = i; else if (p == GL_TEXTURE_WRAP_S || p == GL_TEXTURE_WRAP_T) bound->clamp = i == GL_CLAMP;
    dirty |= DIRTY_TEX;
}
void APIENTRY glTexParameteri(GLenum t, GLenum p, GLint v) { glTexParameterf(t, p, (float)v); }
void APIENTRY glTexParameterfv(GLenum t, GLenum p, const GLfloat *v) { glTexParameterf(t, p, *v); }
static int bits(int v) { int n = 0; while (v > 1) { v >>= 1; n++; } return n; }
static void info(const tex_t *t, GrTexInfo *i) { i->largeLod = t->large; i->smallLod = t->small_; i->aspectRatio = t->aspect; i->format = t->fmt; i->data = 0; }
static int row_bytes(const tex_t *t, int l) { int w = t->w >> l; return (w ? w : 1) << (t->fmt >= 8); }

static int unpack_align = 4, unpack_row;
void APIENTRY glPixelStorei(GLenum p, GLint v) { if (p == GL_UNPACK_ALIGNMENT) unpack_align = v; else if (p == GL_UNPACK_ROW_LENGTH) unpack_row = v; }
static int comps(GLenum f) { return f == GL_RGBA ? 4 : f == GL_RGB ? 3 : f == GL_LUMINANCE_ALPHA ? 2 : 1; }
static int src_stride(GLenum f, int w) { int n = (unpack_row ? unpack_row : w) * comps(f); return (n + unpack_align - 1) & ~(unpack_align - 1); }
static void rgba(const u8 *s, GLenum f, u8 *o) {
    switch (f) {
    case GL_RGBA: o[0] = s[0]; o[1] = s[1]; o[2] = s[2]; o[3] = s[3]; break;
    case GL_RGB: o[0] = s[0]; o[1] = s[1]; o[2] = s[2]; o[3] = 255; break;
    case GL_LUMINANCE_ALPHA: o[0] = o[1] = o[2] = s[0]; o[3] = s[1]; break;
    case GL_ALPHA: o[0] = o[1] = o[2] = 255; o[3] = s[0]; break;
    default: o[0] = o[1] = o[2] = s[0]; o[3] = 255;
    }
}
/* Into the texture's own format, at column x of a row of level l. */
static void store(u8 *row, int x, int w, int fmt, const u8 *s, GLenum f) {
    int i, c = comps(f); u8 p[4]; u16 *d = (u16 *)row + x;
    if (f == GL_COLOR_INDEX) { memcpy(row + x, s, w); return; }
    for (i = 0; i < w; i++, s += c) {
        if (f == GL_RGBA && fmt >= 8) memcpy(p, s, 4); else rgba(s, f, p);
        switch (fmt) {
        case 2: row[x + i] = p[3]; break;
        case 3: row[x + i] = p[0]; break;
        case 10: d[i] = (u16)((p[0] >> 3) << 11 | (p[1] >> 2) << 5 | p[2] >> 3); break;
        case 11: d[i] = (u16)((p[3] >> 7) << 15 | (p[0] >> 3) << 10 | (p[1] >> 3) << 5 | p[2] >> 3); break;
        case 12: d[i] = (u16)((p[3] >> 4) << 12 | (p[0] >> 4) << 8 | (p[1] >> 4) << 4 | p[2] >> 4); break;
        }
    }
}
/* The smallest format that keeps what is there. in = what the game asked for, 3 or GL_RGB meaning no alpha. */
/* A line for the driver's log. Another Glide than ours does not know this hint. */
static void note(const char *t) { if (sizeof(void *) == 4) G(grHints)(HINT_NOTE, (u32)(size_t)t); }
static int choose(GLint in, GLenum f, const u8 *s, int w, int h, int stride) {
    int x, y, c = comps(f), cut = 0;
    if (f == GL_COLOR_INDEX) return FMT_P8;
    if (in == GL_LUMINANCE || in == 1 || in == 0x8040 || (f == GL_LUMINANCE && in != 4)) return 3;
    if (in == GL_ALPHA || in == 0x803C) return 2;
    if (in == 3 || in == GL_RGB || in == 0x8050 || in == 0x8051 || f == GL_RGB || f == GL_LUMINANCE) return 10;
    for (y = 0; y < h; y++) for (x = 0; x < w; x++) { u8 a = f == GL_ALPHA ? s[y * stride + x] : s[y * stride + x * c + c - 1]; if (a > 8 && a < 247) return 12; if (a != 255) cut = 1; }
    return cut ? 11 : 10;
}
void APIENTRY glTexImage2D(GLenum tg, GLint l, GLint in, GLsizei w, GLsizei h, GLint b, GLenum f, GLenum ty, const GLvoid *p) {
    tex_t *t = bound; int i, n = w * h, big = w > h ? w : h, st = src_stride(f, w), rb;
    (void)b;
    if (tg != GL_TEXTURE_2D || l < 0 || l > 8 || w < 1 || h < 1 || w > 256 || h > 256 || (w & (w - 1)) || (h & (h - 1)) || (ty != GL_UNSIGNED_BYTE && p)) return;
    if (!l) {
        for (i = 0; i < 9; i++) { free(t->lev[i]); t->lev[i] = 0; }
        t->w = w; t->h = h; t->large = t->small_ = 8 - bits(big); t->aspect = 3 - (bits(w) - bits(h));
        if (t->aspect < 0 || t->aspect > 6) { t->w = 0; return; }        /* longer than 8:1 */
        t->ss = 256.0f * w / big; t->ts = 256.0f * h / big; t->addr[0] = t->addr[1] = -1;
        t->fmt = p ? choose(in, f, p, w, h, st) : in == 3 || in == GL_RGB ? 10 : 12;
    } else if (!t->w || !t->lev[l - 1] || (t->w >> l ? t->w >> l : 1) != w || (t->h >> l ? t->h >> l : 1) != h) return;
    if ((f == GL_COLOR_INDEX) != (t->fmt == FMT_P8) && p) return;
    free(t->lev[l]); t->lev[l] = malloc((n << (t->fmt >= 8)) + 4);
    if (!t->lev[l]) { static int said; if (!said++) note("OpenGL: not enough memory for all textures. Some things are drawn without theirs."); if (!l) t->w = 0; return; }
    rb = row_bytes(t, l);
    if (p) for (i = 0; i < h; i++) store((u8 *)t->lev[l] + i * rb, 0, w, t->fmt, (const u8 *)p + i * st, f);
    else memset(t->lev[l], 0, h * rb);
    if (l) t->small_ = t->large + l;
    t->addr[0] = t->addr[1] = -1; dirty |= DIRTY_TEX;
}
void APIENTRY glTexSubImage2D(GLenum tg, GLint l, GLint x, GLint y, GLsizei w, GLsizei h, GLenum f, GLenum ty, const GLvoid *p) {
    tex_t *t = bound; int j, rb, st = src_stride(f, w), tw, th;
    if (tg != GL_TEXTURE_2D || !t->w || l < 0 || l > 8 || !t->lev[l] || ty != GL_UNSIGNED_BYTE || (f == GL_COLOR_INDEX) != (t->fmt == FMT_P8)) return;
    tw = t->w >> l ? t->w >> l : 1; th = t->h >> l ? t->h >> l : 1;
    if (x < 0 || y < 0 || w < 1 || h < 1 || x + w > tw || y + h > th) return;
    rb = row_bytes(t, l);
    for (j = 0; j < h; j++) store((u8 *)t->lev[l] + (y + j) * rb, x, w, t->fmt, (const u8 *)p + j * st, f);
    for (j = 0; j < units; j++) if (t->addr[j] >= 0) G(grTexDownloadMipMapLevelPartial)(j, t->addr[j], t->large + l, t->large, t->aspect, t->fmt, 3, (u8 *)t->lev[l] + y * rb, y, y + h - 1);
}
void APIENTRY glGenTextures(GLsizei n, GLuint *o) {
    static GLuint next = TEXTURES - 1;                                     /* from the top, away from the numbers Quake makes up itself */
    while (n-- > 0) { int k; for (k = 0; k < TEXTURES && (tex[next].w || !next); k++) next = next ? next - 1 : TEXTURES - 1; *o++ = next; next = next ? next - 1 : TEXTURES - 1; }
}
void APIENTRY glDeleteTextures(GLsizei n, const GLuint *o) {
    for (; n > 0; n--, o++) if (*o && *o < TEXTURES) { tex_t *t = &tex[*o]; int i; for (i = 0; i < 9; i++) { free(t->lev[i]); t->lev[i] = 0; } t->w = 0; t->addr[0] = t->addr[1] = -1; dirty |= DIRTY_TEX; }
}
GLboolean APIENTRY glIsTexture(GLuint t) { return t < TEXTURES && tex[t].w; }
/* Texture memory is used round and round; whatever is in the way is sent again when it is next needed. */
static void place(tex_t *t, int u) {
    GrTexInfo i; int n, k, at = next_addr[u];
    info(t, &i); n = (int)G(grTexTextureMemRequired)(3, &i);
    if (at + n > tmu_size) at = 0;
    if (at < 0x200000 && at + n > 0x200000) at = 0x200000;   /* a real Voodoo cannot cross this line */
    for (k = 0; k < TEXTURES; k++) if (tex[k].w && tex[k].addr[u] >= 0 && tex[k].addr[u] < at + n && tex[k].addr[u] + tex[k].size > at) tex[k].addr[u] = -1;
    t->addr[u] = at; t->size = n; next_addr[u] = at + n;
    for (k = t->large; k <= t->small_; k++) G(grTexDownloadMipMapLevel)(u, t->addr[u], k, t->large, t->aspect, t->fmt, 3, t->lev[k - t->large]);
}
static void send_table(u32 *t) { int u; if (opened) for (u = 0; u < units; u++) G(grTexDownloadTable)(u, TAB_PALETTE, t); }
static void table(const u8 *c, int n, int step) { u32 t[256]; int i; for (i = 0; i < 256; i++, c += i < n ? step : 0) t[i] = (u32)c[0] << 16 | (u32)c[1] << 8 | c[2]; send_table(t); }
void APIENTRY glColorTableEXT(GLenum t, GLenum in, GLsizei n, GLenum f, GLenum ty, const GLvoid *p) { (void)in; if (t == GL_SHARED_TEXTURE_PALETTE_EXT && ty == GL_UNSIGNED_BYTE && n > 0 && n <= 256 && (f == GL_RGB || f == GL_RGBA)) table(p, n, comps(f)); }
void APIENTRY gl3DfxSetPaletteEXT(const GLuint *p) { table((const u8 *)p, 256, 4); }
void mgl_palette(const unsigned char *c) { u32 t[256]; int i; if (!opened) return; for (i = 0; i < 256; i++) t[i] = (u32)c[i * 3] << 16 | (u32)c[i * 3 + 1] << 8 | c[i * 3 + 2]; send_table(t); }

/* ------------------------------------------------------------------ state */
static int on_texs[2], envs[2] = { GL_MODULATE, GL_MODULATE };
#define on_tex on_texs[act]
#define env envs[act]
static int on_blend, on_alpha, on_depth, on_cull, sfac = 4, dfac = 0, afunc = CMP_ALWAYS, dfunc = 1, dmask = 1, cull_front, smooth;
static int on_fog, fog_mode = GL_EXP, on_offset; static float fog_density = 1, fog_start, fog_end = 1, offset_units, clear_d = 1; static u32 fog_col; static int color_on = 1;
static float aref, col[4] = { 1, 1, 1, 1 }; static u32 clear_col;
static void state_dirty(void) { dirty |= DIRTY_STATE; }
static int *cap_of(GLenum c) {
    return c == GL_TEXTURE_2D ? &on_tex : c == GL_BLEND ? &on_blend : c == GL_ALPHA_TEST ? &on_alpha : c == GL_DEPTH_TEST ? &on_depth  : c == GL_CULL_FACE ? &on_cull : c == GL_FOG ? &on_fog : c == GL_POLYGON_OFFSET_FILL ? &on_offset : c == GL_SCISSOR_TEST ? &sci_on : 0;
}
static void cap(GLenum c, int v) {
    int *p = cap_of(c);
    if (p && *p != v) { *p = v; dirty |= DIRTY_STATE; if (p == &sci_on) clip(); }
}
GLboolean APIENTRY glIsEnabled(GLenum c) { int *p = cap_of(c); return p ? *p : 0; }
void APIENTRY glEnable(GLenum c) { cap(c, 1); }
void APIENTRY glDisable(GLenum c) { cap(c, 0); }
static int factor(GLenum f) { switch (f) { case GL_ZERO: return 0; case GL_ONE: return 4; case GL_SRC_ALPHA: return 1; case GL_ONE_MINUS_SRC_ALPHA: return 5; case GL_SRC_COLOR: return 2; case GL_ONE_MINUS_SRC_COLOR: return 6; case GL_DST_COLOR: return 2; case GL_ONE_MINUS_DST_COLOR: return 6; } return 4; }
void APIENTRY glBlendFunc(GLenum s, GLenum d) { sfac = factor(s); dfac = factor(d); dirty |= DIRTY_STATE; }
void APIENTRY glAlphaFunc(GLenum f, GLclampf r) { afunc = f & 7; aref = r; dirty |= DIRTY_STATE; }
void APIENTRY glDepthFunc(GLenum f) { dfunc = f & 7; dirty |= DIRTY_STATE; }
void APIENTRY glDepthMask(GLboolean m) { dmask = m; dirty |= DIRTY_STATE; }
void APIENTRY glCullFace(GLenum f) { cull_front = f == GL_FRONT; dirty |= DIRTY_STATE; }
void APIENTRY glShadeModel(GLenum m) { smooth = m == GL_SMOOTH; }
void APIENTRY glTexEnvf(GLenum t, GLenum p, GLfloat v) { (void)t; (void)p; if (env != (int)v) { env = (int)v; dirty |= DIRTY_STATE; } }
void APIENTRY glClearColor(GLclampf r, GLclampf g, GLclampf b, GLclampf a) { (void)a; clear_col = (u32)(r * 255) << 16 | (u32)(g * 255) << 8 | (u32)(b * 255); }
static void clear(int colour, int depth) {
    if (!opened) return;
    G(grColorMask)(colour && color_on, 0); G(grDepthMask)(depth); G(grDepthBufferMode)(DEPTH_W);
    G(grBufferClear)(clear_col, 0, clear_d < 0.5f ? 0 : 0xffff); G(grColorMask)(color_on, 0); dirty |= DIRTY_STATE;
}
static void clear_depth(void) { clear(0, 1); }
void APIENTRY glClear(GLbitfield m) { if (m & (GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT)) clear((m & GL_COLOR_BUFFER_BIT) != 0, (m & GL_DEPTH_BUFFER_BIT) != 0); }
void APIENTRY glClearDepth(GLclampd d) { clear_d = (float)d; }
void APIENTRY glColorMask(GLboolean r, GLboolean g, GLboolean b, GLboolean a) { (void)a; color_on = r || g || b; if (opened) G(grColorMask)(color_on, 0); }
void APIENTRY glPolygonOffset(GLfloat f, GLfloat u) { offset_units = u + f; dirty |= DIRTY_STATE; }
void APIENTRY glTexEnvi(GLenum t, GLenum p, GLint v) { glTexEnvf(t, p, (float)v); }
void APIENTRY glFogf(GLenum p, GLfloat a) { if (p == GL_FOG_MODE) fog_mode = (int)a; else if (p == GL_FOG_DENSITY) fog_density = a; else if (p == GL_FOG_START) fog_start = a; else if (p == GL_FOG_END) fog_end = a; dirty |= DIRTY_STATE; }
void APIENTRY glFogi(GLenum p, GLint a) { glFogf(p, (float)a); }
static u32 pack(const float *c);
void APIENTRY glFogfv(GLenum p, const GLfloat *a) { if (p == GL_FOG_COLOR) { float c[4]; memcpy(c, a, 12); c[3] = 0; fog_col = pack(c); dirty |= DIRTY_STATE; } else glFogf(p, *a); }
static void set_fog(void) {
    static int was = -1, m; static float d, a, b; static u32 c; u8 t[64];
    if (on_fog && (was != 1 || m != fog_mode || d != fog_density || a != fog_start || b != fog_end)) {
        m = fog_mode; d = fog_density; a = fog_start; b = fog_end;
        if (m == GL_EXP) G(guFogGenerateExp)(t, d); else if (m == GL_EXP2) G(guFogGenerateExp2)(t, d); else G(guFogGenerateLinear)(t, a, b > a ? b : a + 1);
        G(grFogTable)(t);
    }
    if (on_fog && (was != 1 || c != fog_col)) { c = fog_col; G(grFogColorValue)(c); }
    if (was != on_fog) { was = on_fog; G(grFogMode)(on_fog ? 2 : 0); }
}
static int flip(int f) { static const u8 o[8] = { 0, 4, 2, 6, 1, 5, 3, 7 }; return reversed ? o[f] : f; }
static int varies, last_varies = -1; static u32 last_const;
typedef union { float f; u32 u; int i; } bits_t;
/* 1.5 * 2^23 makes the whole part the low bits of the sum: a cast to int is slow on a Pentium. */
static u32 pack(const float *c) { int i; bits_t v[4]; for (i = 0; i < 4; i++) { v[i].f = c[i] * 255.0f + 12582912.0f; v[i].i -= 0x4B400000; if (v[i].i > 255) v[i].i = 255; if (v[i].i < 0) v[i].i = 0; } return v[3].u << 24 | v[0].u << 16 | v[1].u << 8 | v[2].u; }
static int in_use(int u) { return on_texs[u] && bounds[u]->w; }
static void use_texture(tex_t *t, int u) {
    GrTexInfo i; int mip = t->small_ > t->large && t->min >= GL_NEAREST_MIPMAP_NEAREST;
    if (t->addr[u] < 0) place(t, u);
    info(t, &i); G(grTexSource)(u, t->addr[u], 3, &i);
    G(grTexFilterMode)(u, t->min == GL_LINEAR || t->min == GL_LINEAR_MIPMAP_NEAREST || t->min == GL_LINEAR_MIPMAP_LINEAR, t->mag == GL_LINEAR);
    G(grTexClampMode)(u, t->clamp, t->clamp); G(grTexMipMapMode)(u, mip, 0);
}
static void validate(void) {
    int one = in_use(0) ? 0 : 1, t = in_use(one), both = in_use(0) && in_use(1);       /* one: the unit that counts when only one is on */
    if (varies != last_varies) { last_varies = varies; dirty |= DIRTY_STATE; }
    if (both != two) { two = both; dirty = DIRTY_STATE | DIRTY_TEX; G(grHints)(0, both ? HINT_ST_DIFF_TMU1 : 0); }
    if (dirty & DIRTY_STATE) {
        int loc = varies ? ITERATED : CONSTANT;
        if (!t) { G(grColorCombine)(FN_LOCAL, 0, loc, OTHER_CONSTANT, 0); G(grAlphaCombine)(FN_LOCAL, 0, loc, OTHER_CONSTANT, 0); }
        /* 3dfx's own MiniGL leaves a plain colour out when it combines two textures. Half-Life sets two thirds grey there and counts on that. */
        else if (both && !varies && envs[0] == GL_MODULATE) { G(grColorCombine)(FN_SCALE, FAC_ONE, CONSTANT, OTHER_TEXTURE, 0); G(grAlphaCombine)(FN_SCALE, FAC_LOCAL, loc, OTHER_TEXTURE, 0); }
        else if (envs[one] == GL_MODULATE) { G(grColorCombine)(FN_SCALE, FAC_LOCAL, loc, OTHER_TEXTURE, 0); G(grAlphaCombine)(FN_SCALE, FAC_LOCAL, loc, OTHER_TEXTURE, 0); }
        else { G(grColorCombine)(FN_SCALE, FAC_ONE, CONSTANT, OTHER_TEXTURE, 0); G(grAlphaCombine)(FN_SCALE, FAC_ONE, CONSTANT, OTHER_TEXTURE, 0); }
        if (units > 1) {
            if (!both) G(grTexCombine)(0, FN_LOCAL, 0, FN_LOCAL, 0, 0, 0);
            else switch (envs[1]) {                                       /* alpha is multiplied, whatever happens to the colour */
            case GL_MODULATE: G(grTexCombine)(0, FN_SCALE, FAC_LOCAL, FN_SCALE, FAC_LOCAL, 0, 0); break;
            case GL_BLEND: G(grTexCombine)(0, FN_SCALE, 8 | FAC_LOCAL, FN_SCALE, FAC_LOCAL, 0, 0); break;     /* Quake's light maps are negatives */
            case GL_ADD: G(grTexCombine)(0, FN_SCALE_ADD, FAC_ONE, FN_SCALE, FAC_LOCAL, 0, 0); break;
            default: G(grTexCombine)(0, FN_LOCAL, 0, FN_LOCAL, 0, 0, 0);
            }
            if (both) G(grTexCombine)(1, FN_LOCAL, 0, FN_LOCAL, 0, 0, 0);
        }
        if (on_blend) G(grAlphaBlendFunction)(sfac, dfac, 4, 0); else G(grAlphaBlendFunction)(4, 0, 4, 0);
        G(grAlphaTestFunction)(on_alpha ? afunc : CMP_ALWAYS); G(grAlphaTestReferenceValue)((u8)(aref * 255));
        G(grDepthBufferMode)(on_depth ? DEPTH_W : DEPTH_OFF); G(grDepthBufferFunction)(flip(dfunc)); G(grDepthBiasLevel)((s16)(on_offset ? offset_units : 0)); G(grDepthMask)(on_depth && dmask);
        G(grCullMode)(!on_cull ? 0 : cull_front ? 1 : 2);
        set_fog();
    }
    if (!varies) { u32 c = pack(col); if (c != last_const) { last_const = c; G(grConstantColorValue)(c); } }
    if (both) { if (dirty & DIRTY_TEX || bounds[0]->addr[1] < 0 || bounds[1]->addr[0] < 0) { use_texture(bounds[0], 1); use_texture(bounds[1], 0); } }
    else if (t && (dirty & DIRTY_TEX || bounds[one]->addr[0] < 0)) use_texture(bounds[one], 0);
    if (t) dirty &= ~DIRTY_TEX;
    dirty &= ~DIRTY_STATE;
}

/* ------------------------------------------------------------------ drawing */
typedef struct { float x, y, z, w, st[2][2], c[4]; } vert_t;
#define VERT_FLOATS (int)(sizeof(vert_t) / sizeof(float))
#define VERTS 512
static vert_t v[VERTS]; static int nv, mode; static float st_now[2][2]; static u32 first_col[4];
void APIENTRY glColor4f(GLfloat r, GLfloat g, GLfloat b, GLfloat a) { col[0] = r; col[1] = g; col[2] = b; col[3] = a; }
void APIENTRY glColor3f(GLfloat r, GLfloat g, GLfloat b) { glColor4f(r, g, b, 1); }
void APIENTRY glColor4fv(const GLfloat *c) { glColor4f(c[0], c[1], c[2], c[3]); }
void APIENTRY glColor3fv(const GLfloat *c) { glColor4f(c[0], c[1], c[2], 1); }
void APIENTRY glColor4ub(GLubyte r, GLubyte g, GLubyte b, GLubyte a) { glColor4f(r / 255.0f, g / 255.0f, b / 255.0f, a / 255.0f); }
void APIENTRY glColor3ub(GLubyte r, GLubyte g, GLubyte b) { glColor4ub(r, g, b, 255); }
void APIENTRY glColor4ubv(const GLubyte *c) { glColor4ub(c[0], c[1], c[2], c[3]); }
void APIENTRY glColor3ubv(const GLubyte *c) { glColor4f(c[0] / 255.0f, c[1] / 255.0f, c[2] / 255.0f, 1); }
void APIENTRY glTexCoord2f(GLfloat s, GLfloat t) { st_now[0][0] = s; st_now[0][1] = t; }
void APIENTRY glTexCoord2fv(const GLfloat *p) { glTexCoord2f(p[0], p[1]); }
/* Models: with GLIDEISA.CFG's SHAPES=ON the Pi remembers their strips and fans. A game draws a model by giving all its corners again, and here they only
 * go through a checksum, of the kind already used for textures: a known one is drawn by its number, and nothing is transformed on the PC. For that a shape's
 * x, y, z must be whole numbers from 0 to 255, as in Quake's models, and its colours grey. Any other takes the ordinary way. */
static shape_api_t pi_shapes; static int watching;              /* 1, 2: the texture unit of the shape being given */
static shape_corner_t given[GS_SHAPE_MOST]; static int ngiven; static const float *given_st;
static u32 sum1, sum2, sum_light, low_bits;
static void watch(void) {
    int u = on_texs[0] ? 0 : 1;
    if (!in_use(u) || in_use(1 - u)) return;
    watching = u + 1; ngiven = 0; given_st = st_now[u]; sum1 = sum2 = ((bits_t *)&bounds[u]->ss)->u ^ ((bits_t *)&bounds[u]->ts)->u >> 3; sum_light = low_bits = 0;
}
void APIENTRY glBegin(GLenum m) {
    mode = m; nv = 0; varies = 0; watching = 0;
    if (!mvp_ok) { mul(mvp, mat[1][top[1]], mat[0][top[0]]); mvp_ok = 1; model_sent = 0; }
    if (pi_shapes.draw && (m == GL_TRIANGLE_STRIP || m == GL_TRIANGLE_FAN)) watch();
}

static float side(const vert_t *p, int k) { switch (k) { case 0: return p->z + p->w; case 1: return p->w + p->x; case 2: return p->w - p->x; case 3: return p->w + p->y; } return p->w - p->y; }
/* On which sides of the view: the signs of side(), taken from the bits. */
static int code(const vert_t *p) {
    bits_t a, b, c, d, e;
    a.f = p->z + p->w; b.f = p->w + p->x; c.f = p->w - p->x; d.f = p->w + p->y; e.f = p->w - p->y;
    return (int)(a.u >> 31 | b.u >> 31 << 1 | c.u >> 31 << 2 | d.u >> 31 << 3 | e.u >> 31 << 4);
}
static vert_t bufs[2][VERTS + 8]; static GrVertex g[VERTS + 8];
static float per_w, su[2], sv[2]; static int use_st;          /* what project() needs, worked out once a glEnd. [0] is Glide's unit 0 */
static void project_setup(void) {
    per_w = 1.0f / wscale; use_st = two ? 3 : on_texs[0] ? 1 : on_texs[1] ? 2 : 0;
    if (two) { su[1] = bounds[0]->ss; sv[1] = bounds[0]->ts; su[0] = bounds[1]->ss; sv[0] = bounds[1]->ts; }
    else if (use_st) { su[0] = bounds[use_st - 1]->ss; sv[0] = bounds[use_st - 1]->ts; }
}
static void project(GrVertex *o, const vert_t *p) {
    float w = 1.0f / p->w, d = w * per_w; const float *st = p->st[use_st >> 1];
    o->x = vpx + p->x * w * vpw; o->y = vpy - p->y * w * vph; o->oow = d; o->tmuvtx[0].oow = d;
    if (use_st) {
        o->tmuvtx[0].sow = st[0] * su[0] * d; o->tmuvtx[0].tow = st[1] * sv[0] * d;
        if (use_st == 3) { o->tmuvtx[1].oow = d; o->tmuvtx[1].sow = p->st[0][0] * su[1] * d; o->tmuvtx[1].tow = p->st[0][1] * sv[1] * d; }
    }
    if (varies) { o->r = p->c[0] * 255.0f; o->g = p->c[1] * 255.0f; o->b = p->c[2] * 255.0f; o->a = p->c[3] * 255.0f; }
}
static void convex(const vert_t *const *in, int n) {
    int i, k, all = 0, any = 0; const vert_t *a; vert_t *o;
    if (n < 3) return;
    for (i = 0; i < n; i++) { int c = code(in[i]); any |= c; all = i ? all & c : c; }
    if (all) return;
    if (!any) { for (i = 0; i < n; i++) project(&g[i], in[i]); }
    else {
        for (i = 0; i < n; i++) bufs[0][i] = *in[i];
        a = bufs[0];
        for (k = 0; k < 5; k++) if (any >> k & 1) {
            int m = 0; const vert_t *s = &a[n - 1]; float ds = side(s, k);
            o = a == bufs[0] ? bufs[1] : bufs[0];
            for (i = 0; i < n; i++) {
                const vert_t *p = &a[i]; float dp = side(p, k);
                if ((dp >= 0) != (ds >= 0) && m < VERTS + 7) { float f = ds / (ds - dp); int e; for (e = 0; e < VERT_FLOATS; e++) (&o[m].x)[e] = (&s->x)[e] + f * ((&p->x)[e] - (&s->x)[e]); m++; }
                if (dp >= 0 && m < VERTS + 7) o[m++] = *p;
                s = p; ds = dp;
            }
            a = o; n = m; if (n < 3) return;
        }
        for (i = 0; i < n; i++) project(&g[i], &a[i]);
    }
    if (n == 3) G(grDrawTriangle)(&g[0], &g[1], &g[2]); else if (n <= 100) G(grDrawPolygonVertexList)(n, g);
    else for (i = 1; i + 1 < n; i++) G(grDrawTriangle)(&g[0], &g[i], &g[i + 1]);
}
/* Shapes share vertices, so each is made ready for Glide once, when the first shape that lies wholly in view uses it. */
static GrVertex ready[VERTS]; static u8 known[VERTS];          /* code(), and whether it is in ready */
#define IS_READY 0x80
static void shape(const int *q, int n) {
    int i, all = 0x1f, any = 0;
    for (i = 0; i < n; i++) { int c = known[q[i]]; all &= c; any |= c; }
    if (all) return;
    if (any & 0x1f || n > 100) { static const vert_t *p[VERTS]; for (i = 0; i < n; i++) p[i] = &v[q[i]]; convex(p, n); return; }
    for (i = 0; i < n; i++) if (!known[q[i]]) { project(&ready[q[i]], &v[q[i]]); known[q[i]] = IS_READY; }
    if (n == 3) G(grDrawTriangle)(&ready[q[0]], &ready[q[1]], &ready[q[2]]); else G(grDrawPolygon)(n, q, ready);
}
static float point_size = 1;
void APIENTRY glPointSize(GLfloat s) { point_size = s; }
void APIENTRY glLineWidth(GLfloat w) { (void)w; }
static void line(const vert_t *a, const vert_t *b) {
    vert_t p = *a, q = *b; int k, e; GrVertex o[2];
    for (k = 0; k < 5; k++) {
        float dp = side(&p, k), dq = side(&q, k), f;
        if (dp < 0 && dq < 0) return;
        if (dp >= 0 && dq >= 0) continue;
        f = dp / (dp - dq);
        for (e = 0; e < VERT_FLOATS; e++) { float m = (&p.x)[e] + f * ((&q.x)[e] - (&p.x)[e]); if (dp < 0) (&p.x)[e] = m; else (&q.x)[e] = m; }
    }
    project(&o[0], &p); project(&o[1], &q); G(grDrawLine)(&o[0], &o[1]);
}
static void point(const vert_t *a) {
    GrVertex o[4]; float r = point_size * 0.5f * to_y; int i;
    if (code(a)) return;
    project(&o[0], a);
    if (r < 0.75f) { G(grDrawPoint)(&o[0]); return; }
    for (i = 1; i < 4; i++) o[i] = o[0];
    o[0].x -= r; o[0].y -= r; o[1].x += r; o[1].y -= r; o[2].x += r; o[2].y += r; o[3].x -= r; o[3].y += r;
    G(grDrawPolygonVertexList)(4, o);
}
static void flush(int final) {
    static int q[VERTS]; int i;
    if (mode < GL_TRIANGLES && nv) {
        validate(); project_setup(); if (on_cull) { G(grCullMode)(0); dirty |= DIRTY_STATE; }
        if (mode == GL_POINTS) for (i = 0; i < nv; i++) point(&v[i]);
        else for (i = 0; i + 1 < nv; i += mode == GL_LINES ? 2 : 1) line(&v[i], &v[i + 1]);
        if (mode == GL_LINE_LOOP && final && nv > 2) line(&v[nv - 1], &v[0]);
        if (final) nv = 0;
        return;
    }
    if (nv < 3) { if (final) nv = 0; return; }
    validate(); project_setup();
    for (i = 0; i < nv; i++) known[i] = (u8)code(&v[i]);
#define SET3(a, b, c) q[0] = a; q[1] = b; q[2] = c;
    switch (mode) {
    case GL_TRIANGLES: for (i = 0; i + 2 < nv; i += 3) { SET3(i, i + 1, i + 2) shape(q, 3); } break;
    case GL_QUADS: for (i = 0; i + 3 < nv; i += 4) { SET3(i, i + 1, i + 2) q[3] = i + 3; shape(q, 4); } break;
    case GL_TRIANGLE_STRIP: for (i = 0; i + 2 < nv; i++) { SET3(i + (i & 1), i + 1 - (i & 1), i + 2) shape(q, 3); } break;
    case GL_QUAD_STRIP: for (i = 0; i + 3 < nv; i += 2) { SET3(i, i + 1, i + 3) q[3] = i + 2; shape(q, 4); } break;
    case GL_TRIANGLE_FAN:                      /* models use these for shapes that are not flat */
        for (i = 1; i + 1 < nv; i++) { SET3(0, i, i + 1) shape(q, 3); } break;
    case GL_POLYGON: for (i = 0; i < nv; i++) q[i] = i; shape(q, nv); break;
    }
    if (final) nv = 0;
}
/* What is known: number k is known_shapes[k], found through slots[], or by being the one after the last, as it nearly always is. */
typedef struct { u32 sum1, sum2, light, n; } known_t;
#define SLOTS 131072u                    /* twice the shapes, so that the one looked for is near its place */
static known_t *known_shapes; static u16 *slots; static u32 nknown, known_corners, expected;
static void shapes_forget(void) { memset(slots, 0, SLOTS * 2); nknown = known_corners = expected = 0; }
static void shapes_open(void) {
    memset(&pi_shapes, 0, sizeof pi_shapes); model_sent = 0;
    if (sizeof(void *) == 4) G(grHints)(HINT_SHAPES, (u32)(size_t)&pi_shapes);
    if (!pi_shapes.draw) return;
    if (!slots) { known_shapes = malloc(GS_SHAPE_NUMBERS * sizeof *known_shapes); slots = malloc(SLOTS * 2); }
    if (slots && known_shapes) shapes_forget(); else { pi_shapes.draw = NULL; note("OpenGL: not enough memory to remember shapes, so SHAPES=ON does nothing."); }
}
static int whole(float f, u32 *o) { bits_t b; b.f = f + 12582912.0f; b.u -= 0x4B400000u; *o = b.u; return b.u <= 255 && (float)b.i == f; }
static int teach(int fan) {                             /* -1 = not one the Pi can remember */
    static u32 c[2 * GS_SHAPE_MOST]; int i; u32 x, y, z, at; bits_t s, t; const tex_t *b = bounds[watching - 1];
    for (i = 0; i < ngiven; i++) {
        const shape_corner_t *p = &given[i];
        s.f = p->s * b->ss * 16 + 12582912.0f; t.f = p->t * b->ts * 16 + 12582912.0f; s.u -= 0x4B400000u; t.u -= 0x4B400000u;
        if (!whole(p->x, &x) || !whole(p->y, &y) || !whole(p->z, &z) || s.i != (s16)s.i || t.i != (s16)t.i) return -1;
        c[2 * i] = x | y << 8 | z << 16; c[2 * i + 1] = (s.u & 0xffff) | t.u << 16;
    }
    if (nknown == GS_SHAPE_NUMBERS || known_corners + ngiven > GS_SHAPE_CORNERS) shapes_forget();
    pi_shapes.keep(nknown | (fan ? GS_SHAPE_FAN : 0), c, ngiven);
    for (at = (sum1 ^ sum1 >> 16) & (SLOTS - 1); slots[at]; at = (at + 1) & (SLOTS - 1)) { }
    slots[at] = (u16)(nknown + 1); known_corners += ngiven;
    known_shapes[nknown].sum1 = sum1; known_shapes[nknown].sum2 = sum2; known_shapes[nknown].light = ~sum_light; known_shapes[nknown].n = ngiven;
    return (int)nknown++;
}
static int by_number(void) {                            /* 0 = to be drawn the ordinary way */
    known_t *k; int nr = (int)expected, u = watching - 1, fan = mode == GL_TRIANGLE_FAN;
    if (ngiven < 3) return 1;
    if (low_bits & 0xffff) return 0;
    sum2 += (u32)(ngiven << 1 | fan);
    if (nr >= (int)nknown || known_shapes[nr].sum1 != sum1 || known_shapes[nr].sum2 != sum2) {
        u32 at = (sum1 ^ sum1 >> 16) & (SLOTS - 1);
        for (;; at = (at + 1) & (SLOTS - 1)) {
            if (!slots[at]) { if ((nr = teach(fan)) < 0) return 0; break; }
            nr = slots[at] - 1; if (known_shapes[nr].sum1 == sum1 && known_shapes[nr].sum2 == sum2) break;
        }
    }
    expected = (u32)nr + 1; k = &known_shapes[nr];
    varies = 1; if (dirty || !last_varies || two || bounds[u]->addr[0] < 0) validate();
    if (!model_sent) {
        float m[GS_M_VALUES]; m[0] = vpx; m[1] = vpw; m[2] = vpy; m[3] = vph; m[4] = 1.0f / wscale; memcpy(m + GS_M_MATRIX, mvp, sizeof mvp);
        pi_shapes.model(m); model_sent = 1;
    }
    if (!pi_shapes.draw((u32)nr, k->light == sum_light ? NULL : given, ngiven)) return 0;
    k->light = sum_light; return 1;
}
/* It turns out to be another sort of shape: what was given so far, again. */
static void give_again(void) {
    int u = watching - 1, i; float c[4], st[2];
    memcpy(c, col, sizeof c); memcpy(st, st_now[u], sizeof st); watching = 0; varies = 0; nv = 0;
    for (i = 0; i < ngiven; i++) { const shape_corner_t *p = &given[i]; st_now[u][0] = p->s; st_now[u][1] = p->t; col[0] = col[1] = col[2] = p->light; col[3] = 1; glVertex3f(p->x, p->y, p->z); }
    memcpy(col, c, sizeof c); memcpy(st_now[u], st, sizeof st);
}
void APIENTRY glEnd(void) { if (watching) { if (by_number()) return; give_again(); } flush(1); }
#define ROL(v, n) ((v) << (n) | (v) >> (32 - (n)))
void APIENTRY glVertex3f(GLfloat x, GLfloat y, GLfloat z) {
    vert_t *p; const u32 *c = (const u32 *)col;
    if (watching) {
        if (ngiven < GS_SHAPE_MOST && !((c[0] ^ c[1]) | (c[0] ^ c[2]) | (c[3] ^ 0x3F800000u))) {
            shape_corner_t *o = &given[ngiven]; const u32 *in = (const u32 *)given_st; u32 a = *(u32 *)&x, b = *(u32 *)&y, d = *(u32 *)&z, s = in[0], t = in[1];
            *(u32 *)&o->x = a; *(u32 *)&o->y = b; *(u32 *)&o->z = d; *(u32 *)&o->s = s; *(u32 *)&o->t = t; *(u32 *)&o->light = c[0];
            low_bits |= a | b | d; a = a >> 16 | b; d = d >> 16 ^ s;
            sum1 = ROL(sum1, 7) + a; sum1 = ROL(sum1, 7) + d; sum1 = ROL(sum1, 7) + t; sum2 = ((sum2 * 5 + a) * 9 + d) * 5 + t; sum_light = ROL(sum_light, 5) + c[0];
            ngiven++; return;
        }
        give_again();
    }
    if (nv == 510) {                           /* 510 divides by 3 and by 2; long strips go on from their last two */
        flush(0);
        if (mode == GL_TRIANGLES || mode == GL_LINES || mode == GL_POINTS) nv = 0;
        else if (mode == GL_LINE_STRIP) { v[0] = v[509]; nv = 1; }
        else if (mode == GL_TRIANGLE_STRIP || mode == GL_QUAD_STRIP) { v[0] = v[508]; v[1] = v[509]; nv = 2; }
        else if (mode == GL_QUADS) { v[0] = v[508]; v[1] = v[509]; nv = 2; }
        else { v[1] = v[509]; nv = 2; }
    }
    p = &v[nv];
    if (!nv) { first_col[0] = c[0]; first_col[1] = c[1]; first_col[2] = c[2]; first_col[3] = c[3]; }
    else if (!varies && (c[0] != first_col[0] || c[1] != first_col[1] || c[2] != first_col[2] || c[3] != first_col[3])) varies = 1;
    p->x = mvp[0] * x + mvp[4] * y + mvp[8] * z + mvp[12]; p->y = mvp[1] * x + mvp[5] * y + mvp[9] * z + mvp[13];
    p->z = mvp[2] * x + mvp[6] * y + mvp[10] * z + mvp[14]; p->w = mvp[3] * x + mvp[7] * y + mvp[11] * z + mvp[15];
    p->st[0][0] = st_now[0][0]; p->st[0][1] = st_now[0][1]; p->st[1][0] = st_now[1][0]; p->st[1][1] = st_now[1][1];
    p->c[0] = col[0]; p->c[1] = col[1]; p->c[2] = col[2]; p->c[3] = col[3]; nv++;
}
void APIENTRY glVertex3fv(const GLfloat *p) { glVertex3f(p[0], p[1], p[2]); }
void APIENTRY glVertex2f(GLfloat x, GLfloat y) { glVertex3f(x, y, 0); }

void APIENTRY glVertex2fv(const GLfloat *p) { glVertex3f(p[0], p[1], 0); }
void APIENTRY glVertex2i(GLint x, GLint y) { glVertex3f((float)x, (float)y, 0); }
void APIENTRY glVertex3d(GLdouble x, GLdouble y, GLdouble z) { glVertex3f((float)x, (float)y, (float)z); }

/* ------------------------------------------------------------------ two textures at once, under both of its names */
static void pick(int u) { if (u >= 0 && u < 2) act = u; }
static void coord(int u, float s, float t) { if (u >= 0 && u < 2) { st_now[u][0] = s; st_now[u][1] = t; } }
void APIENTRY glSelectTextureSGIS(GLenum t) { pick((int)t - 0x835E); }
void APIENTRY glMTexCoord2fSGIS(GLenum t, GLfloat a, GLfloat b) { coord((int)t - 0x835E, a, b); }
void APIENTRY glActiveTextureARB(GLenum t) { pick((int)t - 0x84C0); }
void APIENTRY glMultiTexCoord2fARB(GLenum t, GLfloat a, GLfloat b) { coord((int)t - 0x84C0, a, b); }
void APIENTRY glMultiTexCoord2fvARB(GLenum t, const GLfloat *p) { coord((int)t - 0x84C0, p[0], p[1]); }

/* ------------------------------------------------------------------ vertex arrays */
typedef struct { int on, n, type, stride; const u8 *p; } array_t;
static array_t av, ac, ats[2]; static int client_unit;
static void set_array(array_t *a, int n, int type, int stride, const void *p) { a->n = n; a->type = type; a->p = p; a->stride = stride ? stride : n * (type == GL_UNSIGNED_BYTE ? 1 : 4); }
void APIENTRY glVertexPointer(GLint n, GLenum t, GLsizei s, const GLvoid *p) { set_array(&av, n, (int)t, s, p); }
void APIENTRY glColorPointer(GLint n, GLenum t, GLsizei s, const GLvoid *p) { set_array(&ac, n, (int)t, s, p); }
void APIENTRY glTexCoordPointer(GLint n, GLenum t, GLsizei s, const GLvoid *p) { set_array(&ats[client_unit], n, (int)t, s, p); }
static void client(GLenum a, int on) { if (a == GL_VERTEX_ARRAY) av.on = on; else if (a == GL_COLOR_ARRAY) ac.on = on; else if (a == GL_TEXTURE_COORD_ARRAY) ats[client_unit].on = on; }
void APIENTRY glEnableClientState(GLenum a) { client(a, 1); }
void APIENTRY glDisableClientState(GLenum a) { client(a, 0); }
void APIENTRY glArrayElement(GLint i) {
    if (ac.on) { const u8 *p = ac.p + i * ac.stride; if (ac.type == GL_UNSIGNED_BYTE) glColor4ub(p[0], p[1], p[2], ac.n == 4 ? p[3] : 255); else { const float *f = (const float *)p; glColor4f(f[0], f[1], f[2], ac.n == 4 ? f[3] : 1); } }
    { int u; for (u = 0; u < units; u++) if (ats[u].on) memcpy(st_now[u], ats[u].p + i * ats[u].stride, 8); }
    if (av.on) { const float *f = (const float *)(av.p + i * av.stride); glVertex3f(f[0], f[1], av.n > 2 ? f[2] : 0); }
}
void APIENTRY glDrawArrays(GLenum m, GLint f, GLsizei n) { glBegin(m); while (n-- > 0) glArrayElement(f++); glEnd(); }
void APIENTRY glDrawElements(GLenum m, GLsizei n, GLenum t, const GLvoid *p) {
    int i; glBegin(m);
    for (i = 0; i < n; i++) glArrayElement(t == GL_UNSIGNED_INT ? ((const int *)p)[i] : t == GL_UNSIGNED_SHORT ? ((const u16 *)p)[i] : ((const u8 *)p)[i]);
    glEnd();
}
void APIENTRY glClientActiveTextureARB(GLenum t) { if (t == 0x84C0 || t == 0x84C1) client_unit = (int)t - 0x84C0; }
void APIENTRY glLockArraysEXT(GLint f, GLsizei n) { (void)f; (void)n; }
void APIENTRY glUnlockArraysEXT(void) { }

/* ------------------------------------------------------------------ the rest */
int mgl_open(int w, int h) {
    static const short size[][3] = { { 320, 240, 1 }, { 512, 384, 3 }, { 640, 480, 7 }, { 800, 600, 8 }, { 1024, 768, 12 } };
    GrHwConfiguration hw; int i, k = 0;
    while (k < 4 && size[k][0] < w) k++;
    connect_glide(); G(grGlideInit)();
    if (!G(grSstQueryHardware)(&hw)) return 0;
    units = !hw.sst[0].type && hw.sst[0].u.voodoo.nTexelfx > 1 ? 2 : 1;
    G(grSstSelect)(0);
    if (!G(grSstWinOpen)(0, size[k][2], 0, 0, 0, 2, 1)) return 0;
    scr_w = size[k][0]; scr_h = size[k][1]; to_x = (float)scr_w / w; to_y = (float)scr_h / h; opened = 1; last_varies = -1; dirty = 3; tmu_size = (int)G(grTexMaxAddress)(0) + 8;
    for (cur = 0; cur < 2; cur++) glLoadIdentity();
    cur = 0; for (i = 0; i < TEXTURES; i++) { tex[i].addr[0] = tex[i].addr[1] = -1; tex[i].min = tex[i].mag = GL_LINEAR; }
    glViewport(0, 0, w, h); shapes_open();
    return 1;
}
void mgl_close(void) { if (opened) { opened = 0; G(grGlideShutdown)(); } }
void mgl_swap(int interval) { G(grBufferSwap)(interval); }
#define EXTENSIONS "GL_EXT_paletted_texture GL_EXT_shared_texture_palette GL_EXT_compiled_vertex_array GL_3DFX_set_global_palette"
const GLubyte *APIENTRY glGetString(GLenum n) {
    return (const GLubyte *)(n == GL_VENDOR ? "Glide ISA, 3Dfx compatible" /* Half-Life looks for the name here */ : n == GL_RENDERER ? "3Dfx Glide ISA MiniGL" : n == GL_VERSION ? "1.1" :
        n == GL_EXTENSIONS ? (units > 1 ? "GL_SGIS_multitexture GL_ARB_multitexture " EXTENSIONS : EXTENSIONS) : "");
}
void APIENTRY glReadPixels(GLint x, GLint y, GLsizei w, GLsizei h, GLenum f, GLenum t, GLvoid *p) { (void)x; (void)y; (void)t; memset(p, 0, w * h * (f == GL_RGB ? 3 : 4)); }
void APIENTRY glDrawBuffer(GLenum b) { if (opened) G(grRenderBuffer)(b != GL_FRONT && b != GL_FRONT_LEFT); }
GLenum APIENTRY glGetError(void) { return 0; }
void APIENTRY glGetIntegerv(GLenum p, GLint *o) { if (p == GL_MAX_TEXTURE_SIZE) *o = 256; else if (p == GL_VIEWPORT) memcpy(o, view, sizeof view); else if (p == 0x84E2) *o = units;   /* GL_MAX_TEXTURE_UNITS_ARB */
     else *o = 0; }
void APIENTRY glReadBuffer(GLenum b) { (void)b; }
void APIENTRY glFinish(void) { }
void APIENTRY glFlush(void) { }
void APIENTRY glHint(GLenum t, GLenum m) { (void)t; (void)m; }
void APIENTRY glPolygonMode(GLenum f, GLenum m) { (void)f; (void)m; }
