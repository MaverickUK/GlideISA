/* Direct3D 2 to 5 (execute buffers and DrawPrimitive) on Glide, for ddraw.c. */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "dx.h"

#define G4(n, a, b, c, d0, d1, d2, d3, d4, d5, d6, d7) static const GUID n = { a, b, c, { d0, d1, d2, d3, d4, d5, d6, d7 } }
G4(iu, 0, 0, 0, 0xC0, 0, 0, 0, 0, 0, 0, 0x46);
G4(hal, 0x84E63DE0, 0x46AA, 0x11CF, 0x81, 0x6F, 0, 0, 0xC0, 0x20, 0x15, 0x6E);
G4(ramp, 0xF2086B20, 0x259F, 0x11CF, 0xA3, 0x1A, 0, 0xAA, 0, 0xB9, 0x33, 0x56);
G4(rgbdev, 0xA4665C60, 0x2673, 0x11CF, 0xA3, 0x1A, 0, 0xAA, 0, 0xB9, 0x33, 0x56);
G4(idev1, 0x64108800, 0x957D, 0x11D0, 0x89, 0xAB, 0, 0xA0, 0xC9, 0x05, 0x41, 0x29);
G4(idev2, 0x93281501, 0x8CF8, 0x11D0, 0x89, 0xAB, 0, 0xA0, 0xC9, 0x05, 0x41, 0x29);
G4(iview1, 0x4417C146, 0x33AD, 0x11CF, 0x81, 0x6F, 0, 0, 0xC0, 0x20, 0x15, 0x6E);
G4(iview2, 0x93281500, 0x8CF8, 0x11D0, 0x89, 0xAB, 0, 0xA0, 0xC9, 0x05, 0x41, 0x29);
G4(imat1, 0x4417C144, 0x33AD, 0x11CF, 0x81, 0x6F, 0, 0, 0xC0, 0x20, 0x15, 0x6E);
G4(imat2, 0x93281503, 0x8CF8, 0x11D0, 0x89, 0xAB, 0, 0xA0, 0xC9, 0x05, 0x41, 0x29);
G4(ilight, 0x4417C142, 0x33AD, 0x11CF, 0x81, 0x6F, 0, 0, 0xC0, 0x20, 0x15, 0x6E);
G4(iexec, 0x4417C145, 0x33AD, 0x11CF, 0x81, 0x6F, 0, 0, 0xC0, 0x20, 0x15, 0x6E);

HRESULT __stdcall d_qi(void *me, const GUID *g, void **o); ULONG __stdcall d_add_(void *me); ULONG __stdcall d_rel_(void *me);
extern void *tex2_vt[], *dev1_vt[], *dev2_vt[], *view_vt[], *mat1_vt[], *mat2_vt[], *light_vt[], *exec_vt[];

typedef struct { float x, y, z, w, u, v; DWORD c, s; int tl; DWORD spare[7]; } vtx_t;      /* 64 bytes: finding one takes no multiplication */           /* tl: x y are pixels, z is depth, w is 1/w */
typedef struct light { face_t f; int refs; D3DLIGHT2 l; struct light *next; } light_t;
typedef struct { face_t f1, f2; int refs, handle; D3DMATERIAL m; } mat_t;
typedef struct view { face_t f1, f2; int refs; D3DVIEWPORT2 v; D3DVIEWPORT v1; int bg; light_t *lights; struct view *next; } view_t;
typedef struct { face_t f; int refs; DWORD size; u8 *data; D3DEXECUTEDATA e; } exec_t;
typedef struct { face_t f1, f2; int refs, version; surf_t *target; view_t *views, *cur; DWORD rs[256], ls[16]; D3DMATRIX world, view, proj; D3DCLIPSTATUS clip;
                 int prim, vt, vn, vcap; u8 *vb; WORD *ib; int in, icap, indexed; } dev_t;
static dev_t *D; extern int dlog_all;

/* ------------------------------------------------------------------ handles */
static surf_t *texs[4096]; static mat_t *mats[1024]; static D3DMATRIX *mtx[256];
int tex_handle(surf_t *s) { int i; if (!s->handle) for (i = 1; i < 4096; i++) if (!texs[i]) { texs[i] = s; s->handle = i; break; } return s->handle; }
static surf_t *tex_of(DWORD h) { return h && h < 4096 ? texs[h] : 0; }
static mat_t *mat_of(DWORD h) { return h && h < 1024 ? mats[h] : 0; }
static D3DMATRIX *mtx_of(DWORD h) { return h && h < 256 ? mtx[h] : 0; }

/* ------------------------------------------------------------------ the card's texture memory: least recently used goes first */
static surf_t *res[2048]; static int nres; static u32 now;                      /* in order of address */
static void evict(int i) { res[i]->addr = -1; memmove(res + i, res + i + 1, (--nres - i) * sizeof *res); }
void tex_gone(surf_t *s) { int i; if (s->handle) { texs[s->handle] = 0; s->handle = 0; } if (s->addr >= 0) for (i = 0; i < nres; i++) if (res[i] == s) { evict(i); break; } }
void tex_changed(surf_t *s) { s->stale = 1; }
void d3d_reset(void) { while (nres) evict(0); d3d_state_lost(); }
static int place(surf_t *s, int bytes) {
    int i, end = grTexMaxAddress(0), at, lru;
    for (;;) {
        for (at = 0, i = 0; i <= nres && nres < 2047; i++) {
            if ((i < nres ? res[i]->addr : end) - at >= bytes) { memmove(res + i + 1, res + i, (nres++ - i) * sizeof *res); res[i] = s; s->addr = at; s->bytes = bytes; return 1; }
            if (i < nres) at = (res[i]->addr + res[i]->bytes + 7) & ~7;
        }
        if (!nres) return 0;
        for (lru = 0, i = 1; i < nres; i++) if (res[i]->used < res[lru]->used) lru = i;
        evict(lru);
    }
}

static int log2i(int v) { int n = 0; while (v > 1) { v >>= 1; n++; } return n; }
/* One level into 565, 1555 or 4444, halved if the game made it larger than 256, or stretched (1 << ux, 1 << uy) if it is narrower than a Voodoo's 8 to 1. */
static void convert(u16 *d, const surf_t *s, int w, int h, int fmt, int key_on, const pal_t *pal) {
    int x, y, sx = s->w / w, sy = s->h / h, ux = 0, uy = 0; const PALETTEENTRY *e = pal ? pal->e : card.front && card.front->pal ? card.front->pal->e : 0;
    DWORD g = s->pf.dwGBitMask, am = s->pf.dwFlags & DDPF_ALPHAPIXELS ? s->pf.dwRGBAlphaBitMask : 0;
    if (sx < 1) sx = 1;
    if (sy < 1) sy = 1;
    while (s->w << ux < w) ux++;
    while (s->h << uy < h) uy++;
    for (y = 0; y < h; y++) {
        const u8 *p = s->bits + (y * sy >> uy) * s->pitch;
        if (s->bpp == 16 && sx == 1 && !ux && !key_on && ((fmt == 10 && g == 0x7e0) || (fmt == 11 && g == 0x3e0 && am) || (fmt == 12 && g == 0xf0))) { memcpy(d, p, w * 2); d += w; continue; }
        for (x = 0; x < w; x++) {
            int r, gr, b, a = 255; DWORD c;
            if (s->bpp == 8) { c = p[x * sx >> ux]; if (e) { r = e[c].peRed; gr = e[c].peGreen; b = e[c].peBlue; } else r = gr = b = 0; }
            else if (s->bpp == 16) {
                c = ((const u16 *)p)[x * sx >> ux];
                if (g == 0x7e0) { r = c >> 8 & 0xf8; r |= r >> 5; gr = c >> 3 & 0xfc; gr |= gr >> 6; b = c << 3 & 0xf8; b |= b >> 5; }
                else if (g == 0xf0) { r = (c >> 8 & 15) * 17; gr = (c >> 4 & 15) * 17; b = (c & 15) * 17; if (am) a = (c >> 12) * 17; }
                else { r = c >> 7 & 0xf8; r |= r >> 5; gr = c >> 2 & 0xf8; gr |= gr >> 5; b = c << 3 & 0xf8; b |= b >> 5; if (am) a = c & 0x8000 ? 255 : 0; }
            } else if (s->bpp == 32) { c = ((const u32 *)p)[x * sx >> ux]; r = c >> 16 & 255; gr = c >> 8 & 255; b = c & 255; if (am) a = c >> 24; }
            else { const u8 *q = p + (x * sx >> ux) * 3; c = q[0] | q[1] << 8 | (DWORD)q[2] << 16; r = q[2]; gr = q[1]; b = q[0]; }
            if (key_on && c == s->key) a = 0;
            *d++ = (u16)(fmt == 10 ? (r & 0xf8) << 8 | (gr & 0xfc) << 3 | b >> 3 : fmt == 11 ? (a & 0x80) << 8 | (r & 0xf8) << 7 | (gr & 0xf8) << 2 | b >> 3 : (a & 0xf0) << 8 | (r & 0xf0) << 4 | (gr & 0xf0) | b >> 4);
        }
    }
}
/* Puts a texture in the card's memory if it is not there as it is now. */
static int tex_ready(surf_t *s, int key_on) {
    static u16 buf[256 * 256]; surf_t *m; int w = s->w, h = s->h, lw, lh, big, fmt, n, k, stale = s->stale || s->ready != key_on + 1; u32 bytes;
    s->used = ++now;
    for (m = s->mip; m && !stale; m = m->mip) stale = m->stale;
    if (s->pal && s->alpha != (int)s->pal->stamp) { s->alpha = s->pal->stamp; stale = 1; }
    if (s->addr >= 0 && !stale) return 1;
    m = s;
    while (w > 256 || h > 256) { if (w > 1) w >>= 1; if (h > 1) h >>= 1; if (m->mip) m = m->mip; }
    lw = log2i(w); lh = log2i(h);
    if (w != 1 << lw || h != 1 << lh) { w = 1 << lw; h = 1 << lh; }
    if (lw - lh > 3) h = w >> 3;
    if (lh - lw > 3) w = h >> 3;
    lw = log2i(w); lh = log2i(h); big = lw > lh ? lw : lh;
    fmt = s->pf.dwFlags & DDPF_ALPHAPIXELS ? (s->bpp == 16 && s->pf.dwGBitMask == 0x3e0 ? 11 : 12) : key_on ? 11 : 10;
    { surf_t *q = m; for (n = 0, k = big; q && k >= 0; k--) { n++; q = q->mip; } if (m->w > 256 || m->h > 256) n = 1; }
    s->info.format = fmt; s->info.largeLod = 8 - big; s->info.smallLod = 8 - big + n - 1; s->info.aspectRatio = 3 - (lw - lh); s->info.data = 0;
    bytes = grTexTextureMemRequired(3, &s->info);
    if (s->addr >= 0 && s->bytes != (int)bytes) for (k = 0; k < nres; k++) if (res[k] == s) { evict(k); break; }
    if (s->addr < 0 && !place(s, bytes)) return 0;
    for (k = 0; k < n; k++, m = m->mip) {
        convert(buf, m, w, h, fmt, key_on, m->pal ? m->pal : s->pal);
        grTexDownloadMipMapLevel(0, s->addr, 8 - big + k, 8 - big, s->info.aspectRatio, fmt, 3, buf);
        m->stale = 0; if (w > 1) w >>= 1; if (h > 1) h >>= 1;
    }
    for (m = s; m; m = m->mip) m->stale = 0;
    s->ss = lw >= lh ? 256.0f : (float)(256 >> (lh - lw)); s->ts = lh >= lw ? 256.0f : (float)(256 >> (lw - lh)); s->ready = key_on + 1;
    dlog("texture %d: %dx%d format %d, %d levels, %u bytes at %d", s->handle, s->w, s->h, fmt, n, bytes, s->addr);
    return 1;
}

/* ------------------------------------------------------------------ settings, sent only when something changed */
static int dirty = 1, cur_ca = -1, use_tex, use_fog, need_alpha; static float ss, ts;
void d3d_state_lost(void) { dirty = 1; }
/* dirty: 1 = anything may have changed, 2 = only which texture. Carmageddon 2 takes another texture 200 to 300 times a frame. */
static void rs_set(DWORD k, DWORD v) { if (k == 1) { D->rs[1] = v; dirty |= 2; } else if (k < 256 && D->rs[k] != v) { D->rs[k] = v; dirty = 1; } }
static int fog_on(void) { return D->rs[D3DRENDERSTATE_FOGENABLE] != 0; }
static void apply(void) {
    DWORD *r = D->rs; surf_t *t = tex_of(r[1]); int key, ta, ab, b, m; static int was_key; static DWORD cur_alpha; static int cur_mips;
    if (!dirty && !(t && (t->stale || t->addr < 0))) { if (t) t->used = ++now; return; }
    key = t && t->keyed && !(t->pf.dwFlags & DDPF_ALPHAPIXELS) && (r[D3DRENDERSTATE_COLORKEYENABLE] || D->version == 1);
    if (t && !tex_ready(t, key)) t = 0;
    /* The texture goes into the other settings only by whether there is one, its key, alpha and mipmaps. */
    if (!(dirty & 1) && t && use_tex && key == was_key && cur_alpha == (t->pf.dwFlags & DDPF_ALPHAPIXELS) && cur_mips == (t->info.smallLod != t->info.largeLod)) {
        dirty = 0; ss = t->ss; ts = t->ts; grTexSource(0, t->addr, 3, &t->info); return;
    }
    dirty = 0; cur_ca = -1; was_key = key; if (t) { cur_alpha = t->pf.dwFlags & DDPF_ALPHAPIXELS; cur_mips = t->info.smallLod != t->info.largeLod; }
    use_tex = t != 0; use_fog = fog_on();
    ta = t && (key || t->pf.dwFlags & DDPF_ALPHAPIXELS); ab = r[D3DRENDERSTATE_ALPHABLENDENABLE] != 0; b = r[D3DRENDERSTATE_TEXTUREMAPBLEND];
    need_alpha = ab || key || r[D3DRENDERSTATE_ALPHATESTENABLE];
    if (t) {
        int mn = r[D3DRENDERSTATE_TEXTUREMIN], ad = r[D3DRENDERSTATE_TEXTUREADDRESS], au = r[44] ? r[44] : ad, av = r[45] ? r[45] : ad;
        ss = t->ss; ts = t->ts;
        grTexSource(0, t->addr, 3, &t->info);
        grTexFilterMode(0, mn == 2 || mn == 4 || mn == 6, r[D3DRENDERSTATE_TEXTUREMAG] != 1);
        grTexMipMapMode(0, mn >= 3 && t->info.smallLod != t->info.largeLod, 0);
        grTexClampMode(0, au == 3, av == 3);
        grTexCombine(0, FN_LOCAL, 0, FN_LOCAL, 0, 0, 0);
        switch (b) {
        case D3DTBLEND_DECAL: case D3DTBLEND_COPY: case D3DTBLEND_DECALMASK: grColorCombine(FN_SCALE, FAC_ONE, ITERATED, OTHER_TEXTURE, 0); break;
        case D3DTBLEND_DECALALPHA: if (ta) grColorCombine(FN_BLEND, FAC_TEX_A, ITERATED, OTHER_TEXTURE, 0); else grColorCombine(FN_SCALE, FAC_ONE, ITERATED, OTHER_TEXTURE, 0); break;
        case D3DTBLEND_ADD: grColorCombine(FN_SCALE_ADD, FAC_ONE, ITERATED, OTHER_TEXTURE, 0); break;
        default: grColorCombine(FN_SCALE, FAC_LOCAL, ITERATED, OTHER_TEXTURE, 0);
        }
    } else grColorCombine(FN_LOCAL, 0, ITERATED, OTHER_ITERATED, 0);
    /* 0 only the vertices' alpha, 1 only the texture's, 2 both, 3 solid */
    m = !ta ? t && (b == D3DTBLEND_DECAL || b == D3DTBLEND_COPY) ? 3 : 0 : b == D3DTBLEND_MODULATE || b == D3DTBLEND_DECAL || b == D3DTBLEND_COPY ? 1 : b == D3DTBLEND_MODULATEALPHA || key ? 2 : 0;
    need_alpha = need_alpha && m != 1 && m != 3; use_tex |= m << 4;
    grAlphaBlendFunction(4, 0, 4, 0);
    if (ab) {
        static const u8 S[14] = { 4, 0, 4, 4, 0, 1, 5, 3, 7, 2, 6, 15, 1, 5 }, T[14] = { 0, 0, 4, 2, 6, 1, 5, 3, 7, 0, 4, 0, 5, 1 };    /* what a Voodoo has not got becomes one or zero */
        int s = r[D3DRENDERSTATE_SRCBLEND], d = r[D3DRENDERSTATE_DESTBLEND];
        if (s > 13) s = 2;
        if (d > 13) d = 1;
        if (s >= 12) d = s;
        grAlphaBlendFunction(S[s], T[d], 4, 0);
    }
    if (r[D3DRENDERSTATE_ALPHATESTENABLE] && r[D3DRENDERSTATE_ALPHAFUNC] >= 1 && r[D3DRENDERSTATE_ALPHAFUNC] <= 8) {
        DWORD f = r[D3DRENDERSTATE_ALPHAREF]; if (f > 255) f >>= 8;                /* some games still give 16.16 */
        grAlphaTestReferenceValue((u8)(f > 255 ? 255 : f)); grAlphaTestFunction(r[D3DRENDERSTATE_ALPHAFUNC] - 1);
    } else if (key) { grAlphaTestReferenceValue(m == 1 ? 127 : 0); grAlphaTestFunction(4); } else grAlphaTestFunction(CMP_ALWAYS);
    if (r[D3DRENDERSTATE_ZENABLE] && D->target && D->target->z) { DWORD z = r[D3DRENDERSTATE_ZFUNC]; grDepthBufferMode(DEPTH_Z); grDepthBufferFunction(z >= 1 && z <= 8 ? z - 1 : 3); grDepthMask(r[D3DRENDERSTATE_ZWRITEENABLE] != 0); }
    else { grDepthBufferMode(DEPTH_OFF); grDepthMask(0); }
    grColorMask(1, 0); grCullMode(r[D3DRENDERSTATE_CULLMODE] == D3DCULL_CW ? 2 : r[D3DRENDERSTATE_CULLMODE] == D3DCULL_CCW ? 1 : 0);
    if (use_fog) { grFogMode(1); grFogColorValue(r[D3DRENDERSTATE_FOGCOLOR] & 0xffffff); } else grFogMode(0);
    if (D->cur) { D3DVIEWPORT2 *v = &D->cur->v; grClipWindow(v->dwX, v->dwY, v->dwX + v->dwWidth, v->dwY + v->dwHeight); }
    grRenderBuffer(card.front == D->target ? BUF_FRONT : BUF_BACK);
}
/* The alpha for blending: the vertices' own, or one value for the whole shape when the vertices' alpha is taken by the fog. */
static void alpha_from(int constant, int value) {
    int k = constant ? 256 + value : 0, m = use_tex >> 4;
    if (m == 3) { constant = 1; value = 255; k = 511; }
    if (k == cur_ca) return;
    cur_ca = k;
    if (constant) grConstantColorValue((u32)value << 24);
    if (m == 0 || m == 3) grAlphaCombine(FN_LOCAL, 0, constant ? CONSTANT : ITERATED, OTHER_CONSTANT, 0);
    else grAlphaCombine(FN_SCALE, m == 1 ? FAC_ONE : FAC_LOCAL_A, constant ? CONSTANT : ITERATED, OTHER_TEXTURE, 0);
}

void card_clear(surf_t *s, const RECT *r, int colour, u32 c565, int depth, float z) {
    RECT q; int d;
    if (r) q = *r; else { q.left = q.top = 0; q.right = card.w; q.bottom = card.h; }
    if (q.left < 0) q.left = 0;
    if (q.top < 0) q.top = 0;
    if (q.right > card.w) q.right = card.w;
    if (q.bottom > card.h) q.bottom = card.h;
    if (q.left >= q.right || q.top >= q.bottom) return;
    grRenderBuffer(s && card.front == s ? BUF_FRONT : BUF_BACK);
    grClipWindow(q.left, q.top, q.right, q.bottom); grColorMask(colour, 0); grDepthBufferMode(depth ? DEPTH_Z : DEPTH_OFF); grDepthMask(depth);
    d = (int)(z * 65535.0f); if (d < 0) d = 0; if (d > 65535) d = 65535;
    grBufferClear(to_rgb(c565), 0, (u16)d);
    d3d_state_lost();
}

/* ------------------------------------------------------------------ drawing */
static float fog_of(float d) {                                   /* 1 is no fog */
    DWORD *l = D->ls, *r = D->rs; int m = l[D3DLIGHTSTATE_FOGMODE]; float a = *(float *)&l[D3DLIGHTSTATE_FOGSTART], b = *(float *)&l[D3DLIGHTSTATE_FOGEND], n = *(float *)&l[D3DLIGHTSTATE_FOGDENSITY], f;
    if (r[D3DRENDERSTATE_FOGTABLEMODE]) { m = r[D3DRENDERSTATE_FOGTABLEMODE]; a = *(float *)&r[36]; b = *(float *)&r[37]; n = *(float *)&r[38]; }
    if (m == D3DFOG_LINEAR) f = b != a ? (b - d) / (b - a) : 1; else if (m == D3DFOG_EXP) f = (float)exp(-d * n); else if (m == D3DFOG_EXP2) f = (float)exp(-d * n * d * n); else return 1;
    return f < 0 ? 0 : f > 1 ? 1 : f;
}
/* Direct3D 5 has the middle of a pixel at a whole number, Glide at a half. */
static void put(GrVertex *g, const vtx_t *v, DWORD c) {
    float w = v->w;
    if (!(w > 0)) w = 1.0f;
    g->x = v->x + 0.5f; g->y = v->y + 0.5f; g->ooz = (v->z < 0 ? 0 : v->z > 1 ? 1 : v->z) * 65535.0f; g->z = 0; g->oow = g->tmuvtx[0].oow = w;
    g->r = (float)(c >> 16 & 255); g->g = (float)(c >> 8 & 255); g->b = (float)(c & 255); g->a = (float)(c >> 24);
    if (use_fog) g->a = D->rs[D3DRENDERSTATE_FOGTABLEMODE] ? 255.0f - 255.0f * fog_of(v->z) : (float)(255 - (v->s >> 24));
    if (use_tex & 1) { g->tmuvtx[0].sow = v->u * ss * w; g->tmuvtx[0].tow = v->v * ts * w; } else g->tmuvtx[0].sow = g->tmuvtx[0].tow = 0;
    g->tmuvtx[1] = g->tmuvtx[0];
}
/* Far outside the screen, positions no longer fit the command stream, so cut there. Everything in a GrVertex is linear on the screen. */
static int cut2(GrVertex *o, const GrVertex *in, int n, int y, float at, int less) {
    int i, k, m = 0;
    for (i = 0; i < n; i++) {
        const GrVertex *a = in + i, *b = in + (i + 1) % n; float p = (y ? a->y : a->x) - at, q = (y ? b->y : b->x) - at;
        if (less) { p = -p; q = -q; }
        if (p >= 0) o[m++] = *a;
        if ((p >= 0) != (q >= 0)) { float t = p / (p - q); const float *f = (const float *)a, *g = (const float *)b; float *h = (float *)&o[m++]; for (k = 0; k < (int)(sizeof *o / 4); k++) h[k] = f[k] + t * (g[k] - f[k]); }
    }
    return m;
}
static void emit(GrVertex *g, int n) {
    int i, wide = 0; GrVertex a[12], b[12]; float X = (float)card.w + 500.0f, Y = (float)card.h + 500.0f;
    for (i = 0; i < n; i++) if (g[i].x < -500 || g[i].y < -500 || g[i].x > X || g[i].y > Y) wide = 1;
    if (wide) { n = cut2(a, g, n, 0, -500, 0); n = cut2(b, a, n, 0, X, 1); n = cut2(a, b, n, 1, -500, 0); n = cut2(b, a, n, 1, Y, 1); g = b; }
    if (n < 3) return;
    if (n == 3) grDrawTriangle(g, g + 1, g + 2); else grDrawPolygonVertexList(n, g);
}
static float side(const vtx_t *v, int k) { switch (k) { case 0: return v->z; case 1: return v->w - v->z; case 2: return v->x + v->w; case 3: return v->w - v->x; case 4: return v->y + v->w; default: return v->w - v->y; } }
static void to_screen(vtx_t *v) {
    D3DVIEWPORT2 *p = &D->cur->v; float o = v->w != 0 ? 1.0f / v->w : 1.0f, x = v->x * o, y = v->y * o;
    v->x = p->dwX + (x + 1.0f) * 0.5f * p->dwWidth; v->y = p->dwY + (1.0f - y) * 0.5f * p->dwHeight; v->z = p->dvMinZ + v->z * o * (p->dvMaxZ - p->dvMinZ); v->w = o; v->tl = 1;
}
static DWORD mixc(DWORD a, DWORD b, float t) { DWORD r = 0; int k; for (k = 0; k < 32; k += 8) { int p = a >> k & 255, q = b >> k & 255; r |= (DWORD)(p + (int)((q - p) * t)) << k; } return r; }
static void tri(const vtx_t *A, const vtx_t *B, const vtx_t *C) {
    vtx_t p[12], q[12]; GrVertex g[12]; int n = 3, i, k, cull = D->rs[D3DRENDERSTATE_CULLMODE], flat = D->rs[D3DRENDERSTATE_SHADEMODE] == D3DSHADE_FLAT; DWORD c0 = A->c; float area;
    p[0] = *A; p[1] = *B; p[2] = *C;
    if (!A->tl) {
        for (k = 0; k < 6; k++) {
            int out = 0, m = 0;
            for (i = 0; i < n; i++) out += side(p + i, k) < 0;
            if (out == n) return;
            if (!out) continue;
            for (i = 0; i < n; i++) {
                const vtx_t *a = p + i, *b = p + (i + 1) % n; float s = side(a, k), t = side(b, k);
                if (s >= 0) q[m++] = *a;
                if ((s >= 0) != (t >= 0)) { float f = s / (s - t); vtx_t *o = q + m++; const float *u = &a->x, *v = &b->x; int j; for (j = 0; j < 6; j++) (&o->x)[j] = u[j] + f * (v[j] - u[j]); o->c = mixc(a->c, b->c, f); o->s = mixc(a->s, b->s, f); o->tl = 0; }
            }
            n = m; memcpy(p, q, n * sizeof *p);
            if (n < 3) return;
        }
        for (i = 0; i < n; i++) to_screen(p + i);
    }
    for (area = 0, i = 1; i + 1 < n; i++) area += (p[i].x - p[0].x) * (p[i + 1].y - p[0].y) - (p[i + 1].x - p[0].x) * (p[i].y - p[0].y);
    if (area == 0 || (cull == D3DCULL_CW && area > 0) || (cull == D3DCULL_CCW && area < 0)) return;
    if (use_fog && need_alpha) alpha_from(1, (int)(A->c >> 24)); else alpha_from(0, 0);
    for (i = 0; i < n; i++) put(g + i, p + i, flat ? c0 : p[i].c);
    emit(g, n);
}
static void line(vtx_t a, vtx_t b) {
    GrVertex g[2]; int k;
    if (!a.tl) for (k = 0; k < 6; k++) {
        float s = side(&a, k), t = side(&b, k), f; vtx_t *o; int j;
        if (s < 0 && t < 0) return;
        if (s >= 0 && t >= 0) continue;
        f = s / (s - t); o = s < 0 ? &a : &b; for (j = 0; j < 6; j++) { float u = (&a.x)[j], v = (&b.x)[j]; (&o->x)[j] = u + f * (v - u); }
    }
    if (!a.tl) { to_screen(&a); to_screen(&b); }
    if (use_fog && need_alpha) alpha_from(1, (int)(a.c >> 24)); else alpha_from(0, 0);
    put(g, &a, a.c); put(g + 1, &b, b.c); grDrawLine(g, g + 1);
}
static void point(vtx_t a) { GrVertex g; int k; if (!a.tl) { for (k = 0; k < 6; k++) if (side(&a, k) < 0) return; to_screen(&a); } alpha_from(0, 0); put(&g, &a, a.c); grDrawPoint(&g); }
static int not_ready(void) { dlog("3D into a picture that is not on the card: %p %dx%d", D->target, D->target ? D->target->w : 0, D->target ? D->target->h : 0); return 0; }
static int ready(void) { if (!card.open || !D->target || !on_card(D->target)) return not_ready(); settle(); apply(); D->target->gpu = 1; return 1; }

/* ------------------------------------------------------------------ triangles, the quick way */
/* Triangles share corners, so each corner is made ready for Glide once a call, when it is first used. The low byte of tag says on which
 * sides of the view it lies (as side() counts them), or that it is far off the screen: then the triangle takes the long way, tri(). The rest
 * is the call it was made ready for. Bits are looked at in place of floating-point compares, which are slow on a Pentium. */
typedef struct { GrVertex g; u32 tag; } ready_t;
#define FAR_OFF 0x40u
typedef union { float f; u32 u; int i; } bits_t;
static ready_t *rdy; static int rdy_n; static u32 call_nr; static u32 far_x, far_y; static bits_t level[256];      /* 0 to 255 as floats */

static struct { u32 call; int at; } lately[64];                      /* for SAME_AS */
static int quick_start(int nv) {
    bits_t b; int i;
    if (nv > rdy_n) { free(rdy); rdy = malloc(nv * sizeof *rdy); rdy_n = rdy ? nv : 0; if (!rdy) return 0; for (i = 0; i < nv; i++) rdy[i].tag = 0; }
    if (!level[255].u) for (i = 0; i < 256; i++) level[i].f = (float)i;
    if ((++call_nr & 0xffffff) == 0) { call_nr = 1; for (i = 0; i < rdy_n; i++) rdy[i].tag = 0; for (i = 0; i < 64; i++) lately[i].call = 0; }
    b.f = (float)card.w + 500.0f; far_x = b.u; b.f = (float)card.h + 500.0f; far_y = b.u;
    return 1;
}
static void make_ready(ready_t *o, const vtx_t *v) {
    bits_t x, y, z, w, b; u32 code = 0; float k; DWORD c = v->c; GrVertex *g = &o->g;
    x.f = v->x; y.f = v->y; z.f = v->z; w.f = v->w;
    if (!v->tl) {
        const D3DVIEWPORT2 *p = &D->cur->v; float n;
        code = z.u >> 31;
        b.f = w.f - z.f; code |= b.u >> 31 << 1; b.f = x.f + w.f; code |= b.u >> 31 << 2; b.f = w.f - x.f; code |= b.u >> 31 << 3;
        b.f = y.f + w.f; code |= b.u >> 31 << 4; b.f = w.f - y.f; code |= b.u >> 31 << 5;
        if (code || !(w.u << 1)) { o->tag = call_nr << 8 | (code ? code : FAR_OFF); return; }
        n = 1.0f / w.f; w.f = n;
        x.f = (float)p->dwX + (x.f * n + 1.0f) * 0.5f * (float)p->dwWidth; y.f = (float)p->dwY + (1.0f - y.f * n) * 0.5f * (float)p->dwHeight; z.f = p->dvMinZ + z.f * n * (p->dvMaxZ - p->dvMinZ);
    }
    if (w.i <= 0) w.f = 1.0f;
    x.f += 0.5f; y.f += 0.5f; g->x = x.f; g->y = y.f;                 /* the middle of a pixel, see put() */
    if ((x.u & 0x7fffffff) > far_x || (y.u & 0x7fffffff) > far_y) code = FAR_OFF;
    if (z.i < 0) z.u = 0; else if (z.i > 0x3f800000) z.u = 0x3f800000;
    g->ooz = z.f * 65535.0f; g->oow = w.f; g->tmuvtx[0].oow = w.f;
    ((bits_t *)&g->b)->u = level[c & 255].u; c >>= 8; ((bits_t *)&g->g)->u = level[c & 255].u; c >>= 8; ((bits_t *)&g->r)->u = level[c & 255].u; c >>= 8;
    if (use_fog) g->a = D->rs[D3DRENDERSTATE_FOGTABLEMODE] ? 255.0f - 255.0f * fog_of(z.f) : level[255 - (v->s >> 24)].f; else ((bits_t *)&g->a)->u = level[c].u;
    if (use_tex & 1) { k = ss * w.f; g->tmuvtx[0].sow = v->u * k; k = ts * w.f; g->tmuvtx[0].tow = v->v * k; } else g->tmuvtx[0].sow = g->tmuvtx[0].tow = 0;
    o->tag = call_nr << 8 | code;
}
static void quick_tri(const vtx_t *b, int i, int j, int k) {
    ready_t *A = rdy + i, *B = rdy + j, *C = rdy + k; u32 any;
    if (A->tag >> 8 != call_nr) make_ready(A, b + i);
    if (B->tag >> 8 != call_nr) make_ready(B, b + j);
    if (C->tag >> 8 != call_nr) make_ready(C, b + k);
    any = (A->tag | B->tag | C->tag) & 255;
    if (any) { if (A->tag & B->tag & C->tag & 63) return; tri(b + i, b + j, b + k); return; }
    if (D->rs[D3DRENDERSTATE_SHADEMODE] == D3DSHADE_FLAT && (b[i].c != b[j].c || b[i].c != b[k].c)) { tri(b + i, b + j, b + k); return; }
    if (use_fog && need_alpha) alpha_from(1, (int)(b[i].c >> 24)); else alpha_from(0, 0);
    grDrawTriangle(&A->g, &B->g, &C->g);
}

/* The same for corners that the game has already put on the screen (D3DTLVERTEX), straight from its own array. Games send meshes as loose triangles:
 * in Carmageddon 2 four corners in ten are copies of one a little earlier in the call, and those are made ready once. */
typedef struct { float x, y, z, w; DWORD c, s; float u, v; } tl_t;
static void take(vtx_t *o, const void *in, int kind);
/* nr = the first corner lately that is the same as corner nr, or nr itself. In the loop, not a function: a call costs as much as the work. */
#define SAME_AS(nr) { \
    const u32 *p_ = (const u32 *)(v + nr), *q_; u32 a_ = p_[0] >> 2 ^ p_[1]; int h_ = (int)((a_ >> 4 ^ a_) >> 12 & 63), e_ = lately[h_].at; \
    if (lately[h_].call == call_nr && (q_ = (const u32 *)(v + e_), p_[0] == q_[0]) && p_[1] == q_[1] \
        && !((p_[2] ^ q_[2]) | (p_[3] ^ q_[3]) | (p_[4] ^ q_[4]) | (p_[5] ^ q_[5]) | (p_[6] ^ q_[6]) | (p_[7] ^ q_[7]))) nr = e_; \
    else { lately[h_].call = call_nr; lately[h_].at = nr; } }
static void make_tl(ready_t *o, const tl_t *v) {
    bits_t x, y, z, w; u32 code = 0; float k; DWORD c = v->c; GrVertex *g = &o->g;
    x.f = v->x + 0.5f; y.f = v->y + 0.5f; z.f = v->z; w.f = v->w;    /* the middle of a pixel, see put() */
    if (w.i <= 0) w.f = 1.0f;
    g->x = x.f; g->y = y.f;
    if ((x.u & 0x7fffffff) > far_x || (y.u & 0x7fffffff) > far_y) code = FAR_OFF;
    if (z.i < 0) z.u = 0; else if (z.i > 0x3f800000) z.u = 0x3f800000;
    g->ooz = z.f * 65535.0f; ((bits_t *)&g->oow)->u = w.u; ((bits_t *)&g->tmuvtx[0].oow)->u = w.u;
    ((bits_t *)&g->b)->u = level[c & 255].u; c >>= 8; ((bits_t *)&g->g)->u = level[c & 255].u; c >>= 8; ((bits_t *)&g->r)->u = level[c & 255].u; c >>= 8;
    if (use_fog) g->a = D->rs[D3DRENDERSTATE_FOGTABLEMODE] ? 255.0f - 255.0f * fog_of(z.f) : level[255 - (v->s >> 24)].f; else ((bits_t *)&g->a)->u = level[c].u;
    if (use_tex & 1) { k = ss * w.f; g->tmuvtx[0].sow = v->u * k; k = ts * w.f; g->tmuvtx[0].tow = v->v * k; } else g->tmuvtx[0].sow = g->tmuvtx[0].tow = 0;
    o->tag = call_nr << 8 | code;
}
/* Flat shading: the first corner's colour for all three. The corners may belong to other triangles too, which then put theirs. */
static void one_colour(ready_t *A, ready_t *B, ready_t *C, DWORD c) {
    u32 b = level[c & 255].u, g = level[c >> 8 & 255].u, r = level[c >> 16 & 255].u, a = level[c >> 24].u;
#define PUT(o) ((bits_t *)&o->g.b)->u = b; ((bits_t *)&o->g.g)->u = g; ((bits_t *)&o->g.r)->u = r; if (!use_fog) ((bits_t *)&o->g.a)->u = a;
    PUT(A) PUT(B) PUT(C)
}
/* n triangles: the corners are ix's, or else the next three each time. */
static void list_tl(const tl_t *v, const WORD *ix, int n) {
    int i, j, k, at = 0, painted = 0, alone = n == 1, fogged = use_fog && need_alpha, flat = D->rs[D3DRENDERSTATE_SHADEMODE] == D3DSHADE_FLAT;
    if (!fogged) alpha_from(0, 0);
    for (; n > 0; n--) {
        ready_t *A, *B, *C; u32 any;
        if (ix) { i = ix[0]; j = ix[1]; k = ix[2]; ix += 3; }
        else { i = at; j = at + 1; k = at + 2; at += 3; if (!alone) { SAME_AS(i) SAME_AS(j) SAME_AS(k) } }
        A = rdy + i; B = rdy + j; C = rdy + k;
        if (A->tag >> 8 != call_nr) make_tl(A, v + i);
        if (B->tag >> 8 != call_nr) make_tl(B, v + j);
        if (C->tag >> 8 != call_nr) make_tl(C, v + k);
        any = (A->tag | B->tag | C->tag) & 255;
        if (any) {
            vtx_t p[3]; take(p, v + i, D3DVT_TLVERTEX); take(p + 1, v + j, D3DVT_TLVERTEX); take(p + 2, v + k, D3DVT_TLVERTEX); tri(p, p + 1, p + 2); continue;
        }
        if (flat && (painted || v[i].c != v[j].c || v[i].c != v[k].c)) { one_colour(A, B, C, v[i].c); painted = 1; }
        if (fogged) alpha_from(1, (int)(v[i].c >> 24));
        grDrawTriangle(&A->g, &B->g, &C->g);
    }
}

/* ------------------------------------------------------------------ transform and lighting */
static void mul(D3DMATRIX *o, const D3DMATRIX *a, const D3DMATRIX *b) { D3DMATRIX r; const float *p = (const float *)a, *q = (const float *)b; float *t = (float *)&r; int i, j; for (i = 0; i < 4; i++) for (j = 0; j < 4; j++) t[i * 4 + j] = p[i * 4] * q[j] + p[i * 4 + 1] * q[4 + j] + p[i * 4 + 2] * q[8 + j] + p[i * 4 + 3] * q[12 + j]; *o = r; }
static void ident(D3DMATRIX *m) { memset(m, 0, sizeof *m); m->_11 = m->_22 = m->_33 = m->_44 = 1; }
static D3DMATRIX WV, WVP; static float adj[4];
static void setup_transform(void) {
    mul(&WV, &D->world, &D->view); mul(&WVP, &WV, &D->proj);
    adj[0] = adj[1] = 1; adj[2] = adj[3] = 0;                   /* the game's clip volume to -1..1 */
    if (D->cur) { D3DVIEWPORT2 *v = &D->cur->v; if (v->dvClipWidth > 0) { adj[0] = 2.0f / v->dvClipWidth; adj[2] = -1.0f - v->dvClipX * adj[0]; } if (v->dvClipHeight > 0) { adj[1] = 2.0f / v->dvClipHeight; adj[3] = 1.0f - v->dvClipY * adj[1]; } }
}
static int clampc(float f) { return f <= 0 ? 0 : f >= 1 ? 255 : (int)(f * 255.0f + 0.5f); }
static float unit(float *v) { float l = (float)sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); if (l > 0) { v[0] /= l; v[1] /= l; v[2] /= l; } return l; }
static DWORD lit(const float *p, const float *n) {
    mat_t *m = mat_of(D->ls[D3DLIGHTSTATE_MATERIAL]); DWORD a = D->ls[D3DLIGHTSTATE_AMBIENT]; float N[3], P[3], r, g, b; light_t *l; const D3DMATRIX *W = &D->world;
    if (!m) return 0xffffffff;
    r = m->m.emissive.r + m->m.ambient.r * (a >> 16 & 255) / 255.0f; g = m->m.emissive.g + m->m.ambient.g * (a >> 8 & 255) / 255.0f; b = m->m.emissive.b + m->m.ambient.b * (a & 255) / 255.0f;
    N[0] = n[0] * W->_11 + n[1] * W->_21 + n[2] * W->_31; N[1] = n[0] * W->_12 + n[1] * W->_22 + n[2] * W->_32; N[2] = n[0] * W->_13 + n[1] * W->_23 + n[2] * W->_33; unit(N);
    P[0] = p[0] * W->_11 + p[1] * W->_21 + p[2] * W->_31 + W->_41; P[1] = p[0] * W->_12 + p[1] * W->_22 + p[2] * W->_32 + W->_42; P[2] = p[0] * W->_13 + p[1] * W->_23 + p[2] * W->_33 + W->_43;
    for (l = D->cur ? D->cur->lights : 0; l; l = l->next) {
        const D3DLIGHT2 *q = &l->l; float d[3], k, f = 1;
        if (q->dwSize >= sizeof *q && !(q->dwFlags & D3DLIGHT_ACTIVE)) continue;
        if (q->dltType == D3DLIGHT_DIRECTIONAL) { d[0] = -q->dvDirection.x; d[1] = -q->dvDirection.y; d[2] = -q->dvDirection.z; unit(d); }
        else {
            float t; d[0] = q->dvPosition.x - P[0]; d[1] = q->dvPosition.y - P[1]; d[2] = q->dvPosition.z - P[2]; t = unit(d);
            if (t > q->dvRange) continue;
            k = q->dvAttenuation0 + q->dvAttenuation1 * t + q->dvAttenuation2 * t * t; if (k > 0) f = 1 / k;
            if (q->dltType == D3DLIGHT_SPOT) { float s[3], c, i = (float)cos(q->dvTheta * 0.5f), o = (float)cos(q->dvPhi * 0.5f); s[0] = -q->dvDirection.x; s[1] = -q->dvDirection.y; s[2] = -q->dvDirection.z; unit(s); c = s[0] * d[0] + s[1] * d[1] + s[2] * d[2]; if (c < o) continue; if (c < i && i > o) f *= (c - o) / (i - o); }
        }
        k = N[0] * d[0] + N[1] * d[1] + N[2] * d[2]; if (k <= 0) continue;
        k *= f; r += k * m->m.diffuse.r * q->dcvColor.r; g += k * m->m.diffuse.g * q->dcvColor.g; b += k * m->m.diffuse.b * q->dcvColor.b;
    }
    return (DWORD)clampc(m->m.diffuse.a) << 24 | (DWORD)clampc(r) << 16 | (DWORD)clampc(g) << 8 | clampc(b);
}
/* One vertex as the game gave it. kind: D3DVT_VERTEX, LVERTEX or TLVERTEX */
static void take(vtx_t *o, const void *in, int kind) {
    const float *f = in; const DWORD *d = in; float x, y, z, w;
    if (kind == D3DVT_TLVERTEX) { o->x = f[0]; o->y = f[1]; o->z = f[2]; o->w = f[3]; o->c = d[4]; o->s = d[5]; o->u = f[6]; o->v = f[7]; o->tl = 1; return; }
    x = f[0]; y = f[1]; z = f[2]; w = x * WVP._14 + y * WVP._24 + z * WVP._34 + WVP._44;
    o->x = (x * WVP._11 + y * WVP._21 + z * WVP._31 + WVP._41) * adj[0] + w * adj[2]; o->y = (x * WVP._12 + y * WVP._22 + z * WVP._32 + WVP._42) * adj[1] + w * adj[3];
    o->z = x * WVP._13 + y * WVP._23 + z * WVP._33 + WVP._43; o->w = w; o->u = f[6]; o->v = f[7]; o->tl = 0;
    if (kind == D3DVT_LVERTEX) { o->c = d[4]; o->s = d[5]; } else { o->c = lit(f, f + 3); o->s = 0xff000000; }
    if (fog_on() && D->ls[D3DLIGHTSTATE_FOGMODE]) { float e = x * WV._13 + y * WV._23 + z * WV._33 + WV._43; o->s = (o->s & 0xffffff) | (DWORD)clampc(fog_of(e < 0 ? -e : e)) << 24; }
}
static vtx_t *buf; static int buf_n;
static vtx_t *room(int n) { if (n > buf_n) { buf = realloc(buf, n * sizeof *buf); buf_n = n; } return buf; }
static void draw(int prim, int kind, const u8 *v, int nv, const WORD *ix, int n) {
    vtx_t *b; int i;
#define V(i) (b + (ix ? ix[i] : (i)))
#define N(i) (ix ? ix[i] : (i))
    if (nv <= 0 || nv > 65536 || !ready()) return;
    if (kind != D3DVT_TLVERTEX) { if (!D->cur) return; setup_transform(); }
    if (!ix) n = nv; else for (i = 0; i < n; i++) if (ix[i] >= nv) return;
    if (!quick_start(nv)) return;
    if (prim == D3DPT_TRIANGLELIST && kind == D3DVT_TLVERTEX) { list_tl((const tl_t *)v, ix, n / 3); return; }
    b = room(nv); for (i = 0; i < nv; i++) take(b + i, v + i * 32, kind);
    switch (prim) {
    case D3DPT_POINTLIST: for (i = 0; i < n; i++) point(*V(i)); break;
    case D3DPT_LINELIST: for (i = 0; i + 1 < n; i += 2) line(*V(i), *V(i + 1)); break;
    case D3DPT_LINESTRIP: for (i = 0; i + 1 < n; i++) line(*V(i), *V(i + 1)); break;
    case D3DPT_TRIANGLELIST: for (i = 0; i + 2 < n; i += 3) quick_tri(b, N(i), N(i + 1), N(i + 2)); break;
    case D3DPT_TRIANGLESTRIP: for (i = 0; i + 2 < n; i++) if (i & 1) quick_tri(b, N(i), N(i + 2), N(i + 1)); else quick_tri(b, N(i), N(i + 1), N(i + 2)); break;
    case D3DPT_TRIANGLEFAN: for (i = 1; i + 1 < n; i++) quick_tri(b, N(0), N(i), N(i + 1)); break;
    }
#undef V
#undef N
}

/* ------------------------------------------------------------------ small objects */
#define REFS(T, p) M(ULONG) p##_add(void *me) { SELF(T, o); return ++o->refs; }
M(HRESULT) ok1(void *me) { (void)me; return D3D_OK; }
M(HRESULT) ok2(void *me, void *a) { (void)me; (void)a; return D3D_OK; }
M(HRESULT) ok3(void *me, void *a, void *b) { (void)me; (void)a; (void)b; return D3D_OK; }
M(HRESULT) ok4(void *me, void *a, void *b, void *c) { (void)me; (void)a; (void)b; (void)c; return D3D_OK; }
M(HRESULT) ok5(void *me, void *a, void *b, void *c, void *d) { (void)me; (void)a; (void)b; (void)c; (void)d; return D3D_OK; }

REFS(light_t, l)
M(ULONG) l_rel(void *me) { SELF(light_t, o); int n = --o->refs; if (n <= 0) free(o); return n; }
M(HRESULT) l_qi(void *me, const GUID *g, void **o) { SELF(light_t, l); if (same_guid(g, &iu) || same_guid(g, &ilight)) { l->refs++; *o = me; return D3D_OK; } *o = 0; return E_NOINTERFACE; }
M(HRESULT) l_set(void *me, D3DLIGHT2 *q) { SELF(light_t, l); memset(&l->l, 0, sizeof l->l); memcpy(&l->l, q, q->dwSize < sizeof l->l ? q->dwSize : sizeof l->l); return D3D_OK; }
M(HRESULT) l_get(void *me, D3DLIGHT2 *q) { SELF(light_t, l); memcpy(q, &l->l, q->dwSize < sizeof l->l ? q->dwSize : sizeof l->l); return D3D_OK; }
void *light_vt[] = { l_qi, l_add, l_rel, ok2, l_set, l_get };

REFS(mat_t, m)
M(ULONG) m_rel(void *me) { SELF(mat_t, o); int n = --o->refs; if (n <= 0) { if (o->handle) mats[o->handle] = 0; free(o); } return n; }
M(HRESULT) m_qi(void *me, const GUID *g, void **o) { SELF(mat_t, m); if (same_guid(g, &iu) || same_guid(g, &imat1)) *o = &m->f1; else if (same_guid(g, &imat2)) *o = &m->f2; else { *o = 0; return E_NOINTERFACE; } m->refs++; return D3D_OK; }
M(HRESULT) m_set(void *me, D3DMATERIAL *q) { SELF(mat_t, m); m->m = *q; return D3D_OK; }
M(HRESULT) m_get(void *me, D3DMATERIAL *q) { SELF(mat_t, m); *q = m->m; return D3D_OK; }
M(HRESULT) m_handle(void *me, void *d, DWORD *h) { SELF(mat_t, m); int i; (void)d; if (!m->handle) for (i = 1; i < 1024; i++) if (!mats[i]) { mats[i] = m; m->handle = i; break; } *h = m->handle; return D3D_OK; }
void *mat1_vt[] = { m_qi, m_add, m_rel, ok2, m_set, m_get, m_handle, ok1, ok1 };
void *mat2_vt[] = { m_qi, m_add, m_rel, m_set, m_get, m_handle };

REFS(view_t, v)
M(ULONG) v_rel(void *me) { SELF(view_t, o); int n = --o->refs; if (n <= 0) { if (D && D->cur == o) D->cur = 0; free(o); } return n; }
M(HRESULT) v_qi(void *me, const GUID *g, void **o) { SELF(view_t, v); if (same_guid(g, &iu) || same_guid(g, &iview1)) *o = &v->f1; else if (same_guid(g, &iview2)) *o = &v->f2; else { *o = 0; return E_NOINTERFACE; } v->refs++; return D3D_OK; }
M(HRESULT) v_get(void *me, D3DVIEWPORT *q) { SELF(view_t, v); *q = v->v1; return D3D_OK; }
M(HRESULT) v_set(void *me, D3DVIEWPORT *q) {                     /* the older way: a scale in pixels around the middle */
    SELF(view_t, v); D3DVIEWPORT2 *t = &v->v; v->v1 = *q; memset(t, 0, sizeof *t); t->dwSize = sizeof *t;
    t->dwX = q->dwX; t->dwY = q->dwY; t->dwWidth = q->dwWidth; t->dwHeight = q->dwHeight; t->dvMaxZ = 1;
    t->dvClipWidth = q->dvScaleX != 0 ? (float)q->dwWidth / q->dvScaleX : 2; t->dvClipX = -t->dvClipWidth / 2; t->dvClipHeight = q->dvScaleY != 0 ? (float)q->dwHeight / q->dvScaleY : 2; t->dvClipY = t->dvClipHeight / 2;
    dirty = 1; return D3D_OK;
}
M(HRESULT) v_get2(void *me, D3DVIEWPORT2 *q) { SELF(view_t, v); *q = v->v; return D3D_OK; }
M(HRESULT) v_set2(void *me, D3DVIEWPORT2 *q) {
    SELF(view_t, v); D3DVIEWPORT *o = &v->v1; v->v = *q; o->dwSize = sizeof *o; o->dwX = q->dwX; o->dwY = q->dwY; o->dwWidth = q->dwWidth; o->dwHeight = q->dwHeight; o->dvMinZ = q->dvMinZ; o->dvMaxZ = q->dvMaxZ;
    o->dvScaleX = q->dvClipWidth != 0 ? q->dwWidth / q->dvClipWidth : 0; o->dvScaleY = q->dvClipHeight != 0 ? q->dwHeight / q->dvClipHeight : 0; o->dvMaxX = o->dvMaxY = 1;
    if (v->v.dvMinZ == v->v.dvMaxZ) { v->v.dvMinZ = 0; v->v.dvMaxZ = 1; }
    dirty = 1; return D3D_OK;
}
M(HRESULT) v_transform(void *me, DWORD n, D3DTRANSFORMDATA *t, DWORD f, DWORD *off) {
    SELF(view_t, v); view_t *keep; DWORD i, all = ~0u, any = 0; (void)f;
    if (!D) return D3DERR_VIEWPORTHASNODEVICE;
    keep = D->cur; D->cur = v; setup_transform();
    for (i = 0; i < n; i++) {
        const float *p = (const float *)((u8 *)t->lpIn + i * t->dwInSize); float *o = (float *)((u8 *)t->lpOut + i * t->dwOutSize); vtx_t q; float w; DWORD in[8]; DWORD c = 0; int k;
        memcpy(in, p, 12); in[4] = in[5] = 0; memset(in + 6, 0, 8); take(&q, in, D3DVT_LVERTEX); w = q.w;
        for (k = 0; k < 6; k++) if (side(&q, k) < 0) { static const u8 bit[6] = { 16, 32, 1, 2, 8, 4 }; c |= bit[k]; }
        if (t->lpHOut) { t->lpHOut[i].dwFlags = c; t->lpHOut[i].hx = q.x; t->lpHOut[i].hy = q.y; t->lpHOut[i].hz = q.z; }
        all &= c; any |= c; if (w == 0) q.w = 1;
        to_screen(&q); o[0] = q.x; o[1] = q.y; o[2] = q.z; o[3] = q.w;
    }
    t->dwClipUnion = any; t->dwClipIntersection = n ? all : 0; if (off) *off = n ? all : 0;
    D->cur = keep; return D3D_OK;
}
M(HRESULT) v_bg(void *me, DWORD h) { SELF(view_t, v); v->bg = h; return D3D_OK; }
M(HRESULT) v_getbg(void *me, DWORD *h, BOOL *ok) { SELF(view_t, v); *h = v->bg; *ok = v->bg != 0; return D3D_OK; }
M(HRESULT) v_clear(void *me, DWORD n, D3DRECT *r, DWORD f) {
    SELF(view_t, v); mat_t *m = mat_of(v->bg); DWORD i, c = 0; RECT q; int col = (f & D3DCLEAR_TARGET) != 0;
    if (!card.open || !D) return D3D_OK;
    settle();
    if (m) c = (DWORD)(clampc(m->m.diffuse.r) & 0xf8) << 8 | (clampc(m->m.diffuse.g) & 0xfc) << 3 | clampc(m->m.diffuse.b) >> 3;
    if (col && D->target) D->target->gpu = 1;
    for (i = 0; i < n; i++) { q.left = r[i].x1; q.top = r[i].y1; q.right = r[i].x2; q.bottom = r[i].y2; card_clear(D->target, &q, col, c, (f & D3DCLEAR_ZBUFFER) != 0, 1.0f); }
    return D3D_OK;
}
M(HRESULT) v_addl(void *me, void *l) { SELF(view_t, v); light_t *p = l ? (light_t *)((face_t *)l)->obj : 0, *q; if (!p) return DDERR_INVALIDPARAMS; for (q = v->lights; q; q = q->next) if (q == p) return D3D_OK; p->refs++; p->next = v->lights; v->lights = p; return D3D_OK; }
M(HRESULT) v_dell(void *me, void *l) { SELF(view_t, v); light_t *p = l ? (light_t *)((face_t *)l)->obj : 0, **q; for (q = &v->lights; *q; q = &(*q)->next) if (*q == p) { *q = p->next; l_rel(&p->f); return D3D_OK; } return DDERR_INVALIDPARAMS; }
M(HRESULT) v_nextl(void *me, void *l, void **o, DWORD f) { SELF(view_t, v); light_t *p = f == D3DNEXT_HEAD || !l ? v->lights : ((light_t *)((face_t *)l)->obj)->next; *o = p ? &p->f : 0; if (p) p->refs++; return p ? D3D_OK : DDERR_INVALIDPARAMS; }
void *view_vt[] = { v_qi, v_add, v_rel, ok2, v_get, v_set, v_transform, ok3, v_bg, v_getbg, ok2, ok3, v_clear, v_addl, v_dell, v_nextl, v_get2, v_set2 };

REFS(exec_t, e)
M(ULONG) e_rel(void *me) { SELF(exec_t, o); int n = --o->refs; if (n <= 0) { free(o->data); free(o); } return n; }
M(HRESULT) e_qi(void *me, const GUID *g, void **o) { SELF(exec_t, e); if (same_guid(g, &iu) || same_guid(g, &iexec)) { e->refs++; *o = me; return D3D_OK; } *o = 0; return E_NOINTERFACE; }
M(HRESULT) e_lock(void *me, D3DEXECUTEBUFFERDESC *d) { SELF(exec_t, e); d->dwFlags = D3DDEB_BUFSIZE | D3DDEB_CAPS | D3DDEB_LPDATA; d->dwCaps = D3DDEBCAPS_SYSTEMMEMORY; d->dwBufferSize = e->size; d->lpData = e->data; return D3D_OK; }
M(HRESULT) e_set(void *me, D3DEXECUTEDATA *d) { SELF(exec_t, e); e->e = *d; return D3D_OK; }
M(HRESULT) e_get(void *me, D3DEXECUTEDATA *d) { SELF(exec_t, e); *d = e->e; return D3D_OK; }
void *exec_vt[] = { e_qi, e_add, e_rel, ok3, e_lock, ok1, e_set, e_get, ok5, ok2 };

/* ------------------------------------------------------------------ the device */
static void prim_caps(D3DPRIMCAPS *p) {
    memset(p, 0, sizeof *p); p->dwSize = sizeof *p;
    p->dwMiscCaps = D3DPMISCCAPS_MASKZ | D3DPMISCCAPS_CULLNONE | D3DPMISCCAPS_CULLCW | D3DPMISCCAPS_CULLCCW;
    p->dwRasterCaps = D3DPRASTERCAPS_DITHER | D3DPRASTERCAPS_ZTEST | D3DPRASTERCAPS_SUBPIXEL | D3DPRASTERCAPS_FOGVERTEX | D3DPRASTERCAPS_FOGTABLE;
    p->dwZCmpCaps = p->dwAlphaCmpCaps = 0xff; p->dwSrcBlendCaps = 0x1ffb & ~8 & ~4; p->dwDestBlendCaps = 0xff & ~0; p->dwSrcBlendCaps |= D3DPBLENDCAPS_ONE;
    p->dwShadeCaps = D3DPSHADECAPS_COLORFLATRGB | D3DPSHADECAPS_COLORGOURAUDRGB | D3DPSHADECAPS_ALPHAFLATBLEND | D3DPSHADECAPS_ALPHAGOURAUDBLEND | D3DPSHADECAPS_FOGFLAT | D3DPSHADECAPS_FOGGOURAUD;
    p->dwTextureCaps = D3DPTEXTURECAPS_PERSPECTIVE | D3DPTEXTURECAPS_POW2 | D3DPTEXTURECAPS_ALPHA | D3DPTEXTURECAPS_TRANSPARENCY;
    p->dwTextureFilterCaps = D3DPTFILTERCAPS_NEAREST | D3DPTFILTERCAPS_LINEAR | D3DPTFILTERCAPS_MIPNEAREST | D3DPTFILTERCAPS_MIPLINEAR;
    p->dwTextureBlendCaps = D3DPTBLENDCAPS_DECAL | D3DPTBLENDCAPS_MODULATE | D3DPTBLENDCAPS_DECALALPHA | D3DPTBLENDCAPS_MODULATEALPHA | D3DPTBLENDCAPS_COPY | D3DPTBLENDCAPS_ADD;
    p->dwTextureAddressCaps = D3DPTADDRESSCAPS_WRAP | D3DPTADDRESSCAPS_CLAMP | D3DPTADDRESSCAPS_INDEPENDENTUV;
}
static void dev_desc(D3DDEVICEDESC *d) {
    memset(d, 0, sizeof *d); d->dwSize = sizeof *d;
    d->dwFlags = D3DDD_COLORMODEL | D3DDD_DEVCAPS | D3DDD_TRANSFORMCAPS | D3DDD_LIGHTINGCAPS | D3DDD_BCLIPPING | D3DDD_LINECAPS | D3DDD_TRICAPS | D3DDD_DEVICERENDERBITDEPTH | D3DDD_DEVICEZBUFFERBITDEPTH | D3DDD_MAXBUFFERSIZE | D3DDD_MAXVERTEXCOUNT;
    d->dcmColorModel = D3DCOLOR_RGB; d->dwDevCaps = D3DDEVCAPS_FLOATTLVERTEX | D3DDEVCAPS_EXECUTESYSTEMMEMORY | D3DDEVCAPS_TLVERTEXSYSTEMMEMORY | D3DDEVCAPS_TEXTUREVIDEOMEMORY | D3DDEVCAPS_DRAWPRIMTLVERTEX;
    d->dtcTransformCaps.dwSize = sizeof d->dtcTransformCaps; d->dtcTransformCaps.dwCaps = D3DTRANSFORMCAPS_CLIP; d->bClipping = 1;
    d->dlcLightingCaps.dwSize = sizeof d->dlcLightingCaps; d->dlcLightingCaps.dwCaps = D3DLIGHTCAPS_POINT | D3DLIGHTCAPS_SPOT | D3DLIGHTCAPS_DIRECTIONAL; d->dlcLightingCaps.dwLightingModel = D3DLIGHTINGMODEL_RGB;
    prim_caps(&d->dpcLineCaps); prim_caps(&d->dpcTriCaps); d->dwDeviceRenderBitDepth = d->dwDeviceZBufferBitDepth = DDBD_16; d->dwMaxVertexCount = 65535;
    d->dwMinTextureWidth = d->dwMinTextureHeight = 1; d->dwMaxTextureWidth = d->dwMaxTextureHeight = 256;
}
static void give_desc(D3DDEVICEDESC *o, int real) { D3DDEVICEDESC d; DWORD n; if (!o) return; n = o->dwSize; if (n < 32 || n > sizeof d) n = sizeof d; dev_desc(&d); if (!real) memset(&d, 0, sizeof d); d.dwSize = n; memcpy(o, &d, n); }

int dev_create(surf_t *t, int version, void **out) {
    dev_t *d = calloc(1, sizeof *d); DWORD *r = d->rs; float one = 1.0f;
    d->f1.vt = dev1_vt; d->f2.vt = dev2_vt; d->f1.obj = d->f2.obj = d; d->refs = 1; d->version = version; d->target = t;
    ident(&d->world); ident(&d->view); ident(&d->proj);
    r[D3DRENDERSTATE_TEXTUREADDRESS] = 1; r[D3DRENDERSTATE_TEXTUREPERSPECTIVE] = 1; r[D3DRENDERSTATE_ZENABLE] = t->z != 0; r[D3DRENDERSTATE_ZWRITEENABLE] = 1; r[D3DRENDERSTATE_FILLMODE] = 3; r[D3DRENDERSTATE_SHADEMODE] = 2;
    r[D3DRENDERSTATE_TEXTUREMAG] = r[D3DRENDERSTATE_TEXTUREMIN] = 1; r[D3DRENDERSTATE_SRCBLEND] = 2; r[D3DRENDERSTATE_DESTBLEND] = 1; r[D3DRENDERSTATE_TEXTUREMAPBLEND] = 2; r[D3DRENDERSTATE_CULLMODE] = 3; r[D3DRENDERSTATE_ZFUNC] = 4; r[D3DRENDERSTATE_ALPHAFUNC] = 8;
    r[37] = *(DWORD *)&one; r[38] = r[37]; d->ls[D3DLIGHTSTATE_FOGEND] = d->ls[D3DLIGHTSTATE_FOGDENSITY] = r[37];
    dlog("device %p, version %d, on %p %dx%d caps %lx, depth %p", d, version, t, t->w, t->h, t->caps, t->z);
    D = d; card.target = t; dirty = 1; card.fresh = 1; stand_in(t);
    if (t->caps & DDSCAPS_PRIMARYSURFACE && t->next && !(t->caps & DDSCAPS_BACKBUFFER)) dlog("device on the front buffer");
    *out = version == 1 ? &d->f1 : &d->f2; return 1;
}
int dev_query(surf_t *t, const GUID *g, void **out) { if (same_guid(g, &hal) || same_guid(g, &rgbdev) || same_guid(g, &ramp) || same_guid(g, &idev1)) return dev_create(t, 1, out); return 0; }
REFS(dev_t, x)
M(ULONG) x_rel(void *me) { SELF(dev_t, o); int n = --o->refs; if (n <= 0) { dlog("device %p goes", o); if (D == o) D = 0; free(o->vb); free(o->ib); free(o); } return n; }
M(HRESULT) x_qi(void *me, const GUID *g, void **o) { SELF(dev_t, d); if (same_guid(g, &iu) || same_guid(g, &idev1)) *o = &d->f1; else if (same_guid(g, &idev2)) *o = &d->f2; else { dlog("device: unknown interface %08lx", g->Data1); *o = 0; return E_NOINTERFACE; } d->refs++; return D3D_OK; }
M(HRESULT) x_caps(void *me, D3DDEVICEDESC *a, D3DDEVICEDESC *b) { (void)me; give_desc(a, 1); give_desc(b, 0); return D3D_OK; }
M(HRESULT) x_swap(void *me, void *a, void *b) { surf_t *s = surf_of(a), *t = surf_of(b); int h; (void)me; if (!s || !t) return DDERR_INVALIDPARAMS; h = s->handle; s->handle = t->handle; t->handle = h; texs[s->handle] = s; texs[t->handle] = t; dirty = 1; return D3D_OK; }
M(HRESULT) x_newexec(void *me, D3DEXECUTEBUFFERDESC *d, void **o, void *x) { exec_t *e = calloc(1, sizeof *e); (void)me; (void)x; e->f.vt = exec_vt; e->f.obj = e; e->refs = 1; e->size = d->dwBufferSize; e->data = calloc(1, e->size + 16); if (d->dwFlags & D3DDEB_LPDATA && d->lpData) memcpy(e->data, d->lpData, e->size); *o = &e->f; return D3D_OK; }
static void ls_set(DWORD k, DWORD v) { if (k < 16) D->ls[k] = v; }
M(HRESULT) x_exec(void *me, void *eb, void *vp, DWORD flags) {
    SELF(dev_t, d); exec_t *e = (exec_t *)((face_t *)eb)->obj; u8 *p, *end, *base; const u8 *src; vtx_t *b; int nv, i, n, live; (void)flags;
    D = d; if (vp && d->cur != (view_t *)((face_t *)vp)->obj) { d->cur = (view_t *)((face_t *)vp)->obj; dirty = 1; }
    if (dlog_all) dlog("execute, vertices at %lu (%lu), instructions at %lu (%lu), first %08lx", e->e.dwVertexOffset, e->e.dwVertexCount, e->e.dwInstructionOffset, e->e.dwInstructionLength, *(DWORD *)(e->data + e->e.dwInstructionOffset));
    base = p = e->data + e->e.dwInstructionOffset; end = e->data + e->size; src = e->data + e->e.dwVertexOffset; nv = (int)((end - src) / 32); if (nv > 65536) nv = 65536; b = room(nv + 1);
    while (p + 4 <= end) {
        int op = p[0], sz = p[1]; n = *(WORD *)(p + 2); p += 4;
        if (op == D3DOP_EXIT) break;
        if (p + sz * n > end) { dlog("execute buffer: instruction %d, %d x %d, is cut off", op, n, sz); break; }
        if (dlog_all) dlog("  instruction %d, %d x %d", op, n, sz);
        switch (op) {
        case D3DOP_STATERENDER: for (i = 0; i < n; i++) rs_set(((DWORD *)(p + i * sz))[0], ((DWORD *)(p + i * sz))[1]); break;
        case D3DOP_STATELIGHT: for (i = 0; i < n; i++) ls_set(((DWORD *)(p + i * sz))[0], ((DWORD *)(p + i * sz))[1]); break;
        case D3DOP_STATETRANSFORM: for (i = 0; i < n; i++) { DWORD *q = (DWORD *)(p + i * sz); D3DMATRIX *m = mtx_of(q[1]); if (m) { if (q[0] == 1) d->world = *m; else if (q[0] == 2) d->view = *m; else if (q[0] == 3) d->proj = *m; } } break;
        case D3DOP_MATRIXLOAD: for (i = 0; i < n; i++) { DWORD *q = (DWORD *)(p + i * sz); if (mtx_of(q[0]) && mtx_of(q[1])) *mtx_of(q[0]) = *mtx_of(q[1]); } break;
        case D3DOP_MATRIXMULTIPLY: for (i = 0; i < n; i++) { DWORD *q = (DWORD *)(p + i * sz); if (mtx_of(q[0]) && mtx_of(q[1]) && mtx_of(q[2])) mul(mtx_of(q[0]), mtx_of(q[1]), mtx_of(q[2])); } break;
        case D3DOP_TEXTURELOAD: for (i = 0; i < n; i++) { DWORD *q = (DWORD *)(p + i * sz); surf_t *t = tex_of(q[0]), *s = tex_of(q[1]); if (s && t) ((HRESULT (__stdcall *)(void *, void *))tex2_vt[5])(&t->tex2, &s->tex2); } break;
        case D3DOP_PROCESSVERTICES:
            for (i = 0; i < n; i++) {
                D3DPROCESSVERTICES *q = (D3DPROCESSVERTICES *)(p + i * sz); int k, t = q->dwFlags & 7, kind = t == D3DPROCESSVERTICES_COPY ? D3DVT_TLVERTEX : t == D3DPROCESSVERTICES_TRANSFORM ? D3DVT_LVERTEX : D3DVT_VERTEX;
                if (q->wStart + q->dwCount > (DWORD)nv || q->wDest + q->dwCount > (DWORD)nv) continue;
                if (kind != D3DVT_TLVERTEX) setup_transform();
                for (k = 0; k < (int)q->dwCount; k++) take(b + q->wDest + k, src + (q->wStart + k) * 32, kind);
            } break;
        case D3DOP_TRIANGLE: live = ready() && quick_start(nv); for (i = 0; live && i < n; i++) { WORD *q = (WORD *)(p + i * sz); if (q[0] < nv && q[1] < nv && q[2] < nv) quick_tri(b, q[0], q[1], q[2]); } break;
        case D3DOP_LINE: live = ready(); for (i = 0; live && i < n; i++) { WORD *q = (WORD *)(p + i * sz); if (q[0] < nv && q[1] < nv) line(b[q[0]], b[q[1]]); } break;
        case D3DOP_POINT: live = ready(); for (i = 0; live && i < n; i++) { WORD *q = (WORD *)(p + i * sz); int k; for (k = 0; k < q[0] && q[1] + k < nv; k++) point(b[q[1] + k]); } break;
        case D3DOP_BRANCHFORWARD: for (i = 0; i < n; i++) { DWORD *q = (DWORD *)(p + i * sz); if ((((e->e.dsStatus.dwStatus & q[0]) == q[1]) != 0) != (q[2] != 0)) { if (!q[3]) return D3D_OK; p = p - 4 + q[3]; goto next; } } break;
        case D3DOP_SPAN: case D3DOP_SETSTATUS: break;
        default: dlog("execute buffer: unknown instruction %d at %d", op, (int)(p - base)); return D3D_OK;
        }
        p += sz * n;
next:   ;
    }
    return D3D_OK;
}
static view_t *view_of(void *v) { return v ? (view_t *)((face_t *)v)->obj : 0; }
M(HRESULT) x_addv(void *me, void *v) { SELF(dev_t, d); view_t *p = view_of(v), *q; if (!p) return DDERR_INVALIDPARAMS; for (q = d->views; q; q = q->next) if (q == p) return D3D_OK; p->refs++; p->next = d->views; d->views = p; return D3D_OK; }
M(HRESULT) x_delv(void *me, void *v) { SELF(dev_t, d); view_t *p = view_of(v), **q; for (q = &d->views; *q; q = &(*q)->next) if (*q == p) { *q = p->next; if (d->cur == p) d->cur = 0; v_rel(&p->f1); return D3D_OK; } return DDERR_INVALIDPARAMS; }
static HRESULT nextv(dev_t *d, view_t *v, void **o, DWORD f, int two) { view_t *p = f == D3DNEXT_HEAD || !v ? d->views : v->next; *o = p ? two ? &p->f2 : &p->f1 : 0; if (p) p->refs++; return p ? D3D_OK : DDERR_INVALIDPARAMS; }
M(HRESULT) x_nextv1(void *me, void *v, void **o, DWORD f) { SELF(dev_t, d); return nextv(d, view_of(v), o, f, 0); }
M(HRESULT) x_nextv2(void *me, void *v, void **o, DWORD f) { SELF(dev_t, d); return nextv(d, view_of(v), o, f, 1); }
M(HRESULT) x_texf(void *me, HRESULT (__stdcall *cb)(DDSURFACEDESC *, void *), void *ctx) {
    static const DWORD f[4][4] = { { 0x7c00, 0x3e0, 0x1f, 0x8000 }, { 0xf800, 0x7e0, 0x1f, 0 }, { 0xf00, 0xf0, 0xf, 0xf000 }, { 0, 0, 0, 0 } }; int i; (void)me;
    for (i = 0; i < 4; i++) {
        DDSURFACEDESC d; DDPIXELFORMAT *p = &d.ddpfPixelFormat; memset(&d, 0, sizeof d); d.dwSize = sizeof d; d.dwFlags = DDSD_CAPS | DDSD_PIXELFORMAT; d.ddsCaps.dwCaps = DDSCAPS_TEXTURE;
        p->dwSize = sizeof *p; p->dwFlags = DDPF_RGB; p->dwRGBBitCount = 16; p->dwRBitMask = f[i][0]; p->dwGBitMask = f[i][1]; p->dwBBitMask = f[i][2]; p->dwRGBAlphaBitMask = f[i][3];
        if (f[i][3]) p->dwFlags |= DDPF_ALPHAPIXELS;
        if (i == 3) { p->dwRGBBitCount = 8; p->dwFlags |= DDPF_PALETTEINDEXED8; }
        if (cb(&d, ctx) != D3DENUMRET_OK) break;
    }
    return D3D_OK;
}
M(HRESULT) x_newm(void *me, DWORD *h) { int i; (void)me; for (i = 1; i < 256; i++) if (!mtx[i]) { mtx[i] = malloc(sizeof(D3DMATRIX)); ident(mtx[i]); *h = i; return D3D_OK; } return DDERR_OUTOFMEMORY; }
M(HRESULT) x_setm(void *me, DWORD h, D3DMATRIX *m) { (void)me; if (!mtx_of(h)) return DDERR_INVALIDPARAMS; *mtx[h] = *m; return D3D_OK; }
M(HRESULT) x_getm(void *me, DWORD h, D3DMATRIX *m) { (void)me; if (!mtx_of(h)) return DDERR_INVALIDPARAMS; *m = *mtx[h]; return D3D_OK; }
M(HRESULT) x_delm(void *me, DWORD h) { (void)me; if (!mtx_of(h)) return DDERR_INVALIDPARAMS; free(mtx[h]); mtx[h] = 0; return D3D_OK; }
M(HRESULT) x_begin(void *me) { SELF(dev_t, d); D = d; if (dlog_all) dlog("begin scene, target %p card %d gpu %d", d->target, on_card(d->target), d->target->gpu); return D3D_OK; }
static void *d3d_face[2];
M(HRESULT) x_d3d1(void *me, void **o) { (void)me; *o = d3d_face[0]; d_add_(me); return *o ? D3D_OK : DDERR_GENERIC; }
M(HRESULT) x_d3d2(void *me, void **o) { (void)me; *o = d3d_face[1]; d_add_(me); return *o ? D3D_OK : DDERR_GENERIC; }
M(HRESULT) x_curv(void *me, void *v) { SELF(dev_t, d); d->cur = view_of(v); dirty = 1; return D3D_OK; }
M(HRESULT) x_getv(void *me, void **v) { SELF(dev_t, d); if (!d->cur) { *v = 0; return D3DERR_NOCURRENTVIEWPORT; } d->cur->refs++; *v = &d->cur->f2; return D3D_OK; }
M(HRESULT) x_target(void *me, void *s, DWORD f) { SELF(dev_t, d); (void)f; d->target = card.target = surf_of(s); dirty = 1; if (card.target) stand_in(card.target); return D3D_OK; }
M(HRESULT) x_gettarget(void *me, void **s) { SELF(dev_t, d); *s = &d->target->f; d->target->refs++; return D3D_OK; }
M(HRESULT) x_im(void *me, DWORD p, DWORD v, DWORD f) { SELF(dev_t, d); (void)f; d->prim = p; d->vt = v; d->vn = d->in = d->indexed = 0; return D3D_OK; }
M(HRESULT) x_imi(void *me, DWORD p, DWORD v, void *data, DWORD n, DWORD f) { SELF(dev_t, d); (void)f; d->prim = p; d->vt = v; d->in = 0; d->indexed = 1; d->vn = n; if ((int)n > d->vcap) { d->vcap = n; d->vb = realloc(d->vb, n * 32); } memcpy(d->vb, data, n * 32); return D3D_OK; }
M(HRESULT) x_vert(void *me, void *v) { SELF(dev_t, d); if (d->vn >= d->vcap) { d->vcap = d->vcap * 2 + 64; d->vb = realloc(d->vb, d->vcap * 32); } memcpy(d->vb + d->vn++ * 32, v, 32); return D3D_OK; }
M(HRESULT) x_index(void *me, DWORD i) { SELF(dev_t, d); if (d->in >= d->icap) { d->icap = d->icap * 2 + 64; d->ib = realloc(d->ib, d->icap * 2); } d->ib[d->in++] = (WORD)i; return D3D_OK; }
M(HRESULT) x_end(void *me, DWORD f) { SELF(dev_t, d); (void)f; D = d; draw(d->prim, d->vt, d->vb, d->vn, d->indexed ? d->ib : 0, d->in); return D3D_OK; }
M(HRESULT) x_getrs(void *me, DWORD k, DWORD *v) { SELF(dev_t, d); *v = k < 256 ? d->rs[k] : 0; return D3D_OK; }
M(HRESULT) x_setrs(void *me, DWORD k, DWORD v) { SELF(dev_t, d); D = d; rs_set(k, v); return D3D_OK; }
M(HRESULT) x_getls(void *me, DWORD k, DWORD *v) { SELF(dev_t, d); *v = k < 16 ? d->ls[k] : 0; return D3D_OK; }
M(HRESULT) x_setls(void *me, DWORD k, DWORD v) { SELF(dev_t, d); D = d; ls_set(k, v); return D3D_OK; }
static D3DMATRIX *which(dev_t *d, DWORD k) { return k == 1 ? &d->world : k == 2 ? &d->view : k == 3 ? &d->proj : 0; }
M(HRESULT) x_sett(void *me, DWORD k, D3DMATRIX *m) { SELF(dev_t, d); if (which(d, k)) *which(d, k) = *m; return D3D_OK; }
M(HRESULT) x_gett(void *me, DWORD k, D3DMATRIX *m) { SELF(dev_t, d); if (which(d, k)) *m = *which(d, k); return D3D_OK; }
M(HRESULT) x_mult(void *me, DWORD k, D3DMATRIX *m) { SELF(dev_t, d); if (which(d, k)) mul(which(d, k), m, which(d, k)); return D3D_OK; }
M(HRESULT) x_draw(void *me, DWORD p, DWORD v, void *data, DWORD n, DWORD f) { SELF(dev_t, d); (void)f; D = d; draw(p, v, data, n, 0, 0); return D3D_OK; }
M(HRESULT) x_drawi(void *me, DWORD p, DWORD v, void *data, DWORD n, WORD *ix, DWORD ni, DWORD f) { SELF(dev_t, d); (void)f; D = d; draw(p, v, data, n, ix, ni); return D3D_OK; }
M(HRESULT) x_setclip(void *me, D3DCLIPSTATUS *c) { SELF(dev_t, d); d->clip = *c; return D3D_OK; }
M(HRESULT) x_getclip(void *me, D3DCLIPSTATUS *c) { SELF(dev_t, d); *c = d->clip; return D3D_OK; }
void *dev1_vt[] = { x_qi, x_add, x_rel, ok4, x_caps, x_swap, x_newexec, ok2, x_exec, x_addv, x_delv, x_nextv1, ok5, ok3, x_texf, x_newm, x_setm, x_getm, x_delm, x_begin, ok1, x_d3d1 };
void *dev2_vt[] = { x_qi, x_add, x_rel, x_caps, x_swap, ok2, x_addv, x_delv, x_nextv2, x_texf, x_begin, ok1, x_d3d2, x_curv, x_getv, x_target, x_gettarget, x_im, x_imi, x_vert, x_index, x_end,
    x_getrs, x_setrs, x_getls, x_setls, x_sett, x_gett, x_mult, x_draw, x_drawi, x_setclip, x_getclip };

/* ------------------------------------------------------------------ IDirect3D */
/* Windows lists its two software renderers first, and some games count on that: Forsaken takes only the third or a later one. Whichever a game takes, the card draws. */
M(HRESULT) i_enum(void *me, HRESULT (__stdcall *cb)(GUID *, char *, char *, D3DDEVICEDESC *, D3DDEVICEDESC *, void *), void *ctx) {
    static const GUID *all[3] = { &ramp, &rgbdev, &hal }; static char *about[3] = { "Microsoft Direct3D Mono(Ramp) Software Emulation", "Microsoft Direct3D RGB Software Emulation", "Glide ISA Direct3D" }, *name[3] = { "Ramp Emulation", "RGB Emulation", "Direct3D HAL" };
    int i; (void)me; dlog("list of 3D devices");
    for (i = 0; i < 3; i++) {
        D3DDEVICEDESC card, soft; GUID g = *all[i]; card.dwSize = soft.dwSize = sizeof card; give_desc(&card, i == 2); give_desc(&soft, i < 2); if (!i) soft.dcmColorModel = D3DCOLOR_MONO;
        if (cb(&g, about[i], name[i], &card, &soft, ctx) != D3DENUMRET_OK) break;
    }
    return D3D_OK;
}
M(HRESULT) i_light(void *me, void **o, void *x) { light_t *l = calloc(1, sizeof *l); (void)me; (void)x; l->f.vt = light_vt; l->f.obj = l; l->refs = 1; *o = &l->f; return D3D_OK; }
static mat_t *new_mat(void) { mat_t *m = calloc(1, sizeof *m); m->f1.vt = mat1_vt; m->f2.vt = mat2_vt; m->f1.obj = m->f2.obj = m; m->refs = 1; return m; }
M(HRESULT) i_mat1(void *me, void **o, void *x) { (void)me; (void)x; *o = &new_mat()->f1; return D3D_OK; }
M(HRESULT) i_mat2(void *me, void **o, void *x) { (void)me; (void)x; *o = &new_mat()->f2; return D3D_OK; }
static view_t *new_view(void) { view_t *v = calloc(1, sizeof *v); v->f1.vt = v->f2.vt = view_vt; v->f1.obj = v->f2.obj = v; v->refs = 1; return v; }
M(HRESULT) i_view1(void *me, void **o, void *x) { (void)me; (void)x; *o = &new_view()->f1; return D3D_OK; }
M(HRESULT) i_view2(void *me, void **o, void *x) { (void)me; (void)x; *o = &new_view()->f2; return D3D_OK; }
M(HRESULT) i_find(void *me, D3DFINDDEVICESEARCH *s, D3DFINDDEVICERESULT *r) {
    (void)me; if (s->dwFlags & D3DFDS_GUID && !same_guid(&s->guid, &hal)) return DDERR_NOTFOUND;
    if (s->dwFlags & D3DFDS_HARDWARE && !s->bHardWare) return DDERR_NOTFOUND;
    r->guid = hal; r->ddHwDesc.dwSize = r->ddSwDesc.dwSize = sizeof r->ddHwDesc; give_desc(&r->ddHwDesc, 1); give_desc(&r->ddSwDesc, 0); return D3D_OK;
}
M(HRESULT) i_create(void *me, const GUID *g, void *s, void **o) { (void)me; (void)g; if (!s) return DDERR_INVALIDPARAMS; dev_create(surf_of(s), 2, o); return D3D_OK; }
void *d3d1_vt[] = { d_qi, d_add_, d_rel_, ok2, i_enum, i_light, i_mat1, i_view1, i_find };
void *d3d2_vt[] = { d_qi, d_add_, d_rel_, i_enum, i_light, i_mat2, i_view2, i_find, i_create };
