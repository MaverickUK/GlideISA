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
#include "quick.h"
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

#ifndef LOW_POINTERS
#define LOW_POINTERS (sizeof(void *) == 4)        /* an address can go through a Glide hint. The test says so itself */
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
typedef struct { void *lev[9]; int w, h, large, small_, aspect, fmt, addr[2], size, min, mag, clamp; float ss, ts; int regs_ok[2]; u32 regs[2][3]; } tex_t;     /* regs: see tex_api_t. regs_ok: the address + 1 they are for, 0 = not known */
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
    bound->regs_ok[0] = bound->regs_ok[1] = 0;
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
    if (f == GL_COLOR_INDEX || (f == GL_LUMINANCE && fmt == 3)) { memcpy(row + x, s, w); return; }
    if (f == GL_RGBA && fmt == 10) { const u32 *q = (const u32 *)s; for (; w > 0; w--) { u32 k = *q++; *d++ = (u16)((k >> 3 & 31) << 11 | (k >> 10 & 63) << 5 | (k >> 19 & 31)); } return; }      /* Quake II's light maps */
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
static void note(const char *t) { if (LOW_POINTERS) G(grHints)(HINT_NOTE, (u32)(size_t)t); }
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
    /* the same size again: what changed is enough */
    if (p && t->w && t->lev[l] && (t->w >> l ? t->w >> l : 1) == w && (t->h >> l ? t->h >> l : 1) == h && (f == GL_COLOR_INDEX) == (t->fmt == FMT_P8) && (l || choose(in, f, p, w, h, st) == t->fmt)) { glTexSubImage2D(tg, l, 0, 0, w, h, f, ty, p); return; }
    if (!l) {
        for (i = 0; i < 9; i++) { free(t->lev[i]); t->lev[i] = 0; }
        t->regs_ok[0] = t->regs_ok[1] = 0; t->w = w; t->h = h; t->large = t->small_ = 8 - bits(big); t->aspect = 3 - (bits(w) - bits(h));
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
    if (l) { t->small_ = t->large + l; t->regs_ok[0] = t->regs_ok[1] = 0; }
    t->addr[0] = t->addr[1] = -1; dirty |= DIRTY_TEX;
}
#define GS_TEXEL_DWORDS 128                /* of a row: 256 texels of two bytes */
static tex_api_t pi_texels;
static void changed(tex_t *t, int l, u32 from, u32 to) {        /* dwords of level l */
    int j, rb = row_bytes(t, l);
    for (j = 0; j < units; j++) if (t->addr[j] >= 0) {
        if (pi_texels.part) pi_texels.part(j, (u32)t->addr[j], t->large + l, t->large, t->aspect, t->fmt, t->lev[l], from, to - from);
        else { int first = (int)from * 4 / rb, last = ((int)to * 4 - 1) / rb; G(grTexDownloadMipMapLevelPartial)(j, t->addr[j], t->large + l, t->large, t->aspect, t->fmt, 3, (u8 *)t->lev[l] + first * rb, first, last); }
    }
}
void APIENTRY glTexSubImage2D(GLenum tg, GLint l, GLint x, GLint y, GLsizei w, GLsizei h, GLenum f, GLenum ty, const GLvoid *p) {
    static u32 line[GS_TEXEL_DWORDS]; tex_t *t = bound; int j, rb, st = src_stride(f, w), tw, th; u32 a, b, from = 0, to = 0;
    if (tg != GL_TEXTURE_2D || !t->w || l < 0 || l > 8 || !t->lev[l] || ty != GL_UNSIGNED_BYTE || (f == GL_COLOR_INDEX) != (t->fmt == FMT_P8)) return;
    tw = t->w >> l ? t->w >> l : 1; th = t->h >> l ? t->h >> l : 1;
    if (x < 0 || y < 0 || w < 1 || h < 1 || x + w > tw || y + h > th) return;
    rb = row_bytes(t, l);
    if (rb < 4) {
        for (j = 0; j < h; j++) store((u8 *)t->lev[l] + (y + j) * rb, x, w, t->fmt, (const u8 *)p + j * st, f);
        for (j = 0; j < units; j++) if (t->addr[j] >= 0) G(grTexDownloadMipMapLevelPartial)(j, t->addr[j], t->large + l, t->large, t->aspect, t->fmt, 3, (u8 *)t->lev[l] + y * rb, y, y + h - 1);
        return;
    }
    /* Only what changes is sent. Quake II gives all its flickering light maps again in every frame: 28 KB, of which 150 bytes are new. */
    a = x << (t->fmt >= 8) >> 2; b = (((x + w) << (t->fmt >= 8)) + 3) >> 2;
    for (j = 0; j < h; j++) {
        u32 *d = (u32 *)((u8 *)t->lev[l] + (y + j) * rb), at = (u32)(y + j) * (u32)(rb >> 2), i;
        line[a] = d[a]; line[b - 1] = d[b - 1]; store((u8 *)line, x, w, t->fmt, (const u8 *)p + j * st, f);
        for (i = a; i < b; i++) if (line[i] != d[i]) {
            d[i] = line[i];
            if (to && at + i > to + 2) { changed(t, l, from, to); to = 0; }     /* another command takes two dwords itself */
            if (!to) from = at + i;
            to = at + i + 1;
        }
    }
    if (to) changed(t, l, from, to);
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
    if (t->regs_ok[u] == t->addr[u] + 1) { pi_texels.set(u, t->regs[u]); return; }
    info(t, &i); G(grTexSource)(u, t->addr[u], 3, &i);
    G(grTexFilterMode)(u, t->min == GL_LINEAR || t->min == GL_LINEAR_MIPMAP_NEAREST || t->min == GL_LINEAR_MIPMAP_LINEAR, t->mag == GL_LINEAR);
    G(grTexClampMode)(u, t->clamp, t->clamp); G(grTexMipMapMode)(u, mip, 0);
    if (pi_texels.part) { pi_texels.get(u, t->regs[u]); t->regs_ok[u] = t->addr[u] + 1; }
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
static vert_t v[VERTS]; static int nv, mode; static float st_now[2][2]; static u32 first_col[4]; static int col_new = 1;    /* col was set since a wall last used it */
static int watching, ngiven; static void wall_again(void), give_again(void), spark_watch(void), spark_ordinary(void), spark_corner(void);
/* Corners are kept here between glBegin and glEnd while it may be something the Pi remembers. given_at == given_end: no more, or not watching. */
static shape_corner_t given[GS_SHAPE_MOST]; static u32 *given_at, *given_end;
#define GIVEN() (ngiven = (int)((given_at - (u32 *)given) >> 3))
#define BITS(f) (*(const u32 *)&(f))
#define NOT_GREY(c) (((c)[0] ^ (c)[1]) | ((c)[0] ^ (c)[2]) | ((c)[3] ^ 0x3F800000u))
static void other_colour(u32 r, u32 g, u32 b, u32 a) {  /* while watching */
    if (watching > 2) { if (given_at != (u32 *)given) wall_again(); }           /* not of one colour after all. Its corners so far had the old one */
    else if ((r ^ g) | (r ^ b) | (a ^ 0x3F800000u)) give_again();
}
#define COLOUR(r, g, b, a) { u32 *o_ = (u32 *)col, r_ = r, g_ = g, b_ = b; if (watching) other_colour(r_, g_, b_, a); o_[0] = r_; o_[1] = g_; o_[2] = b_; o_[3] = a; col_new = 1; }
void APIENTRY glColor4f(GLfloat r, GLfloat g, GLfloat b, GLfloat a) COLOUR(BITS(r), BITS(g), BITS(b), BITS(a))
void APIENTRY glColor3f(GLfloat r, GLfloat g, GLfloat b) COLOUR(BITS(r), BITS(g), BITS(b), 0x3F800000u)
void APIENTRY glColor4fv(const GLfloat *c) { glColor4f(c[0], c[1], c[2], c[3]); }
void APIENTRY glColor3fv(const GLfloat *c) { glColor4f(c[0], c[1], c[2], 1); }
static float part[256];                                 /* n / 255: a division takes a Pentium 39 clocks */
void APIENTRY glColor4ub(GLubyte r, GLubyte g, GLubyte b, GLubyte a) { glColor4f(part[r], part[g], part[b], part[a]); }
void APIENTRY glColor3ub(GLubyte r, GLubyte g, GLubyte b) { glColor4ub(r, g, b, 255); }
void APIENTRY glColor4ubv(const GLubyte *c) { glColor4ub(c[0], c[1], c[2], c[3]); }
void APIENTRY glColor3ubv(const GLubyte *c) COLOUR(BITS(part[c[0]]), BITS(part[c[1]]), BITS(part[c[2]]), 0x3F800000u)
void APIENTRY glTexCoord2f(GLfloat s, GLfloat t) { st_now[0][0] = s; st_now[0][1] = t; }
void APIENTRY glTexCoord2fv(const GLfloat *p) { glTexCoord2f(p[0], p[1]); }
/* Models: with GLIDEISA.CFG's SHAPES=ON the Pi remembers their strips and fans. A game draws a model by giving all its corners again, and here they only
 * go through a checksum, of the kind already used for textures: a known one is drawn by its number, and nothing is transformed on the PC. For that a shape's
 * x, y, z must be whole numbers from 0 to 255, as in Quake's models, and its colours grey. Any other takes the ordinary way. */
static shape_api_t pi_shapes;              /* watching: 1, 2: the texture unit of the shape being given. 3: a wall, WALL_TWO: one with two textures */
/* Walls, floors and so on, which stay where they are: the same, for flat polygons of one colour, with any corners and up to two textures. Those are sent
 * exactly as they are, the second time they are seen: water, whose texture moves all the time, never is. */
#define WALL_TWO 4
#define SPARK 5                            /* watching: a triangle that may be a particle */
static wall_api_t pi_walls; static int wall_two, given_u;     /* given_u: the texture unit, if it is only one */
static u32 sum1, sum2, sum_st, sum_light;
#define ROL(v, n) ((v) << (n) | (v) >> (32 - (n)))
static void watch(void) {
    int u = on_texs[0] ? 0 : 1;
    if (!in_use(u) || in_use(1 - u) || NOT_GREY((const u32 *)col)) return;
    watching = u + 1; given_u = u; given_at = (u32 *)given; given_end = (u32 *)(given + GS_SHAPE_MOST);
}
static void watch_wall(void) {
    int a = in_use(0), b = in_use(1);
    if (!(a | b)) return;
    watching = 3; given_u = a ? 0 : 1; wall_two = a & b; given_at = (u32 *)given; given_end = (u32 *)(given + (mode == GL_QUADS ? 4 : GS_WALL_MOST));
    if (wall_two) watching = WALL_TWO;
}
/* The checksums, once all corners are there. An ordinary compiler's way first, and then a Pentium's. */
#define CORNER ((int)(sizeof(shape_corner_t) / 4))
#ifndef __WATCOMC__
static u32 sums_wall(u32 *s, const u32 *p, int n) {     /* s: sum1, sum2, sum_st */
    u32 a = s[0], b = s[1], c = s[2];
    for (; n; n--, p += CORNER) { a = ROL(a, 7) + p[0]; b = b * 9 + p[1]; a = ROL(a, 7) + p[2]; b = b * 9 + (p[0] ^ p[2]); c = ROL(c, 7) + p[3]; c = ROL(c, 7) + p[4]; }
    s[0] = a; s[1] = b; return s[2] = c;
}
static u32 sums_two(u32 c, const u32 *p, int n) { for (; n; n--, p += CORNER) { c = ROL(c, 7) + p[5]; c = ROL(c, 7) + p[6]; } return c; }
static u32 sums_shape(u32 *s, const u32 *p, int n) {    /* s: sum1, sum2. Gives back how light they are */
    u32 a = s[0], b = s[1], c = 0, k;
    for (; n; n--, p += CORNER) { k = ROL(p[0], 16) ^ p[1]; a = ROL(a, 7) + k; b = b * 5 + k; k = ROL(p[2], 16) ^ p[3]; a = ROL(a, 7) + k; b = b * 9 + k; k = p[4]; a = ROL(a, 7) + k; b = b * 5 + k; c = ROL(c, 5) + p[7]; }
    s[0] = a; s[1] = b; return c;
}
#else
u32 sums_wall(u32 *s, const u32 *p, int n);
#pragma aux sums_wall = "push ebp" "mov ebp,eax" "mov eax,[ebp]" "mov ebx,[ebp+4]" "mov edx,[ebp+8]" \
    "next: mov edi,[esi]" "lea ebx,[ebx+ebx*8]" "rol eax,7" "add eax,edi" "add ebx,[esi+4]" "rol eax,7" "xor edi,[esi+8]" "lea ebx,[ebx+ebx*8]" "add eax,[esi+8]" "add ebx,edi" \
    "rol edx,7" "mov edi,[esi+12]" "add esi,32" "add edx,edi" "mov edi,[esi-16]" "rol edx,7" "add edx,edi" "dec ecx" "jnz next" \
    "mov [ebp],eax" "mov [ebp+4],ebx" "mov [ebp+8],edx" "mov eax,edx" "pop ebp" __parm [__eax] [__esi] [__ecx] __value [__eax] __modify [__ebx __ecx __edx __esi __edi]
u32 sums_two(u32 c, const u32 *p, int n);
#pragma aux sums_two = "next: rol eax,7" "mov edx,[esi+20]" "add esi,32" "add eax,edx" "mov edx,[esi-8]" "rol eax,7" "add eax,edx" "dec ecx" "jnz next" __parm [__eax] [__esi] [__ecx] __value [__eax] __modify [__ecx __edx __esi]
u32 sums_shape(u32 *s, const u32 *p, int n);
#pragma aux sums_shape = "push ebp" "mov ebp,eax" "mov eax,[ebp]" "mov ebx,[ebp+4]" "xor edx,edx" \
    "next: mov edi,[esi]" "lea ebx,[ebx+ebx*4]" "rol edi,16" "rol eax,7" "xor edi,[esi+4]" "add eax,edi" "add ebx,edi" \
    "mov edi,[esi+8]" "lea ebx,[ebx+ebx*8]" "rol edi,16" "rol eax,7" "xor edi,[esi+12]" "add eax,edi" "add ebx,edi" \
    "mov edi,[esi+16]" "lea ebx,[ebx+ebx*4]" "rol eax,7" "add eax,edi" "add ebx,edi" "rol edx,5" "mov edi,[esi+28]" "add esi,32" "add edx,edi" "dec ecx" "jnz next" \
    "mov [ebp],eax" "mov [ebp+4],ebx" "mov eax,edx" "pop ebp" __parm [__eax] [__esi] [__ecx] __value [__eax] __modify [__ebx __ecx __edx __esi __edi]
#endif
static void unit1_only(void) { int i; for (i = 0; i < ngiven; i++) { given[i].s = given[i].s1; given[i].t = given[i].t1; } }
void APIENTRY glBegin(GLenum m) {
    mode = m; nv = 0; varies = 0; watching = 0; given_at = given_end = NULL;
    if (!mvp_ok) { mul(mvp, mat[1][top[1]], mat[0][top[0]]); mvp_ok = 1; model_sent = 0; }
    if (!pi_shapes.draw) return;
    if (m == GL_POLYGON || m == GL_QUADS) { if (pi_walls.draw) watch_wall(); } else if (m == GL_TRIANGLE_STRIP || m == GL_TRIANGLE_FAN) watch(); else if (m == GL_TRIANGLES) spark_watch();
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
/* With our own Glide: corners as they are sent (shape_api.h), so nothing is turned into a GrVertex and back. */
static mesh_api_t pi_mesh; static int meshing; static mesh_corner_t mesh[VERTS], pieces[VERTS + 8]; static float mesh_x, mesh_y, mesh_sx, mesh_sy, mesh_s[2], mesh_t[2];
#define MAGIC 12582912.0f                  /* 1.5 * 2^23: the whole part of what is added to it is in its low bits */
#define WHOLE_OF(b) ((b).i - 0x4B400000)
static void mesh_setup(void) {
    int i; meshing = pi_mesh.start && use_st && pi_mesh.start(); if (!meshing) return;
    mesh_x = vpx * 16 + MAGIC; mesh_y = vpy * 16 + MAGIC; mesh_sx = vpw * 16; mesh_sy = vph * 16; for (i = 0; i < 2; i++) { mesh_s[i] = su[i] * 16; mesh_t[i] = sv[i] * 16; }
}
/* A texture looks the same 256 further on, and s and t must fit in 16 bits with 4 after the point. 0 = they do not. */
static int mesh_fit(mesh_corner_t *m, int n) {
    int i, s0, t0, s1, t1; const tex_t *a = bounds[use_st == 2 || two], *b = bounds[0];
    for (i = 0; i < n; i++) if ((u32)(m[i].s + 32700) > 65400u || (u32)(m[i].t + 32700) > 65400u || (u32)(m[i].s1 + 32700) > 65400u || (u32)(m[i].t1 + 32700) > 65400u) break;
    if (i == n) return 1;
    s0 = a->clamp ? 0 : (m->s + 2048) & ~4095; t0 = a->clamp ? 0 : (m->t + 2048) & ~4095; s1 = !two || b->clamp ? 0 : (m->s1 + 2048) & ~4095; t1 = !two || b->clamp ? 0 : (m->t1 + 2048) & ~4095;
    for (i = 0; i < n; i++) {
        m[i].s -= s0; m[i].t -= t0; m[i].s1 -= s1; m[i].t1 -= t1;
        if ((u32)(m[i].s + 32700) > 65400u || (u32)(m[i].t + 32700) > 65400u || (u32)(m[i].s1 + 32700) > 65400u || (u32)(m[i].t1 + 32700) > 65400u) return 0;
    }
    return 1;
}
static int too_big;                        /* a number beyond what MAGIC can do */
static void corner_of(mesh_corner_t *o, const vert_t *p) {
    float w = 1.0f / p->w; bits_t a, b, d; const float *st = p->st[use_st >> 1];
    d.f = p->w; if (d.i < 0x3A83126F) too_big = -1;          /* 0.001 */
    a.f = p->x * w * mesh_sx + mesh_x; b.f = mesh_y - p->y * w * mesh_sy; d.f = w * per_w;
    o->x = WHOLE_OF(a); o->y = WHOLE_OF(b); o->w = GS_STEP(d.u); o->tag = 0; o->c = 0; o->s1 = o->t1 = 0;
    a.f = st[0] * mesh_s[0] + MAGIC; b.f = st[1] * mesh_t[0] + MAGIC; o->s = WHOLE_OF(a); o->t = WHOLE_OF(b); too_big |= (o->s + 0x3e0000) | (o->t + 0x3e0000);
    if (use_st == 3) { a.f = p->st[0][0] * mesh_s[1] + MAGIC; b.f = p->st[0][1] * mesh_t[1] + MAGIC; o->s1 = WHOLE_OF(a); o->t1 = WHOLE_OF(b); too_big |= (o->s1 + 0x3e0000) | (o->t1 + 0x3e0000); }
    if (varies) o->c = pack(p->c);
}
#define TOO_BIG (too_big & 0xff800000)
#define OF_WHAT (mode == GL_POLYGON || mode == GL_QUADS ? 1 : 2)          /* a wall, or a piece of a model that is cut */
static void convex(const vert_t *const *in, int n) {
    int i, k, all = 0, any = 0; const vert_t *a; vert_t *o;
    if (n < 3) return;
    for (i = 0; i < n; i++) { int c = code(in[i]); any |= c; all = i ? all & c : c; }
    if (all) return;
    if (!any) {
        if (meshing) { too_big = 0; for (i = 0; i < n; i++) corner_of(&pieces[i], in[i]); if (!TOO_BIG && mesh_fit(pieces, n)) { pi_mesh.fan(pieces, n, OF_WHAT); return; } }
        for (i = 0; i < n; i++) project(&g[i], in[i]);
    } else {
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
        if (meshing) { too_big = 0; for (i = 0; i < n; i++) corner_of(&pieces[i], &a[i]); if (!TOO_BIG && mesh_fit(pieces, n)) { pi_mesh.fan(pieces, n, OF_WHAT); return; } }
        for (i = 0; i < n; i++) project(&g[i], &a[i]);
    }
    if (n == 3) G(grDrawTriangle)(&g[0], &g[1], &g[2]); else if (n <= 100) G(grDrawPolygonVertexList)(n, g);
    else for (i = 1; i + 1 < n; i++) G(grDrawTriangle)(&g[0], &g[i], &g[i + 1]);
}
/* Shapes share vertices, so each is made ready for Glide once, when the first shape that lies wholly in view uses it. */
static GrVertex ready[VERTS]; static u8 known[VERTS];          /* code(), and whether it is in ready */
#define IS_READY 0x80
#define IS_MESH 0x40                       /* the same for mesh */
static void shape(const int *q, int n) {
    int i, all = 0x1f, any = 0;
    for (i = 0; i < n; i++) { int c = known[q[i]]; all &= c; any |= c; }
    if (all) return;
    if (any & 0x1f || n > 100) { static const vert_t *p[VERTS]; for (i = 0; i < n; i++) p[i] = &v[q[i]]; convex(p, n); return; }
    if (meshing && n <= 4) {
        u32 far_ = 0; too_big = 0;
        for (i = 0; i < n; i++) { mesh_corner_t *m = &mesh[q[i]]; if (!(known[q[i]] & IS_MESH)) { corner_of(m, &v[q[i]]); known[q[i]] |= IS_MESH; } far_ |= (u32)(m->s + 0x4000) | (u32)(m->t + 0x4000) | (u32)(m->s1 + 0x4000) | (u32)(m->t1 + 0x4000); }
        if (far_ <= 0x7fffu && !TOO_BIG) { pi_mesh.tri(&mesh[q[0]], &mesh[q[1]], &mesh[q[2]]); if (n == 4) pi_mesh.tri(&mesh[q[0]], &mesh[q[2]], &mesh[q[3]]); return; }
    }
    for (i = 0; i < n; i++) if (!(known[q[i]] & IS_READY)) { project(&ready[q[i]], &v[q[i]]); known[q[i]] |= IS_READY; }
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
/* All corners are in view: as they are, each once. 0 = not that way. */
static int mesh_all(void) {
    int i;
    if (mode == GL_QUAD_STRIP && nv & 1) return 0;
    too_big = 0; for (i = 0; i < nv; i++) corner_of(&mesh[i], &v[i]);
    if (TOO_BIG || !mesh_fit(mesh, nv)) return 0;
    switch (mode) {
    case GL_TRIANGLES: for (i = 0; i + 2 < nv; i += 3) pi_mesh.tri(&mesh[i], &mesh[i + 1], &mesh[i + 2]); break;
    case GL_QUADS: for (i = 0; i + 3 < nv; i += 4) pi_mesh.fan(&mesh[i], 4, 1); break;
    case GL_TRIANGLE_STRIP: case GL_QUAD_STRIP: pi_mesh.strip(mesh, nv); break;
    default: pi_mesh.fan(mesh, nv, mode == GL_POLYGON);
    }
    return 1;
}
/* The game may have chosen another colour since the corners that are waiting. */
static void validate_held(void) { float c[4]; if (varies) { validate(); return; } memcpy(c, col, sizeof c); memcpy(col, first_col, sizeof c); validate(); memcpy(col, c, sizeof c); }
static void flush(int final) {
    static int q[VERTS]; int i;
    if (mode < GL_TRIANGLES && nv) {
        validate_held(); project_setup(); if (on_cull) { G(grCullMode)(0); dirty |= DIRTY_STATE; }
        if (mode == GL_POINTS) for (i = 0; i < nv; i++) point(&v[i]);
        else for (i = 0; i + 1 < nv; i += mode == GL_LINES ? 2 : 1) line(&v[i], &v[i + 1]);
        if (mode == GL_LINE_LOOP && final && nv > 2) line(&v[nv - 1], &v[0]);
        if (final) nv = 0;
        return;
    }
    if (nv < 3) { if (final) nv = 0; return; }
    /* Half-Life's models are little strips, some of one colour and some not. To change over for each takes more than a colour for each corner, which costs nothing if it stays the same. */
    if (!varies && last_varies == 1 && nv <= 64 && !(in_use(0) && in_use(1))) varies = 1;
    validate_held(); project_setup();
    mesh_setup();
    { int any = 0, all = 31; for (i = 0; i < nv; i++) { int c = code(&v[i]); known[i] = (u8)c; any |= c; all &= c; }
      if (all) { if (final) nv = 0; return; }
      if (meshing && !any && mesh_all()) { if (final) nv = 0; return; } }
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
static void poses_forget(void), tables_forget(void);
static void shapes_forget(void) { memset(slots, 0, SLOTS * 2); nknown = known_corners = expected = 0; poses_forget(); }
static void shapes_open(void) {
    memset(&pi_shapes, 0, sizeof pi_shapes); model_sent = 0; tables_forget();
    if (LOW_POINTERS) G(grHints)(HINT_SHAPES, (u32)(size_t)&pi_shapes);
    if (!pi_shapes.draw) return;
    if (!slots) { known_shapes = malloc(GS_SHAPE_NUMBERS * sizeof *known_shapes); slots = malloc(SLOTS * 2); }
    if (slots && known_shapes) shapes_forget(); else { pi_shapes.draw = NULL; note("OpenGL: not enough memory to remember shapes, so SHAPES=ON does nothing."); }
}
static int whole(float f, u32 *o) { bits_t b; b.f = f + 12582912.0f; b.u -= 0x4B400000u; *o = b.u; return b.u <= 255 && (float)b.i == f; }
static int teach(int fan) {                             /* -1 = not one the Pi can remember */
    static u32 c[2 * GS_SHAPE_MOST]; int i; u32 x, y, z, at; bits_t s, t; const tex_t *b = bounds[given_u];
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
static void send_model(void) {
    float m[GS_M_VALUES];
    m[0] = vpx; m[1] = vpw; m[2] = vpy; m[3] = vph; m[4] = 1.0f / wscale; memcpy(m + GS_M_MATRIX, mvp, sizeof mvp);
    pi_shapes.model(m); model_sent = 1;
}
static int by_number(void) {                            /* 0 = to be drawn the ordinary way */
    known_t *k; int nr = (int)expected, u = given_u, fan = mode == GL_TRIANGLE_FAN; u32 s[2];
    if (GIVEN() < 3) return 1;
    if (u) unit1_only();
    s[0] = s[1] = BITS(bounds[u]->ss) ^ BITS(bounds[u]->ts) >> 3; sum_light = sums_shape(s, (const u32 *)given, ngiven); sum1 = s[0]; sum2 = s[1] + (u32)(ngiven << 1 | fan);
    if (nr >= (int)nknown || known_shapes[nr].sum1 != sum1 || known_shapes[nr].sum2 != sum2) {
        u32 at = (sum1 ^ sum1 >> 16) & (SLOTS - 1);
        for (;; at = (at + 1) & (SLOTS - 1)) {
            if (!slots[at]) { if ((nr = teach(fan)) < 0) return 0; break; }
            nr = slots[at] - 1; if (known_shapes[nr].sum1 == sum1 && known_shapes[nr].sum2 == sum2) break;
        }
    }
    expected = (u32)nr + 1; k = &known_shapes[nr];
    varies = 1; if (dirty || !last_varies || two || bounds[u]->addr[0] < 0) validate();
    if (!model_sent) send_model();
    if (!pi_shapes.draw((u32)nr, k->light == sum_light ? NULL : given, ngiven)) return 0;
    k->light = sum_light; return 1;
}
/* It turns out to be another sort of shape: what was given so far, again. */
static void give_again(void) {
    int u = given_u, i; float c[4], st[2];
    if (given_at) { GIVEN(); if (u) unit1_only(); }     /* not yet done by by_number */
    memcpy(c, col, sizeof c); memcpy(st, st_now[u], sizeof st); watching = 0; given_at = given_end = NULL; varies = 0; nv = 0;
    for (i = 0; i < ngiven; i++) { const shape_corner_t *p = &given[i]; st_now[u][0] = p->s; st_now[u][1] = p->t; col[0] = col[1] = col[2] = p->light; col[3] = 1; glVertex3f(p->x, p->y, p->z); }
    memcpy(col, c, sizeof c); memcpy(st_now[u], st, sizeof st);
}
/* Walls are found by their checksums only: 64 bits, and the odds of two alike among 16,383 are one in a hundred thousand million. */
typedef struct { u32 sum1, sum2, nr, st; } wall_t;        /* st: for one that flows, its s and t as the Pi has them, a sum */
#define WALL_SLOTS 32768u
#define ONCE 4096u
#define WAYS 4u                            /* walls that share a place in once[] and still[]: with one, two of them would push each other out for ever */
#define ONCE_AT(k) (((k) * 0x9E3779B1u >> 20) & ~(WAYS - 1))
static wall_t *walls; static struct { u32 sum1, sum2; } *once; static u32 nwalls, wall_floats;       /* once: seen, but not sent yet */
static struct { u32 sum, times; } *still;                                   /* seen with one s and t after another */
static u32 wall_age = 1;                                                     /* one more each time they are forgotten */
static void walls_forget(void) { wall_age++; memset(walls, 0, WALL_SLOTS * sizeof *walls); memset(once, 0, ONCE * sizeof *once); memset(still, 0, ONCE * sizeof *still); nwalls = wall_floats = 0; }
static void walls_open(void) {
    memset(&pi_walls, 0, sizeof pi_walls);
    if (LOW_POINTERS) G(grHints)(HINT_WALLS, (u32)(size_t)&pi_walls);
    if (!pi_walls.draw) return;
    if (!walls) { walls = malloc(WALL_SLOTS * sizeof *walls); once = malloc(ONCE * sizeof *once); still = malloc(ONCE * sizeof *still); }
    if (walls && once && still) walls_forget(); else { pi_walls.draw = NULL; note("OpenGL: not enough memory to remember walls."); }
}
static void teach_wall(void) {
    static float c[GS_WALL_MOST * 7]; float *o = c; int i, k; const tex_t *a = wall_two ? bounds[1] : bounds[given_u], *b = bounds[0];
    for (i = 0; i < ngiven; i++) {
        const float *p = &given[i].x;
        for (k = 0; k < 3; k++) *o++ = p[k];
        if (wall_two) { *o++ = p[5] * a->ss; *o++ = p[6] * a->ts; *o++ = p[3] * b->ss; *o++ = p[4] * b->ts; } else { *o++ = p[3] * a->ss; *o++ = p[4] * a->ts; }
    }
    pi_walls.keep(nwalls | (wall_two ? GS_WALL_TWO : 0), c, (int)(o - c)); wall_floats += (u32)(o - c);
}
/* Keys: p1, p2 = where the corners are, st = their s and t. A wall is known by all three. One that flows is known by p1 and p2: it was seen four times with another s and t. */
#define FLOWING 0x80000000u
static int seen_once(u32 a, u32 b) {                    /* 1 = seen before. If not, noted, and the oldest one there goes */
    u32 at = ONCE_AT(a + b), i;
    for (i = 0; i < WAYS; i++) if (once[at + i].sum1 == a && once[at + i].sum2 == b) return 1;
    for (i = WAYS - 1; i; i--) once[at + i] = once[at + i - 1];
    once[at].sum1 = a; once[at].sum2 = b; return 0;
}
static u32 seen_still(u32 f, u32 a) {                   /* how many times with another s and t, this one included */
    u32 at = ONCE_AT(f), i; f ^= a;
    for (i = 0; i < WAYS; i++) if (still[at + i].sum == f) return ++still[at + i].times;
    for (i = WAYS - 1; i; i--) still[at + i] = still[at + i - 1];
    still[at].sum = f; return still[at].times = 1;
}
static u32 wall_find(u32 a, u32 b) {                    /* its place in walls[], or a free one */
    u32 at = (a ^ ROL(b, 11)) * 0x9E3779B1u >> 17;           /* whole numbers leave the low bits of a float at 0 */
    while ((walls[at].sum1 != a || walls[at].sum2 != b) && (walls[at].sum1 | walls[at].sum2)) at = (at + 1) & (WALL_SLOTS - 1);
    return at;
}
static int wall_taught(u32 at, u32 a, u32 b) {
    if (nwalls == GS_WALL_NUMBERS || wall_floats + GS_WALL_MOST * 7 > GS_WALL_FLOATS) { walls_forget(); return 0; }
    teach_wall(); walls[at].sum1 = a; walls[at].sum2 = b; walls[at].nr = nwalls++; walls[at].st = 0; return 1;
}
static int flow(u32 nr) {
    static u32 st[GS_WALL_MOST]; const tex_t *t = bounds[given_u]; float ks = t->ss * 16, kt = t->ts * 16; int i, s0 = 0, t0 = 0;
    for (i = 0; i < ngiven; i++) {
        bits_t s, v; s.f = given[i].s * ks + 12582912.0f; v.f = given[i].t * kt + 12582912.0f; s.u -= 0x4B400000u; v.u -= 0x4B400000u;
        if (!i) { s0 = s.i & ~4095; t0 = v.i & ~4095; if (t->clamp && (s0 | t0)) return 0; }    /* 256 further on a texture looks the same */
        s.i -= s0; v.i -= t0;
        if ((u32)(s.i + 0x8000) > 0xffffu || (u32)(v.i + 0x8000) > 0xffffu) return 0;
        st[i] = (s.u & 0xffff) | v.u << 16;
    }
    return pi_walls.flow(nr, st, ngiven);
}
static int wobbles; static u32 wobble[4];              /* mgl_wave, mgl_water, mgl_sky: GS_WALLS_WAVE and so on, and the floats that go with it */
static u32 last_wall; static int wall_sure;       /* wall_sure: known to stay as it is, so taught at once */
static int wall_out(u32 nr, int flows) {
    varies = 0;
    if (dirty || last_varies || wall_two != two || col_new || (wall_two ? bounds[0]->addr[1] < 0 || bounds[1]->addr[0] < 0 : bounds[given_u]->addr[0] < 0)) { validate(); col_new = 0; }
    if (!model_sent) send_model();
    return wobbles ? pi_walls.wave(nr, (u32)wobbles, wobble, ngiven) : flows ? flow(nr) : pi_walls.draw(nr, wall_two, ngiven);
}
static int wall_by_number(void) {                       /* 0 = to be drawn the ordinary way */
    static int flowed; u32 at, a, b, f, s[3]; int flows = 0; const tex_t *t0 = bounds[given_u];
    if (GIVEN() < 3) return 1;
    if (!wall_two && given_u) unit1_only();
    s[0] = s[1] = 0; s[2] = BITS(t0->ss) + ROL(BITS(t0->ts), 9) + (u32)wall_two;
    if (wall_two) s[2] += ROL(BITS(bounds[1]->ss), 5) + ROL(BITS(bounds[1]->ts), 17);
    sums_wall(s, (const u32 *)given, ngiven); if (wall_two) s[2] = sums_two(s[2], (const u32 *)given, ngiven);
    sum1 = s[0]; sum2 = s[1]; sum_st = s[2]; a = sum1 + (u32)ngiven; b = sum2 ^ sum_st; f = sum2 ^ FLOWING;
    if (!(a | b)) b = 1;
    if (flowed && !wall_two) { at = wall_find(a, f); if (walls[at].sum1 | walls[at].sum2) { flows = 1; goto found; } }        /* water comes in many pieces */
    at = wall_find(a, b);
    if (!(walls[at].sum1 | walls[at].sum2)) {
        if (!flowed && !wall_two) { u32 k = wall_find(a, f); if (walls[k].sum1 | walls[k].sum2) { at = k; flows = 1; goto found; } }
        if (wall_sure || seen_once(a, b)) { if (!wall_taught(at, a, b)) return 0; goto found; }
        if (wall_two) return 0;
        if (seen_still(f, a) < 4 && !flowed) return 0;              /* the one before it did: this is water too */
        at = wall_find(a, f); if (!wall_taught(at, a, f)) return 0;
        flows = 1;
    }
found:
    flowed = flows; last_wall = walls[at].nr | (u32)flows << 31;
    if (!flows) return wall_out(walls[at].nr, 0);
    if (walls[at].st == sum_st && sum_st) return wall_out(walls[at].nr, 0);     /* a letter that is still there */
    if (!wall_out(walls[at].nr, 1)) return 0;
    walls[at].st = sum_st; return 1;
}
static void wall_again(void) {
    int i, two_ = wall_two, u = given_u; float st[2][2];
    if (watching == SPARK) { spark_ordinary(); return; }
    GIVEN(); if (!two_ && u) unit1_only();
    memcpy(st, st_now, sizeof st); watching = 0; given_at = given_end = NULL; nv = 0;
    for (i = 0; i < ngiven; i++) {
        const shape_corner_t *p = &given[i];
        if (two_) memcpy(st_now, &p->s, sizeof st_now); else { st_now[u][0] = p->s; st_now[u][1] = p->t; }
        glVertex3f(p->x, p->y, p->z);
    }
    memcpy(st_now, st, sizeof st);
}
/* Particles: a game gives a little triangle that faces the player for each, with the same texture, in one glBegin. The Pi gets a point, a size and the number
 * of a colour: 8 bytes, and only one corner is worked out here. One that crosses the edge of the view goes the ordinary way. */
#define SPARKS 200                         /* in one command */
static spark_api_t pi_sparks; static u32 spark_list[3 + 2 * SPARKS + 4], spark_colours[256], spark_st[6]; static int spark_n, spark_flags, sparked;
static int spark_left, spark_right, spark_top, spark_bottom; static float spark_sx, spark_sy, spark_w;
/* 1.5 * 2^23: added to a number, its whole part is in the low bits. Too large or small a number still gives larger or smaller bits. */
static int rounded(float f) { bits_t b; b.f = f + 12582912.0f; return b.i - 0x4B400000; }
static void sparks_open(void) {
    int i; for (i = 0; i < 256; i++) { spark_colours[i] = 0; part[i] = i / 255.0f; }
    pi_sparks.draw = NULL; if (pi_shapes.draw) G(grHints)(HINT_SPARKS, (u32)(size_t)&pi_sparks);
}
static void spark_watch(void) {
    int a = in_use(0);
    if (!pi_sparks.draw || a == in_use(1)) return;
    watching = SPARK; given_u = a ? 0 : 1; sparked = spark_n = 0; given_at = (u32 *)given; given_end = given_at + 2 * CORNER;       /* the third goes to spark_corner() */
    spark_left = rounded((vpx - vpw) * 16); spark_right = rounded((vpx + vpw) * 16); spark_top = rounded((vpy - vph) * 16); spark_bottom = rounded((vpy + vph) * 16);
    spark_sx = vpw * 16; spark_sy = vph * 16; spark_w = 1.0f / wscale;
}
static void sparks_send(void) {
    int was = varies;
    if (!spark_n) return;
    varies = 1; validate(); varies = was; pi_sparks.draw(spark_list, 3 + spark_n, spark_flags); spark_n = 0;
}
static void spark_ordinary(void) {                      /* the corners given so far. Stops watching */
    float st[2]; int i, n = GIVEN(), u = given_u;
    sparks_send(); memcpy(st, st_now[u], sizeof st); watching = 0; given_at = given_end = NULL; if (u) unit1_only();
    for (i = 0; i < n; i++) { const shape_corner_t *p = &given[i]; st_now[u][0] = p->s; st_now[u][1] = p->t; glVertex3f(p->x, p->y, p->z); }
    memcpy(st_now[u], st, sizeof st);
}
static void spark_put(int px, int py, int size, u32 oow, u32 colour) {
    u32 nr = colour * 0x9E3779B1u >> 24, *o = spark_list + 3 + spark_n;
    if (spark_colours[nr] != colour) { spark_colours[nr] = colour; o[0] = colour; o[1] = nr << 8; o += 2; }
    o[0] = ((u32)px & 0xffff) | (u32)py << 16; o[1] = (u32)size | nr << 8 | oow << 16; spark_n = (int)(o + 2 - (spark_list + 3));
    if (spark_n >= 2 * SPARKS) sparks_send();
}
#define ROW(r, x, y, z) (mvp[r] * (x) + mvp[(r) + 4] * (y) + mvp[(r) + 8] * (z))
#define NOT_NEAR_0(v) (d.f = (v), (d.u & 0x7fffffffu) > 0x3A83126Fu)     /* 0.001 */
/* Three corners are in given. 1 = done, 0 = not a particle, or one for the ordinary way. */
static int spark(void) {
    const float *c = &given[0].x; const u32 *b = (const u32 *)c; float x = c[0], y = c[1], z = c[2], per, sx, sy, a0, a1, a2, b0, b1, b2;
    bits_t d; int px, py, sh, sw, left, top, flags; u32 k;
    a0 = c[8] - x; a1 = c[9] - y; a2 = c[10] - z; b0 = c[16] - x; b1 = c[17] - y; b2 = c[18] - z;
    if (NOT_NEAR_0(ROW(3, a0, a1, a2))) return 0;       /* all three as far away */
    if (NOT_NEAR_0(ROW(3, b0, b1, b2))) return 0;
    per = ROW(3, x, y, z) + mvp[15]; d.f = ROW(2, x, y, z) + mvp[14] + per;
    if (d.i < 0) return 1;                              /* behind the player */
    d.f = per; if (d.i < 0x3F000000) return 0;
    per = 1.0f / per; sx = spark_sx * per; sy = spark_sy * per;
    px = rounded((ROW(0, x, y, z) + mvp[12]) * sx + vpx * 16); py = rounded(vpy * 16 - (ROW(1, x, y, z) + mvp[13]) * sy);
    sw = rounded(ROW(0, b0, b1, b2) * sx); sh = rounded(ROW(1, a0, a1, a2) * sy); flags = 0; left = px; top = py;
    if (sh < 0) { sh = -sh; flags = GS_SPARK_DOWN; } else top -= sh;
    if (sw < 0) { sw = -sw; flags |= GS_SPARK_LEFT; left -= sw; }
    if ((u32)(sh - sw + 1) > 2u) return 0;
    if ((u32)(rounded(ROW(0, a0, a1, a2) * sx) + 1) > 2u || (u32)(rounded(ROW(1, b0, b1, b2) * sy) + 1) > 2u) return 0;
    if (left > spark_right || left + sw < spark_left || top > spark_bottom || top + sh < spark_top) return 1;
    d.f = per * spark_w; k = (d.u - GS_SPARK_OOW + 0x400u) >> 11; sh = (sh + 1) >> 1;
    if ((u32)(sh - 1) > 254u || k > 0xffffu || left <= spark_left || left + sw >= spark_right || top <= spark_top || top + sh * 2 >= spark_bottom) return 0;
    if (on_cull && (flags == 0 || flags == 3) != (cull_front != 0)) return 1;
    if (!sparked) {                                     /* what all of them have in common */
        const tex_t *t = bounds[given_u]; int i;
        for (i = 0; i < 3; i++) { spark_st[i * 2] = b[i * 8 + 3]; spark_st[i * 2 + 1] = b[i * 8 + 4]; spark_list[i] = ((u32)rounded(c[i * 8 + 3] * t->ss * 16) & 0xffff) | (u32)rounded(c[i * 8 + 4] * t->ts * 16) << 16; }
        sparked = 1; spark_flags = flags;
    } else if (flags != spark_flags || ((b[3] ^ spark_st[0]) | (b[4] ^ spark_st[1]) | (b[11] ^ spark_st[2]) | (b[12] ^ spark_st[3]) | (b[19] ^ spark_st[4]) | (b[20] ^ spark_st[5]))) return 0;
    if (nv) { flush(0); nv = 0; }                       /* those before it that went the ordinary way */
    spark_put(px, py, sh, k, pack(col)); return 1;
}
static void spark_corner(void) {                        /* the third one is there */
    if (given_u) { ngiven = 3; unit1_only(); }
    if (!spark()) { int on = sparked; spark_ordinary(); if (!on) return; watching = SPARK; given_end = (u32 *)given + 2 * CORNER; }     /* the first decides for all of them */
    given_at = (u32 *)given;
}
void APIENTRY glEnd(void) {
    if (watching == SPARK) { watching = 0; sparks_send(); }
    else if (watching > 2) { if (wall_by_number()) { watching = 0; return; } wall_again(); }        /* 0: a glColor from here on is for what comes next */
    else if (watching) { if (by_number()) { watching = 0; return; } give_again(); }
    flush(1);
}
/* ------------------------------------------------------------------ shortcuts for our own Quake (quick.h) */
/* Models: the strips and fans of a pose follow each other on the Pi, so that one command draws them all. */
typedef struct { const u8 *verts; u32 sizes, look; int first, count; const float *dots; float light; } pose_t;      /* count: -1 = not one the Pi can remember. look: a few of its corners */
#define POSES 8192u
static pose_t *poses; static u32 nposes;
static void poses_forget(void) { if (poses) memset(poses, 0, POSES * sizeof *poses); nposes = 0; }
static const float *tables[GS_LIGHT_TABLES]; static u32 ntables;       /* the tables of light the Pi has */
static void tables_forget(void) { memset(tables, 0, sizeof tables); ntables = 0; }
static int table_nr(const float *dots) {
    u32 i; for (i = 0; i < GS_LIGHT_TABLES; i++) if (tables[i] == dots) return (int)i;
    i = ntables++ % GS_LIGHT_TABLES; tables[i] = dots; pi_shapes.lights(i, dots); return (int)i;
}
static void teach_pose(pose_t *p, const int *order, const u8 *v, int n) {
    static u32 c[2 * GS_SHAPE_MOST]; const tex_t *b = bounds[given_u]; const int *o = order; int k, i, strips = 0, all = 0;
    p->count = -1; p->light = -1;
    for (; (k = *o++) != 0; o += 2 * k) { if (k < 0) k = -k; if (k < 3 || k > GS_SHAPE_MOST) return; strips++; all += k; }
    if (all != n || strips > 0xffff) return;
    if (nknown + strips > GS_SHAPE_NUMBERS || known_corners + n > GS_SHAPE_CORNERS) { pose_t was = *p; shapes_forget(); *p = was; nposes = 1; }
    p->first = (int)nknown;
    for (o = order; (k = *o++) != 0; ) {
        u32 fan = k < 0 ? GS_SHAPE_FAN : 0; if (k < 0) k = -k;
        for (i = 0; i < k; i++, o += 2, v += 4) {
            bits_t s, t; s.f = ((const float *)o)[0] * b->ss * 16 + 12582912.0f; t.f = ((const float *)o)[1] * b->ts * 16 + 12582912.0f;
            c[2 * i] = *(const u32 *)v; c[2 * i + 1] = (s.u & 0xffff) | t.u << 16;
        }
        pi_shapes.keep(nknown | fan, c, k); memset(&known_shapes[nknown], 0, sizeof *known_shapes); nknown++;
    }
    known_corners += (u32)n; expected = nknown; p->count = strips;
}
int mgl_pose(const int *order, const unsigned char *verts, int n, const float *dots, float light) {
    int u = in_use(0) ? 0 : 1, same; u32 sizes, look, at; pose_t *p; const u32 *w = (const u32 *)verts; float l = light * 255.0f;
    if (!pi_shapes.draw || in_use(0) == in_use(1) || n < 3) return 0;
    if (!poses) { poses = malloc(POSES * sizeof *poses); if (!poses) return 0; poses_forget(); }
    sizes = BITS(bounds[u]->ss) ^ BITS(bounds[u]->ts) >> 3; look = w[0] + ROL(w[n >> 1], 9) + ROL(w[n - 1], 18) + (u32)order[1];     /* another model may come to the same address */
    for (at = ((u32)(size_t)verts >> 2) * 0x9E3779B1u >> 19; poses[at].verts && (poses[at].verts != verts || poses[at].sizes != sizes); at = (at + 1) & (POSES - 1)) { }
    p = &poses[at]; given_u = u;
    if (!p->verts || p->look != look) {
        if (!p->verts && ++nposes > POSES * 3 / 4) { shapes_forget(); return 0; }
        p->verts = verts; p->sizes = sizes; p->look = look; teach_pose(p, order, verts, n);
    }
    if (p->count < 0) return 0;
    if (!mvp_ok) { mul(mvp, mat[1][top[1]], mat[0][top[0]]); mvp_ok = 1; model_sent = 0; }
    varies = 1; if (dirty || !last_varies || two || bounds[u]->addr[0] < 0) validate();
    if (!model_sent) send_model();
    same = p->dots == dots && p->light == light;
    if (!pi_shapes.lit((u32)p->first, p->count, same ? -1 : table_nr(dots), BITS(l))) return 0;
    p->dots = dots; p->light = light; return 1;
}
int mgl_wall(const float *v, int n, unsigned *known) {
    u32 key; int i;
    if (!pi_walls.draw || !in_use(0) || !in_use(1) || n < 3 || n > GS_WALL_MOST) return 0;
    if (!mvp_ok) { mul(mvp, mat[1][top[1]], mat[0][top[0]]); mvp_ok = 1; model_sent = 0; }
    wall_two = 1; given_u = 0; ngiven = n;
    key = (wall_age << 14 ^ (BITS(bounds[0]->ss) + ROL(BITS(bounds[0]->ts), 9) + ROL(BITS(bounds[1]->ss), 5) + ROL(BITS(bounds[1]->ts), 17))) & ~(GS_WALL_NUMBERS);      /* another size of texture is another wall */
    if (((*known ^ key) & ~GS_WALL_NUMBERS) == 0 && *known) return wall_out(*known & GS_WALL_NUMBERS, 0);
    for (i = 0; i < n; i++, v += 7) memcpy(&given[i], v, 28);
    wall_sure = 1; given_at = (u32 *)(given + n); i = wall_by_number(); wall_sure = 0; given_at = given_end = NULL;
    if (i && !(last_wall >> 31)) *known = key | last_wall;
    return i;
}
static u32 phase(double time) {                          /* a float's bits, the same while the time is */
    static double was = -1; static u32 bits;
    if (time != was) { float p = (float)fmod(time, 6.283185307179586); was = time; bits = BITS(p); }
    return bits;
}
int mgl_wave(const float *v, int n, unsigned *known, double time) {
    int i; wobble[0] = phase(time); wobbles = GS_WALLS_WAVE; i = mgl_wall(v, n, known); wobbles = 0; return i;
}
/* With one texture, of a size where a repeat is 256 both ways. Each polygon has its own number, so there is nothing to look for. */
static int moving(const float *v, int n, unsigned *known, int kind) {
    u32 key; int i, a = in_use(0); const tex_t *t = bounds[a ? 0 : 1];
    if (!pi_walls.draw || a == in_use(1) || n < 3 || n > GS_WALL_MOST || t->ss != 256 || t->ts != 256 || t->clamp) return 0;
    if (!mvp_ok) { mul(mvp, mat[1][top[1]], mat[0][top[0]]); mvp_ok = 1; model_sent = 0; }
    wall_two = 0; given_u = a ? 0 : 1; ngiven = n;
    key = (wall_age << 14 ^ 0x35A4C000u) & ~GS_WALL_NUMBERS;
    if (((*known ^ key) & ~GS_WALL_NUMBERS) || !*known) {
        if (nwalls == GS_WALL_NUMBERS || wall_floats + GS_WALL_MOST * 7 > GS_WALL_FLOATS) { walls_forget(); key = (wall_age << 14 ^ 0x35A4C000u) & ~GS_WALL_NUMBERS; }
        for (i = 0; i < n; i++, v += 7) { memcpy(&given[i], v, 12); given[i].s = kind == GS_WALLS_SKY ? 0 : v[3] * (1.0f / 64); given[i].t = kind == GS_WALLS_SKY ? 0 : v[4] * (1.0f / 64); }
        teach_wall(); *known = key | nwalls++;
    }
    wobbles = kind; i = wall_out(*known & GS_WALL_NUMBERS, 0); wobbles = 0; return i;
}
int mgl_water(const float *v, int n, unsigned *known, double time) { wobble[0] = phase(time); return moving(v, n, known, GS_WALLS_WATER); }
int mgl_sky(const float *v, int n, unsigned *known, const float *player, float clouds) {
    memcpy(wobble, player, 12); clouds *= 2; wobble[3] = BITS(clouds); return moving(v, n, known, GS_WALLS_SKY);
}
static float spark_size;                                /* of 1, in 1/16 of a pixel at a distance of 1. 0 = no shortcut */
void mgl_sparks(const float *up, const float *right) {
    bits_t d; float h = ROW(1, up[0], up[1], up[2]) * spark_sy, w = ROW(0, right[0], right[1], right[2]) * spark_sx; spark_size = 0;
    if (NOT_NEAR_0(ROW(3, up[0], up[1], up[2])) || NOT_NEAR_0(ROW(3, right[0], right[1], right[2])) || NOT_NEAR_0(ROW(0, up[0], up[1], up[2])) || NOT_NEAR_0(ROW(1, right[0], right[1], right[2]))) return;
    if (h > 0 && w > 0 && NOT_NEAR_0(h / w - 1) == 0) spark_size = h;
}
/* The first one has to go the ordinary way, which finds the texture's corners. */
int mgl_spark(const float *at, float size, const unsigned char *rgb) {
    float x = at[0], y = at[1], z = at[2], per; bits_t d; int px, py, s; u32 k;
    if (watching != SPARK || !sparked || spark_flags || spark_size == 0) return 0;
    per = ROW(3, x, y, z) + mvp[15]; d.f = ROW(2, x, y, z) + mvp[14] + per;
    if (d.i < 0) return 1;
    d.f = per; if (d.i < 0x3F000000) return 0;
    per = 1.0f / per;
    px = rounded((ROW(0, x, y, z) + mvp[12]) * spark_sx * per + vpx * 16); py = rounded(vpy * 16 - (ROW(1, x, y, z) + mvp[13]) * spark_sy * per); s = rounded(spark_size * size * per);
    if (px > spark_right || px + s < spark_left || py - s > spark_bottom || py < spark_top) return 1;
    d.f = per * spark_w; k = (d.u - GS_SPARK_OOW + 0x400u) >> 11; s = (s + 1) >> 1;
    if ((u32)(s - 1) > 254u || k > 0xffffu || px <= spark_left || px + s * 2 >= spark_right || py - s * 2 <= spark_top || py >= spark_bottom) return 0;
    if (nv) { flush(0); nv = 0; }
    spark_put(px, py, s, k, 0xff000000u | (u32)rgb[0] << 16 | (u32)rgb[1] << 8 | rgb[2]); return 1;
}

#define HOLD(x, y, z) { const u32 *s_ = (const u32 *)st_now; o[0] = x; o[1] = y; o[2] = z; o[3] = s_[0]; o[4] = s_[1]; o[5] = s_[2]; o[6] = s_[3]; o[7] = *(const u32 *)col; given_at = o + CORNER; }
void APIENTRY glVertex3f(GLfloat x, GLfloat y, GLfloat z) {
    vert_t *p; const u32 *c = (const u32 *)col; u32 *o = given_at;
    if (o != given_end) { HOLD(BITS(x), BITS(y), BITS(z)) return; }
    if (watching) {
        if (watching == SPARK) { HOLD(BITS(x), BITS(y), BITS(z)) spark_corner(); return; }
        if (watching > 2) wall_again(); else give_again();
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
void APIENTRY glVertex3fv(const GLfloat *p) {
    u32 *o = given_at; const u32 *i = (const u32 *)p;
    if (o != given_end) HOLD(i[0], i[1], i[2]) else glVertex3f(p[0], p[1], p[2]);
}
void APIENTRY glVertex2f(GLfloat x, GLfloat y) { glVertex3f(x, y, 0); }

void APIENTRY glVertex2fv(const GLfloat *p) { glVertex3f(p[0], p[1], 0); }
void APIENTRY glVertex2i(GLint x, GLint y) { glVertex3f((float)x, (float)y, 0); }
void APIENTRY glVertex3d(GLdouble x, GLdouble y, GLdouble z) { glVertex3f((float)x, (float)y, (float)z); }

/* ------------------------------------------------------------------ two textures at once, under both of its names */
static void pick(int u) { if (u >= 0 && u < 2) act = u; }
static void coord(int u, float s, float t) { if (u >= 0 && u < 2) { st_now[u][0] = s; st_now[u][1] = t; } }
void APIENTRY glSelectTextureSGIS(GLenum t) { pick((int)t - 0x835E); }
void APIENTRY glMTexCoord2fSGIS(GLenum t, GLfloat a, GLfloat b) { u32 u = (u32)t - 0x835E; if (u < 2) { st_now[u][0] = a; st_now[u][1] = b; } }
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
    cur = 0; for (i = 0; i < TEXTURES; i++) { tex[i].addr[0] = tex[i].addr[1] = -1; tex[i].min = tex[i].mag = GL_LINEAR; tex[i].regs_ok[0] = tex[i].regs_ok[1] = 0; }
    pi_texels.part = NULL; pi_mesh.start = NULL; if (LOW_POINTERS) { G(grHints)(HINT_TEXELS, (u32)(size_t)&pi_texels); G(grHints)(HINT_MESH, (u32)(size_t)&pi_mesh); }
    glViewport(0, 0, w, h); shapes_open(); walls_open(); sparks_open();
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
