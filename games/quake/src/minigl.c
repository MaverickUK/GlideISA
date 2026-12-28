/* A small OpenGL on top of Glide 2.x, with just what GLQuake needs, like 3dfx's own MiniGL.
 * Vertices are transformed and clipped here. A w buffer is used, so depth costs no extra data over ISA. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "GL/gl.h"
#include "glide_calls.h"
#ifdef __WATCOMC__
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

/* ------------------------------------------------------------------ matrices */
static float mat[2][16][16], mvp[16]; static int top[2], cur, mvp_ok;
static void mul(float *o, const float *a, const float *b) { int i, j; float r[16]; for (i = 0; i < 4; i++) for (j = 0; j < 4; j++) r[i * 4 + j] = a[j] * b[i * 4] + a[4 + j] * b[i * 4 + 1] + a[8 + j] * b[i * 4 + 2] + a[12 + j] * b[i * 4 + 3]; memcpy(o, r, sizeof r); }
#define M mat[cur][top[cur]]
static void apply(const float *b) { mul(M, M, b); mvp_ok = 0; }
void glMatrixMode(GLenum m) { cur = m == GL_PROJECTION; }
void glLoadIdentity(void) { int i; for (i = 0; i < 16; i++) M[i] = i % 5 == 0; mvp_ok = 0; }
void glLoadMatrixf(const GLfloat *m) { memcpy(M, m, 64); mvp_ok = 0; }
void glPushMatrix(void) { if (top[cur] < 15) { memcpy(mat[cur][top[cur] + 1], M, 64); top[cur]++; } }
void glPopMatrix(void) { if (top[cur]) top[cur]--; mvp_ok = 0; }
void glGetFloatv(GLenum p, GLfloat *v) { if (p == GL_MODELVIEW_MATRIX) memcpy(v, mat[0][top[0]], 64); }
void glTranslatef(GLfloat x, GLfloat y, GLfloat z) { float b[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 }; b[12] = x; b[13] = y; b[14] = z; apply(b); }
void glScalef(GLfloat x, GLfloat y, GLfloat z) { float b[16] = { 0 }; b[0] = x; b[5] = y; b[10] = z; b[15] = 1; apply(b); }
void glRotatef(GLfloat a, GLfloat x, GLfloat y, GLfloat z) {
    float l = (float)sqrt(x * x + y * y + z * z), c = (float)cos(a * 3.14159265358979 / 180), s = (float)sin(a * 3.14159265358979 / 180), k = 1 - c, b[16] = { 0 };
    if (!l) return;
    x /= l; y /= l; z /= l;
    b[0] = x * x * k + c; b[1] = y * x * k + z * s; b[2] = x * z * k - y * s; b[4] = x * y * k - z * s; b[5] = y * y * k + c; b[6] = y * z * k + x * s;
    b[8] = x * z * k + y * s; b[9] = y * z * k - x * s; b[10] = z * z * k + c; b[15] = 1; apply(b);
}
void glFrustum(GLdouble l, GLdouble r, GLdouble b, GLdouble t, GLdouble n, GLdouble f) {
    float m[16] = { 0 }; m[0] = (float)(2 * n / (r - l)); m[5] = (float)(2 * n / (t - b)); m[8] = (float)((r + l) / (r - l)); m[9] = (float)((t + b) / (t - b));
    m[10] = (float)(-(f + n) / (f - n)); m[11] = -1; m[14] = (float)(-2 * f * n / (f - n)); apply(m);
}
void glOrtho(GLdouble l, GLdouble r, GLdouble b, GLdouble t, GLdouble n, GLdouble f) {
    float m[16] = { 0 }; m[0] = (float)(2 / (r - l)); m[5] = (float)(2 / (t - b)); m[10] = (float)(-2 / (f - n));
    m[12] = (float)(-(r + l) / (r - l)); m[13] = (float)(-(t + b) / (t - b)); m[14] = (float)(-(f + n) / (f - n)); m[15] = 1; apply(m);
}
static float vpx, vpy, vpw, vph, wscale = 1;
void glViewport(GLint x, GLint y, GLsizei w, GLsizei h) {
    int y0 = scr_h - y - h, x1 = x + w, y1 = scr_h - y;
    vpx = x + w * 0.5f; vpy = scr_h - (y + h * 0.5f); vpw = w * 0.5f; vph = h * 0.5f;
    if (x < 0) x = 0;
    if (y0 < 0) y0 = 0;
    if (opened) G(grClipWindow)(x, y0, x1 > scr_w ? scr_w : x1, y1 > scr_h ? scr_h : y1);
}
/* With a w buffer, a shorter depth range (the gun in your hand) means drawing it nearer. */
void glDepthRange(GLclampd n, GLclampd f) { float d = (float)(f - n); wscale = d > 0.01f && d < 0.99f ? d : 1; }

/* ------------------------------------------------------------------ textures */
#define TEXTURES 2048
typedef struct { void *lev[9]; int w, h, large, small_, aspect, fmt, addr, size, min, mag, clamp; float ss, ts; } tex_t;
static tex_t tex[TEXTURES]; static tex_t *bound = tex;
static int next_addr, tmu_size;
#define DIRTY_TEX 1
#define DIRTY_STATE 2
static int dirty = 3;

void glBindTexture(GLenum t, GLuint n) { (void)t; if (n < TEXTURES && bound != &tex[n]) { bound = &tex[n]; dirty |= DIRTY_TEX; } }
void glTexParameterf(GLenum t, GLenum p, GLfloat v) {
    int i = (int)v; (void)t;
    if (p == GL_TEXTURE_MIN_FILTER) bound->min = i; else if (p == GL_TEXTURE_MAG_FILTER) bound->mag = i; else if (p == GL_TEXTURE_WRAP_S || p == GL_TEXTURE_WRAP_T) bound->clamp = i == GL_CLAMP;
    dirty |= DIRTY_TEX;
}
static int bits(int v) { int n = 0; while (v > 1) { v >>= 1; n++; } return n; }
static void info(const tex_t *t, GrTexInfo *i) { i->largeLod = t->large; i->smallLod = t->small_; i->aspectRatio = t->aspect; i->format = t->fmt; i->data = 0; }
static int row_bytes(const tex_t *t, int l) { int w = t->w >> l; return (w ? w : 1) << (t->fmt >= 8); }

void glTexImage2D(GLenum tg, GLint l, GLint in, GLsizei w, GLsizei h, GLint b, GLenum f, GLenum ty, const GLvoid *p) {
    tex_t *t = bound; const u8 *s = p; int i, n = w * h, big = w > h ? w : h;
    (void)tg; (void)in; (void)b; (void)ty;
    if (l > 8 || w > 256 || h > 256 || (w & (w - 1)) || (h & (h - 1)) || !p) return;
    if (!l) {
        for (i = 0; i < 9; i++) { free(t->lev[i]); t->lev[i] = 0; }
        t->w = w; t->h = h; t->large = t->small_ = 8 - bits(big); t->aspect = 3 - (bits(w) - bits(h));
        if (t->aspect < 0 || t->aspect > 6) { t->w = 0; return; }        /* longer than 8:1 */
        t->ss = 256.0f * w / big; t->ts = 256.0f * h / big; t->addr = -1;
        t->fmt = 10;
        if (f == GL_COLOR_INDEX) t->fmt = FMT_P8;
        else if (f == GL_LUMINANCE) t->fmt = 3;
        else for (i = 0; i < n; i++) { u8 a = s[i * 4 + 3]; if (a > 8 && a < 247) { t->fmt = 12; break; } if (a != 255) t->fmt = 11; }
    } else if (!t->w || !t->lev[l - 1]) return;
    free(t->lev[l]); t->lev[l] = malloc((n << (t->fmt >= 8)) + 4);
    if (!t->lev[l]) return;
    if (t->fmt < 8) memcpy(t->lev[l], s, n);
    else { u16 *d = t->lev[l]; for (i = 0; i < n; i++, s += 4) d[i] = (u16)(t->fmt == 10 ? (s[0] >> 3) << 11 | (s[1] >> 2) << 5 | s[2] >> 3
        : t->fmt == 11 ? (s[3] >> 7) << 15 | (s[0] >> 3) << 10 | (s[1] >> 3) << 5 | s[2] >> 3 : (s[3] >> 4) << 12 | (s[0] >> 4) << 8 | (s[1] >> 4) << 4 | s[2] >> 4); }
    if (l) t->small_ = t->large + l;
    t->addr = -1; dirty |= DIRTY_TEX;
}
void glTexSubImage2D(GLenum tg, GLint l, GLint x, GLint y, GLsizei w, GLsizei h, GLenum f, GLenum ty, const GLvoid *p) {
    tex_t *t = bound; int j, rb; (void)tg; (void)f; (void)ty;
    if (!t->w || l || t->fmt >= 8 || !t->lev[0]) return;                  /* only light maps are changed this way */
    rb = row_bytes(t, 0);
    for (j = 0; j < h; j++) memcpy((u8 *)t->lev[0] + (y + j) * rb + x, (const u8 *)p + j * w, w);
    if (t->addr >= 0) G(grTexDownloadMipMapLevelPartial)(0, t->addr, t->large, t->large, t->aspect, t->fmt, 3, (u8 *)t->lev[0] + y * rb, y, y + h - 1);
}
/* Texture memory is used round and round; whatever is in the way is sent again when it is next needed. */
static void place(tex_t *t) {
    GrTexInfo i; int n, k;
    info(t, &i); n = (int)G(grTexTextureMemRequired)(3, &i);
    if (next_addr + n > tmu_size) next_addr = 0;
    if (next_addr < 0x200000 && next_addr + n > 0x200000) next_addr = 0x200000;   /* a real Voodoo cannot cross this line */
    for (k = 0; k < TEXTURES; k++) if (tex[k].w && tex[k].addr >= 0 && tex[k].addr < next_addr + n && tex[k].addr + tex[k].size > next_addr) tex[k].addr = -1;
    t->addr = next_addr; t->size = n; next_addr += n;
    for (k = t->large; k <= t->small_; k++) G(grTexDownloadMipMapLevel)(0, t->addr, k, t->large, t->aspect, t->fmt, 3, t->lev[k - t->large]);
}
void mgl_palette(const unsigned char *c) { u32 t[256]; int i; if (!opened) return; for (i = 0; i < 256; i++) t[i] = (u32)c[i * 3] << 16 | (u32)c[i * 3 + 1] << 8 | c[i * 3 + 2]; G(grTexDownloadTable)(0, TAB_PALETTE, t); }

/* ------------------------------------------------------------------ state */
static int on_tex, on_blend, on_alpha, on_depth, on_cull, env = GL_MODULATE, sfac = 4, dfac = 0, afunc = CMP_ALWAYS, dfunc = 1, dmask = 1, cull_front, smooth;
static float aref, col[4] = { 1, 1, 1, 1 }; static u32 clear_col;
static void cap(GLenum c, int v) {
    int *p = c == GL_TEXTURE_2D ? &on_tex : c == GL_BLEND ? &on_blend : c == GL_ALPHA_TEST ? &on_alpha : c == GL_DEPTH_TEST ? &on_depth : c == GL_CULL_FACE ? &on_cull : 0;
    if (p && *p != v) { *p = v; dirty |= DIRTY_STATE; }
}
void glEnable(GLenum c) { cap(c, 1); }
void glDisable(GLenum c) { cap(c, 0); }
static int factor(GLenum f) { switch (f) { case GL_ZERO: return 0; case GL_ONE: return 4; case GL_SRC_ALPHA: return 1; case GL_ONE_MINUS_SRC_ALPHA: return 5; case GL_SRC_COLOR: return 2; case GL_ONE_MINUS_SRC_COLOR: return 6; } return 4; }
void glBlendFunc(GLenum s, GLenum d) { sfac = factor(s); dfac = factor(d); dirty |= DIRTY_STATE; }
void glAlphaFunc(GLenum f, GLclampf r) { afunc = f & 7; aref = r; dirty |= DIRTY_STATE; }
void glDepthFunc(GLenum f) { dfunc = f & 7; dirty |= DIRTY_STATE; }
void glDepthMask(GLboolean m) { dmask = m; dirty |= DIRTY_STATE; }
void glCullFace(GLenum f) { cull_front = f == GL_FRONT; dirty |= DIRTY_STATE; }
void glShadeModel(GLenum m) { smooth = m == GL_SMOOTH; }
void glTexEnvf(GLenum t, GLenum p, GLfloat v) { (void)t; (void)p; if (env != (int)v) { env = (int)v; dirty |= DIRTY_STATE; } }
void glClearColor(GLclampf r, GLclampf g, GLclampf b, GLclampf a) { (void)a; clear_col = (u32)(r * 255) << 16 | (u32)(g * 255) << 8 | (u32)(b * 255); }
void glClear(GLbitfield m) {
    G(grColorMask)((m & GL_COLOR_BUFFER_BIT) != 0, 0); G(grDepthMask)((m & GL_DEPTH_BUFFER_BIT) != 0); G(grDepthBufferMode)(DEPTH_W);
    G(grBufferClear)(clear_col, 0, 0xffff); G(grColorMask)(1, 0); dirty |= DIRTY_STATE;
}
static int varies, last_varies = -1; static u32 last_const;
static u32 pack(const float *c) { int i, v[4]; for (i = 0; i < 4; i++) { v[i] = (int)(c[i] * 255 + 0.5f); if (v[i] > 255) v[i] = 255; if (v[i] < 0) v[i] = 0; } return (u32)v[3] << 24 | (u32)v[0] << 16 | (u32)v[1] << 8 | (u32)v[2]; }
static void validate(void) {
    int t = on_tex && bound->w;
    if (varies != last_varies) { last_varies = varies; dirty |= DIRTY_STATE; }
    if (dirty & DIRTY_STATE) {
        int loc = varies ? ITERATED : CONSTANT;
        if (!t) { G(grColorCombine)(FN_LOCAL, 0, loc, OTHER_CONSTANT, 0); G(grAlphaCombine)(FN_LOCAL, 0, loc, OTHER_CONSTANT, 0); }
        else if (env == GL_MODULATE) { G(grColorCombine)(FN_SCALE, FAC_LOCAL, loc, OTHER_TEXTURE, 0); G(grAlphaCombine)(FN_SCALE, FAC_LOCAL, loc, OTHER_TEXTURE, 0); }
        else { G(grColorCombine)(FN_SCALE, FAC_ONE, CONSTANT, OTHER_TEXTURE, 0); G(grAlphaCombine)(FN_SCALE, FAC_ONE, CONSTANT, OTHER_TEXTURE, 0); }
        if (on_blend) G(grAlphaBlendFunction)(sfac, dfac, 4, 0); else G(grAlphaBlendFunction)(4, 0, 4, 0);
        G(grAlphaTestFunction)(on_alpha ? afunc : CMP_ALWAYS); G(grAlphaTestReferenceValue)((u8)(aref * 255));
        G(grDepthBufferMode)(on_depth ? DEPTH_W : DEPTH_OFF); G(grDepthBufferFunction)(dfunc); G(grDepthMask)(on_depth && dmask);
        G(grCullMode)(!on_cull ? 0 : cull_front ? 1 : 2);
    }
    if (!varies) { u32 c = pack(col); if (c != last_const) { last_const = c; G(grConstantColorValue)(c); } }
    if (t && (dirty & DIRTY_TEX || bound->addr < 0)) {
        GrTexInfo i; int mip = bound->small_ > bound->large && bound->min >= GL_NEAREST_MIPMAP_NEAREST;
        if (bound->addr < 0) place(bound);
        info(bound, &i); G(grTexSource)(0, bound->addr, 3, &i);
        G(grTexFilterMode)(0, bound->min == GL_LINEAR || bound->min == GL_LINEAR_MIPMAP_NEAREST || bound->min == GL_LINEAR_MIPMAP_LINEAR, bound->mag == GL_LINEAR);
        G(grTexClampMode)(0, bound->clamp, bound->clamp); G(grTexMipMapMode)(0, mip, 0);
    }
    if (t) dirty &= ~DIRTY_TEX;
    dirty &= ~DIRTY_STATE;
}

/* ------------------------------------------------------------------ drawing */
typedef struct { float x, y, z, w, s, t, c[4]; } vert_t;
#define VERTS 512
static vert_t v[VERTS]; static int nv, mode; static float cs, ct; static u32 first_col;
void glColor4f(GLfloat r, GLfloat g, GLfloat b, GLfloat a) { col[0] = r; col[1] = g; col[2] = b; col[3] = a; }
void glColor3f(GLfloat r, GLfloat g, GLfloat b) { glColor4f(r, g, b, 1); }
void glColor4fv(const GLfloat *c) { glColor4f(c[0], c[1], c[2], c[3]); }
void glColor3ubv(const GLubyte *c) { glColor4f(c[0] / 255.0f, c[1] / 255.0f, c[2] / 255.0f, 1); }
void glTexCoord2f(GLfloat s, GLfloat t) { cs = s; ct = t; }
void glTexCoord2fv(const GLfloat *p) { cs = p[0]; ct = p[1]; }
void glBegin(GLenum m) { mode = m; nv = 0; varies = 0; if (!mvp_ok) { mul(mvp, mat[1][top[1]], mat[0][top[0]]); mvp_ok = 1; } }

static float side(const vert_t *p, int k) { switch (k) { case 0: return p->z + p->w; case 1: return p->w + p->x; case 2: return p->w - p->x; case 3: return p->w + p->y; } return p->w - p->y; }
static int code(const vert_t *p) { int k, c = 0; for (k = 0; k < 5; k++) if (side(p, k) < 0) c |= 1 << k; return c; }
static vert_t bufs[2][VERTS + 8]; static GrVertex g[VERTS + 8];
static void project(GrVertex *o, const vert_t *p) {
    float w = 1.0f / p->w, d = w / wscale;
    o->x = vpx + p->x * w * vpw; o->y = vpy - p->y * w * vph; o->oow = d; o->tmuvtx[0].oow = d;
    if (on_tex) { o->tmuvtx[0].sow = p->s * bound->ss * d; o->tmuvtx[0].tow = p->t * bound->ts * d; }
    if (varies) { o->r = p->c[0] * 255; o->g = p->c[1] * 255; o->b = p->c[2] * 255; o->a = p->c[3] * 255; }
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
                if ((dp >= 0) != (ds >= 0) && m < VERTS + 7) { float f = ds / (ds - dp); int e; for (e = 0; e < 10; e++) (&o[m].x)[e] = (&s->x)[e] + f * ((&p->x)[e] - (&s->x)[e]); m++; }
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
static void flush(int final) {
    const vert_t *q[VERTS]; int i;
    if (nv < 3) { if (final) nv = 0; return; }
    validate();
    switch (mode) {
    case GL_TRIANGLES: for (i = 0; i + 2 < nv; i += 3) { q[0] = &v[i]; q[1] = &v[i + 1]; q[2] = &v[i + 2]; convex(q, 3); } break;
    case GL_QUADS: for (i = 0; i + 3 < nv; i += 4) { q[0] = &v[i]; q[1] = &v[i + 1]; q[2] = &v[i + 2]; q[3] = &v[i + 3]; convex(q, 4); } break;
    case GL_TRIANGLE_STRIP: for (i = 0; i + 2 < nv; i++) { q[0] = &v[i + (i & 1)]; q[1] = &v[i + 1 - (i & 1)]; q[2] = &v[i + 2]; convex(q, 3); } break;
    case GL_QUAD_STRIP: for (i = 0; i + 3 < nv; i += 2) { q[0] = &v[i]; q[1] = &v[i + 1]; q[2] = &v[i + 3]; q[3] = &v[i + 2]; convex(q, 4); } break;
    case GL_TRIANGLE_FAN:                      /* models use these for shapes that are not flat */
        for (i = 1; i + 1 < nv; i++) { q[0] = &v[0]; q[1] = &v[i]; q[2] = &v[i + 1]; convex(q, 3); } break;
    case GL_POLYGON: for (i = 0; i < nv; i++) q[i] = &v[i]; convex(q, nv); break;
    }
    if (final) nv = 0;
}
void glEnd(void) { flush(1); }
void glVertex3f(GLfloat x, GLfloat y, GLfloat z) {
    vert_t *p; u32 c = pack(col);
    if (nv == 510) {                           /* 510 divides by 3 and by 2; long strips go on from their last two */
        flush(0);
        if (mode == GL_TRIANGLES) nv = 0;
        else if (mode == GL_TRIANGLE_STRIP || mode == GL_QUAD_STRIP) { v[0] = v[508]; v[1] = v[509]; nv = 2; }
        else if (mode == GL_QUADS) { v[0] = v[508]; v[1] = v[509]; nv = 2; }
        else { v[1] = v[509]; nv = 2; }
    }
    p = &v[nv];
    if (!nv) first_col = c; else if (c != first_col) varies = 1;
    p->x = mvp[0] * x + mvp[4] * y + mvp[8] * z + mvp[12]; p->y = mvp[1] * x + mvp[5] * y + mvp[9] * z + mvp[13];
    p->z = mvp[2] * x + mvp[6] * y + mvp[10] * z + mvp[14]; p->w = mvp[3] * x + mvp[7] * y + mvp[11] * z + mvp[15];
    p->s = cs; p->t = ct; memcpy(p->c, col, sizeof col); nv++;
}
void glVertex3fv(const GLfloat *p) { glVertex3f(p[0], p[1], p[2]); }
void glVertex2f(GLfloat x, GLfloat y) { glVertex3f(x, y, 0); }

/* ------------------------------------------------------------------ the rest */
int mgl_open(int w, int h) {
    GrHwConfiguration hw; int i;
    connect_glide(); G(grGlideInit)();
    if (!G(grSstQueryHardware)(&hw)) return 0;
    G(grSstSelect)(0);
    if (!G(grSstWinOpen)(0, w == 512 ? 3 : w == 320 ? 1 : 7, 0, 0, 0, 2, 1)) return 0;
    scr_w = w; scr_h = h; opened = 1; tmu_size = (int)G(grTexMaxAddress)(0) + 8;
    for (cur = 0; cur < 2; cur++) glLoadIdentity();
    cur = 0; for (i = 0; i < TEXTURES; i++) { tex[i].addr = -1; tex[i].min = tex[i].mag = GL_LINEAR; }
    glViewport(0, 0, w, h);
    return 1;
}
void mgl_close(void) { if (opened) { opened = 0; G(grGlideShutdown)(); } }
void mgl_swap(int interval) { G(grBufferSwap)(interval); }
const GLubyte *glGetString(GLenum n) { return (const GLubyte *)(n == GL_VENDOR ? "Glide ISA" : n == GL_RENDERER ? "MiniGL on Glide 2" : n == GL_VERSION ? "1.1" : ""); }
void glReadPixels(GLint x, GLint y, GLsizei w, GLsizei h, GLenum f, GLenum t, GLvoid *p) { (void)x; (void)y; (void)t; memset(p, 0, w * h * (f == GL_RGB ? 3 : 4)); }
void glDrawBuffer(GLenum b) { (void)b; }
void glReadBuffer(GLenum b) { (void)b; }
void glFinish(void) { }
void glFlush(void) { }
void glHint(GLenum t, GLenum m) { (void)t; (void)m; }
void glPolygonMode(GLenum f, GLenum m) { (void)f; (void)m; }
void glFogi(GLenum p, GLint a) { (void)p; (void)a; }
void glFogf(GLenum p, GLfloat a) { (void)p; (void)a; }
void glFogfv(GLenum p, const GLfloat *a) { (void)p; (void)a; }
