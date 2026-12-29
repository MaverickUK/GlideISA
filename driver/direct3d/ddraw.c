/* ddraw.dll for the Glide ISA card: DirectDraw and Direct3D, up to DirectX 5, on top of glide2x.dll. It goes into a game's own folder, so
 * Windows' own ddraw.dll is not touched. Every surface has its pixels in the PC's memory; what the game draws in 2D goes to the card when it
 * unlocks, blits or flips. The card has its own monitor output, so the desktop's mode never changes. */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dx.h"

card_t card;
static int mode_w, mode_h, mode_bpp = 16; static u32 pal_stamp;
int same_guid(const GUID *a, const GUID *b) { return !memcmp(a, b, sizeof *a); }
int dlog_all;
/* DDRAWISA.LOG, only when the setting is there: set DDRAWISA=1. DDRAWISA=2 also has every 2D call */
void dlog(const char *fmt, ...) {
    static FILE *f; static int n; va_list a; static int on = -1;
    if (on < 0) { char t[8]; on = GetEnvironmentVariableA("DDRAWISA", t, 8) != 0; if (on && t[0] == '2') dlog_all = 1; }
    if (!on || n > 20000) return;
    if (!f) f = fopen("DDRAWISA.LOG", "w");
    if (f) { va_start(a, fmt); vfprintf(f, fmt, a); va_end(a); fputc('\n', f); fflush(f); n++; }
}
#define G4(n, a, b, c, d0, d1, d2, d3, d4, d5, d6, d7) const GUID n = { a, b, c, { d0, d1, d2, d3, d4, d5, d6, d7 } }
static G4(iu, 0, 0, 0, 0xC0, 0, 0, 0, 0, 0, 0, 0x46);
static G4(idd, 0x6C14DB80, 0xA733, 0x11CE, 0xA5, 0x21, 0, 0x20, 0xAF, 0x0B, 0xE5, 0x60);
static G4(idd2, 0xB3A6F3E0, 0x2B43, 0x11CF, 0xA2, 0xDE, 0, 0xAA, 0, 0xB9, 0x33, 0x56);
static G4(ids, 0x6C14DB81, 0xA733, 0x11CE, 0xA5, 0x21, 0, 0x20, 0xAF, 0x0B, 0xE5, 0x60);
static G4(ids2, 0x57805885, 0x6EEC, 0x11CF, 0x94, 0x41, 0xA8, 0x23, 0x03, 0xC1, 0x0E, 0x27);
static G4(ids3, 0xDA044E00, 0x69B2, 0x11D0, 0xA1, 0xD5, 0, 0xAA, 0, 0xB8, 0xDF, 0xBB);
static G4(it1, 0x2CDCD9E0, 0x25A0, 0x11CF, 0xA3, 0x1A, 0, 0xAA, 0, 0xB9, 0x33, 0x56);
static G4(it2, 0x93281502, 0x8CF8, 0x11D0, 0x89, 0xAB, 0, 0xA0, 0xC9, 0x05, 0x41, 0x29);
static G4(i3d1, 0x3BBA0080, 0x2421, 0x11CF, 0xA3, 0x1A, 0, 0xAA, 0, 0xB9, 0x33, 0x56);
static G4(i3d2, 0x6AAE1EC1, 0x662A, 0x11D0, 0x88, 0x9D, 0, 0xAA, 0, 0xBB, 0xB7, 0x6A);

/* ------------------------------------------------------------------ the card */
static int find_card(void) { static int found = -1; GrHwConfiguration c; if (found < 0) { grGlideInit(); found = grSstQueryHardware(&c) && c.num_sst > 0; if (found) grSstSelect(0); } return found; }
static int res_of(int w, int h) {
    static const short r[][3] = { { 320, 200, 0 }, { 320, 240, 1 }, { 400, 256, 2 }, { 512, 384, 3 }, { 640, 200, 4 }, { 640, 350, 5 }, { 640, 400, 6 }, { 640, 480, 7 }, { 800, 600, 8 }, { 960, 720, 9 }, { 856, 480, 10 }, { 512, 256, 11 }, { 1024, 768, 12 } };
    int i; for (i = 0; i < 13; i++) if (r[i][0] == w && r[i][1] == h) return r[i][2];
    return -1;
}
static void card_close(void) { if (card.open) { grSstWinClose(); card.open = 0; } }
static int card_open(int w, int h) {
    int r = res_of(w, h);
    if (card.open && card.w == w && card.h == h) return 1;
    card_close();
    if (r < 0 || !find_card() || !grSstWinOpen((u32)(size_t)card.win, (u32)r, 0, 0, 0, 2, 1)) return 0;
    card.open = 1; card.w = w; card.h = h;
    grGammaCorrectionValue(1.0f); d3d_reset();
    grBufferClear(0, 0, 0xffff); grBufferSwap(0); grBufferClear(0, 0, 0xffff);
    return 1;
}
static int on_card(const surf_t *s) { return card.open && s->caps & (DDSCAPS_PRIMARYSURFACE | DDSCAPS_BACKBUFFER | DDSCAPS_FLIP) && !(s->caps & DDSCAPS_ZBUFFER) && s->w == card.w && s->h == card.h; }
static int buffer_of(const surf_t *s) { return card.front == s ? BUF_FRONT : BUF_BACK; }
u32 to_rgb(DWORD c) { u32 r = c >> 11 & 31, g = c >> 5 & 63, b = c & 31; return (r << 3 | r >> 2) << 16 | (g << 2 | g >> 4) << 8 | (b << 3 | b >> 2); }

/* One row of any surface as 565. */
static void row565(u16 *d, const surf_t *s, const u8 *p, int n) {
    int i;
    if (s->bpp == 8) { const PALETTEENTRY *e = s->pal ? s->pal->e : card.front && card.front->pal ? card.front->pal->e : 0; for (i = 0; i < n; i++) d[i] = e ? (u16)((e[p[i]].peRed & 0xf8) << 8 | (e[p[i]].peGreen & 0xfc) << 3 | e[p[i]].peBlue >> 3) : 0; }
    else if (s->bpp == 32) for (i = 0; i < n; i++) { u32 c = ((const u32 *)p)[i]; d[i] = (u16)((c >> 8 & 0xf800) | (c >> 5 & 0x7e0) | (c >> 3 & 0x1f)); }
    else if (s->bpp == 24) for (i = 0; i < n; i++, p += 3) d[i] = (u16)((p[2] & 0xf8) << 8 | (p[1] & 0xfc) << 3 | p[0] >> 3);
    else if (s->pf.dwGBitMask == 0x3e0) for (i = 0; i < n; i++) { u16 c = ((const u16 *)p)[i]; d[i] = (u16)((c & 0x7fe0) << 1 | (c & 0x1f)); }
    else memcpy(d, p, n * 2);
}
static void send_rect(surf_t *s, int x0, int y0, int x1, int y1) {
    static u16 *all; static int size; int y, w;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > s->w) x1 = s->w;
    if (y1 > s->h) y1 = s->h;
    if (!on_card(s) || x0 >= x1 || y0 >= y1) return;
    w = x1 - x0;
    if (s->bpp == 16 && s->pf.dwGBitMask == 0x7e0) { grLfbWriteRegion(buffer_of(s), x0, y0, LFB_565, w, y1 - y0, s->pitch, s->bits + y0 * s->pitch + x0 * 2); return; }
    if (size < s->w * s->h) { size = s->w * s->h; free(all); all = malloc(size * 2); if (!all) { size = 0; return; } }
    for (y = y0; y < y1; y++) row565(all + (y - y0) * w, s, s->bits + y * s->pitch + x0 * s->bpp / 8, w);      /* in one piece: every write is work for the Pi */
    grLfbWriteRegion(buffer_of(s), x0, y0, LFB_565, w, y1 - y0, w * 2, all);
}
static void fetch(surf_t *s) {
    if (!s->gpu) return;
    s->gpu = 0;
    if (on_card(s) && s->bpp == 16) grLfbReadRegion(buffer_of(s), 0, 0, s->w, s->h, s->pitch, s->bits);
}

/* ------------------------------------------------------------------ palettes and clippers */
#define UNTOUCHED 0x0861        /* a colour no text has */
extern void *pal_vt[], *clip_vt[], *surf_vt[], *tex1_vt[], *tex2_vt[], *dd1_vt[], *dd2_vt[];
typedef struct { face_t f; int refs; HWND win; } clip_t;
M(HRESULT) no_qi(void *me, const GUID *g, void **o) { (void)me; (void)g; if (o) *o = 0; return E_NOINTERFACE; }
M(ULONG) pal_add(void *me) { SELF(pal_t, p); return ++p->refs; }
M(ULONG) pal_rel(void *me) { SELF(pal_t, p); int n = --p->refs; if (n <= 0) free(p); return n; }
M(HRESULT) pal_caps(void *me, DWORD *c) { (void)me; *c = DDPCAPS_8BIT | DDPCAPS_ALLOW256; return DD_OK; }
M(HRESULT) pal_get(void *me, DWORD f, DWORD b, DWORD n, PALETTEENTRY *e) { SELF(pal_t, p); (void)f; if (b + n > 256) return DDERR_INVALIDPARAMS; memcpy(e, p->e + b, n * 4); return DD_OK; }
M(HRESULT) ok3(void *me, void *a, void *b) { (void)me; (void)a; (void)b; return DD_OK; }
M(HRESULT) pal_init(void *me, void *a, DWORD b, void *c) { (void)me; (void)a; (void)b; (void)c; return DDERR_ALREADYINITIALIZED; }
M(HRESULT) pal_set(void *me, DWORD f, DWORD b, DWORD n, PALETTEENTRY *e) {
    SELF(pal_t, p); (void)f;
    if (b + n > 256) return DDERR_INVALIDPARAMS;
    memcpy(p->e + b, e, n * 4); p->stamp = ++pal_stamp;
    if (card.front && card.front->pal == p && card.front->bpp == 8) send_rect(card.front, 0, 0, card.front->w, card.front->h);
    return DD_OK;
}
void *pal_vt[] = { no_qi, pal_add, pal_rel, pal_caps, pal_get, pal_init, pal_set };
M(ULONG) clip_add(void *me) { SELF(clip_t, p); return ++p->refs; }
M(ULONG) clip_rel(void *me) { SELF(clip_t, p); int n = --p->refs; if (n <= 0) free(p); return n; }
M(HRESULT) clip_list(void *me, RECT *r, RGNDATA *d, DWORD *n) { (void)me; (void)r; (void)d; if (n) *n = 0; return DDERR_NOCLIPLIST; }
M(HRESULT) clip_wnd(void *me, HWND *w) { SELF(clip_t, p); *w = p->win; return DD_OK; }
M(HRESULT) clip_chg(void *me, BOOL *b) { (void)me; *b = 0; return DD_OK; }
M(HRESULT) clip_setw(void *me, DWORD f, HWND w) { SELF(clip_t, p); (void)f; p->win = w; return DD_OK; }
void *clip_vt[] = { no_qi, clip_add, clip_rel, clip_list, clip_wnd, ok3, clip_chg, ok3, clip_setw };

/* ------------------------------------------------------------------ surfaces */
surf_t *surf_of(void *i) { return i ? (surf_t *)((face_t *)i)->obj : 0; }
static void describe(const surf_t *s, DDSURFACEDESC *d) {
    DWORD n = d->dwSize; memset(d, 0, sizeof *d); d->dwSize = n;
    d->dwFlags = DDSD_CAPS | DDSD_HEIGHT | DDSD_WIDTH | DDSD_PITCH | DDSD_PIXELFORMAT;
    d->dwHeight = s->h; d->dwWidth = s->w; d->lPitch = s->pitch; d->ddsCaps.dwCaps = s->caps; d->ddpfPixelFormat = s->pf;
    if (s->caps & DDSCAPS_ZBUFFER) { d->dwFlags |= DDSD_ZBUFFERBITDEPTH; d->dwZBufferBitDepth = 16; }
    if (s->keyed) { d->dwFlags |= DDSD_CKSRCBLT; d->ddckCKSrcBlt = s->ck; }
    if (s->mip) { const surf_t *m; int k = 1; for (m = s->mip; m; m = m->mip) k++; d->dwFlags |= DDSD_MIPMAPCOUNT; d->dwMipMapCount = k; }
}
static void rgb_format(DDPIXELFORMAT *p, int bpp) {
    memset(p, 0, sizeof *p); p->dwSize = sizeof *p; p->dwFlags = DDPF_RGB; p->dwRGBBitCount = bpp;
    if (bpp == 8) p->dwFlags |= DDPF_PALETTEINDEXED8;
    else if (bpp == 16) { p->dwRBitMask = 0xf800; p->dwGBitMask = 0x7e0; p->dwBBitMask = 0x1f; }
    else { p->dwRBitMask = 0xff0000; p->dwGBitMask = 0xff00; p->dwBBitMask = 0xff; }
}
static surf_t *surf_new(int w, int h, const DDPIXELFORMAT *pf, DWORD caps) {
    surf_t *s = calloc(1, sizeof *s);
    s->f.vt = surf_vt; s->tex1.vt = tex1_vt; s->tex2.vt = tex2_vt; s->f.obj = s->tex1.obj = s->tex2.obj = s;
    s->refs = 1; s->w = w; s->h = h; s->pf = *pf; s->caps = caps; s->addr = -1; s->stale = 1;
    s->bpp = pf->dwFlags & DDPF_ZBUFFER ? 16 : (int)pf->dwRGBBitCount;
    s->pitch = (w * s->bpp / 8 + 7) & ~7;
    if (s->bpp == 16 && caps & (DDSCAPS_PRIMARYSURFACE | DDSCAPS_BACKBUFFER) && w <= 1024) s->pitch = 2048;      /* as Glide's: games ask once and remember it */
    s->bits = calloc(1, s->pitch * h + 8); s->own = 1;
    return s;
}
M(ULONG) s_add(void *me) { SELF(surf_t, s); return ++s->refs; }
M(ULONG) s_rel(void *me) {
    SELF(surf_t, s); int n = --s->refs; surf_t *m, *q;
    if (n > 0) return n;
    if (n < 0) return 0;
    if (s->caps & DDSCAPS_PRIMARYSURFACE) for (m = s->next; m && m != s; m = q) { q = m->next; tex_gone(m); free(m->bits); free(m); }
    for (m = s->mip; m; m = q) { q = m->mip; tex_gone(m); if (m->refs <= 1) { free(m->bits); free(m); } }
    if (card.front == s) card.front = 0;
    if (card.target == s) card.target = 0;
    tex_gone(s); free(s->bits); free(s);
    return 0;
}
M(HRESULT) s_qi(void *me, const GUID *g, void **o) {
    SELF(surf_t, s);
    if (same_guid(g, &iu) || same_guid(g, &ids) || same_guid(g, &ids2) || same_guid(g, &ids3)) *o = &s->f;
    else if (same_guid(g, &it1)) *o = &s->tex1; else if (same_guid(g, &it2)) *o = &s->tex2;
    else if (dev_query(s, g, o)) return DD_OK;
    else { dlog("surface: unknown interface %08lx", g->Data1); *o = 0; return E_NOINTERFACE; }
    s->refs++; return DD_OK;
}
M(HRESULT) s_attach(void *me, void *a) { SELF(surf_t, s); surf_t *z = surf_of(a); if (!z) return DDERR_INVALIDPARAMS; z->refs++; if (z->caps & DDSCAPS_ZBUFFER) s->z = z; else if (s->caps & DDSCAPS_MIPMAP) s->mip = z; else { s->next = z; z->next = s; } return DD_OK; }
M(HRESULT) s_detach(void *me, DWORD f, void *a) { SELF(surf_t, s); surf_t *z = surf_of(a); (void)f; if (!z || z == s->z) { z = s->z; s->z = 0; if (z) s_rel(&z->f); } return DD_OK; }
M(HRESULT) s_attached(void *me, DDSCAPS *c, void **o) {
    SELF(surf_t, s); surf_t *r = 0;
    if (c->dwCaps & DDSCAPS_ZBUFFER) r = s->z; else if (c->dwCaps & (DDSCAPS_MIPMAP | DDSCAPS_TEXTURE)) r = s->mip; else if (c->dwCaps & (DDSCAPS_BACKBUFFER | DDSCAPS_FLIP | DDSCAPS_FRONTBUFFER)) r = s->next;
    if (!r) { *o = 0; return DDERR_NOTFOUND; }
    r->refs++; *o = &r->f; return DD_OK;
}
M(HRESULT) s_enum(void *me, void *ctx, HRESULT (__stdcall *cb)(void *, DDSURFACEDESC *, void *)) {
    SELF(surf_t, s); surf_t *l[3]; int i; l[0] = s->z; l[1] = s->mip; l[2] = s->next != s ? s->next : 0;
    for (i = 0; i < 3; i++) if (l[i]) { DDSURFACEDESC d; d.dwSize = sizeof d; describe(l[i], &d); l[i]->refs++; if (cb(&l[i]->f, &d, ctx) != DDENUMRET_OK) break; }
    return DD_OK;
}

static void clip_to(RECT *r, int w, int h) { if (r->left < 0) r->left = 0; if (r->top < 0) r->top = 0; if (r->right > w) r->right = w; if (r->bottom > h) r->bottom = h; }
/* A row at a time through 565 to the card, and in the surface's own format in memory. Colour-keyed pixels are left out. */
static HRESULT copy(surf_t *d, const RECT *dr, surf_t *s, const RECT *sr, int keyed) {
    int dw = dr->right - dr->left, dh = dr->bottom - dr->top, sw = sr->right - sr->left, sh = sr->bottom - sr->top, x, y, live = on_card(d), B = d->bpp / 8;
    int same = s->bpp == d->bpp && (s->bpp == 8 || s->pf.dwGBitMask == d->pf.dwGBitMask), whole;
    static u16 t[2048]; GrLfbInfo_t i; u8 *lock = 0;
    if (dw <= 0 || dh <= 0 || sw <= 0 || sh <= 0) return DD_OK;
    fetch(s); keyed = keyed && s->keyed;
    whole = !keyed && dr->left <= 0 && dr->top <= 0 && dr->right >= d->w && dr->bottom >= d->h;
    if (live && !whole && d->gpu) {                                  /* do not fetch 3D just to put a sprite on it: write to the card only */
        i.size = sizeof i; if (grLfbLock(1, buffer_of(d), LFB_565, 0, 0, &i)) lock = (u8 *)i.lfbPtr;
    } else if (whole) d->gpu = 0;
    for (y = 0; y < dh; y++) {
        int Y = dr->top + y; const u8 *p; u8 *q;
        if (Y < 0 || Y >= d->h) continue;
        p = s->bits + (sr->top + (sh == dh ? y : y * sh / dh)) * s->pitch; q = d->bits + Y * d->pitch;
        if (lock || !same) row565(t, s, p + sr->left * s->bpp / 8, sw > 2048 ? 2048 : sw);
        for (x = 0; x < dw; x++) {
            int X = dr->left + x, a = sw == dw ? x : x * sw / dw, k; DWORD v;
            if (X < 0 || X >= d->w) continue;
            k = sr->left + a; v = s->bpp == 8 ? p[k] : s->bpp == 16 ? ((const u16 *)p)[k] : s->bpp == 32 ? ((const u32 *)p)[k] & 0xffffff : 0;
            if (keyed && v == s->key) continue;
            if (lock) ((u16 *)(lock + Y * i.strideInBytes))[X] = t[a];
            else if (same) { if (B == 1) q[X] = p[k]; else if (B == 2) ((u16 *)q)[X] = ((const u16 *)p)[k]; else memcpy(q + X * B, p + k * B, B); }
            else if (B == 2) { u16 c = t[a]; ((u16 *)q)[X] = d->pf.dwGBitMask == 0x3e0 ? (u16)((c >> 1 & 0x7fe0) | (c & 0x1f)) : c; }
        }
    }
    if (lock) grLfbUnlock(1, buffer_of(d)); else if (live) send_rect(d, dr->left, dr->top, dr->right, dr->bottom);
    if (live) d3d_state_lost();
    tex_changed(d);
    return DD_OK;
}
static void fill(surf_t *d, const RECT *r, DWORD c) {
    int x, y;
    for (y = r->top; y < r->bottom; y++) { u8 *p = d->bits + y * d->pitch; for (x = r->left; x < r->right; x++) if (d->bpp == 8) p[x] = (u8)c; else if (d->bpp == 16) ((u16 *)p)[x] = (u16)c; else if (d->bpp == 32) ((u32 *)p)[x] = c; }
    tex_changed(d);
}
M(HRESULT) s_blt(void *me, RECT *dr, void *src, RECT *sr, DWORD f, DDBLTFX *fx) {
    SELF(surf_t, d); surf_t *s = surf_of(src); RECT D, S;
    if (dlog_all) dlog("blt %p <- %p flags %lx rect %ld %ld %ld %ld front %p card %d", d, s, f, dr ? dr->left : 0, dr ? dr->top : 0, dr ? dr->right : 0, dr ? dr->bottom : 0, card.front, on_card(d));
    if (dr) D = *dr; else { D.left = D.top = 0; D.right = d->w; D.bottom = d->h; }
    if (card.front == d && dr && card.win && !(D.left >= 0 && D.top >= 0 && D.right <= d->w && D.bottom <= d->h)) { POINT o; o.x = o.y = 0; ClientToScreen(card.win, &o); OffsetRect(&D, -o.x, -o.y); }
    if (f & DDBLT_DEPTHFILL) { if (card.open) card_clear(0, dr ? &D : 0, 0, 0, 1, (float)(fx->dwFillDepth & 0xffff) / 65535.0f); return DD_OK; }
    if (f & DDBLT_COLORFILL) {
        if (d->caps & DDSCAPS_ZBUFFER) { if (card.open) card_clear(0, dr ? &D : 0, 0, 0, 1, (float)(fx->dwFillColor & 0xffff) / 65535.0f); return DD_OK; }
        clip_to(&D, d->w, d->h);
        if (on_card(d)) {
            u16 c; u8 v[4]; int whole = D.left == 0 && D.top == 0 && D.right == d->w && D.bottom == d->h;
            memcpy(v, &fx->dwFillColor, 4); row565(&c, d, v, 1);
            if (whole) d->gpu = 0;
            card_clear(d, &D, 1, c, 0, 0);
        }
        fill(d, &D, fx->dwFillColor); return DD_OK;
    }
    if (!s) return DD_OK;
    if (sr) S = *sr; else { S.left = S.top = 0; S.right = s->w; S.bottom = s->h; }
    clip_to(&S, s->w, s->h);
    return copy(d, &D, s, &S, (f & DDBLT_KEYSRC) != 0);
}
M(HRESULT) s_bltfast(void *me, DWORD x, DWORD y, void *src, RECT *sr, DWORD f) {
    SELF(surf_t, d); surf_t *s = surf_of(src); RECT D, S;
    if (!s) return DDERR_INVALIDPARAMS;
    if (dlog_all) dlog("bltfast %p <- %p at %lu %lu flags %lx front %p card %d", d, s, x, y, f, card.front, on_card(d));
    if (sr) S = *sr; else { S.left = S.top = 0; S.right = s->w; S.bottom = s->h; }
    D.left = x; D.top = y; D.right = x + S.right - S.left; D.bottom = y + S.bottom - S.top;
    return copy(d, &D, s, &S, (f & DDBLTFAST_SRCCOLORKEY) != 0);
}
M(HRESULT) s_flip(void *me, void *over, DWORD f) {
    SELF(surf_t, s); surf_t *b = over ? surf_of(over) : s->next; u8 *t; int g;
    if (dlog_all) dlog("flip %p front %p card %d", s, card.front, on_card(s));
    if (!b) return DDERR_NOTFLIPPABLE;
    if (on_card(s)) {
        if (s->bpp == 8) send_rect(b, 0, 0, b->w, b->h);
        grBufferSwap(f & 8 ? 0 : 1);
    }
    t = s->bits; s->bits = b->bits; b->bits = t; g = s->gpu; s->gpu = b->gpu; b->gpu = g;
    return DD_OK;
}
M(HRESULT) s_lock(void *me, RECT *r, DDSURFACEDESC *d, DWORD f, HANDLE h) {
    SELF(surf_t, s); (void)h;
    if (dlog_all) dlog("lock %p flags %lx front %p card %d", s, f, card.front, on_card(s));
    if (s->gpu && on_card(s) && s->bpp == 16 && !(f & DDLOCK_READONLY)) {      /* a dashboard over 3D: the Glide driver sends only what the game writes */
        GrLfbInfo_t i; i.size = sizeof i;
        if (grLfbLock(1, buffer_of(s), LFB_565, 0, 0, &i)) { describe(s, d); d->dwFlags |= DDSD_LPSURFACE; d->lPitch = i.strideInBytes; d->lpSurface = (u8 *)i.lfbPtr + (r ? r->top * i.strideInBytes + r->left * 2 : 0); s->direct = 1; return DD_OK; }
    }
    fetch(s); describe(s, d); d->dwFlags |= DDSD_LPSURFACE;
    d->lpSurface = s->bits + (r ? r->top * s->pitch + r->left * s->bpp / 8 : 0);
    return DD_OK;
}
M(HRESULT) s_unlock(void *me, void *p) { SELF(surf_t, s); (void)p; if (s->direct) { s->direct = 0; grLfbUnlock(1, buffer_of(s)); d3d_state_lost(); return DD_OK; } if (on_card(s) && !(s->bpp == 8 && card.front != s)) { send_rect(s, 0, 0, s->w, s->h); d3d_state_lost(); } tex_changed(s); return DD_OK; }
M(HRESULT) s_getdc(void *me, HDC *o) {
    SELF(surf_t, s); struct { BITMAPINFOHEADER h; DWORD c[256]; } b; void *bits; HDC d; int y;
    if (dlog_all) dlog("getdc %p front %p", s, card.front);
    if (s->dc) return DDERR_DCALREADYCREATED;
    if (s->gpu && on_card(s) && s->bpp == 16) { u16 *q = (u16 *)s->bits; int n = s->pitch / 2 * s->h; while (n--) *q++ = UNTOUCHED; } else fetch(s);
    memset(&b, 0, sizeof b); b.h.biSize = sizeof b.h; b.h.biWidth = s->pitch * 8 / s->bpp; b.h.biHeight = -s->h; b.h.biPlanes = 1; b.h.biBitCount = (WORD)s->bpp;
    if (s->bpp == 16) { b.h.biCompression = BI_BITFIELDS; b.c[0] = s->pf.dwRBitMask; b.c[1] = s->pf.dwGBitMask; b.c[2] = s->pf.dwBBitMask; }
    if (s->bpp == 8) { pal_t *p = s->pal ? s->pal : card.front ? card.front->pal : 0; if (p) for (y = 0; y < 256; y++) b.c[y] = (DWORD)p->e[y].peRed << 16 | (DWORD)p->e[y].peGreen << 8 | p->e[y].peBlue; }
    d = CreateCompatibleDC(0); s->bmp = CreateDIBSection(d, (BITMAPINFO *)&b, DIB_RGB_COLORS, &bits, 0, 0);
    if (!s->bmp) { DeleteDC(d); return DDERR_GENERIC; }
    memcpy(bits, s->bits, s->pitch * s->h); s->old = SelectObject(d, s->bmp); s->dc = d; *o = d;
    return DD_OK;
}
M(HRESULT) s_reldc(void *me, HDC d) {
    SELF(surf_t, s); DIBSECTION b; (void)d;
    if (!s->dc) return DDERR_NODC;
    GdiFlush(); if (GetObjectA(s->bmp, sizeof b, &b)) memcpy(s->bits, b.dsBm.bmBits, s->pitch * s->h);
    SelectObject(s->dc, s->old); DeleteObject(s->bmp); DeleteDC(s->dc); s->dc = 0;
    if (s->gpu && on_card(s) && s->bpp == 16) {                      /* text over 3D: only what was written */
        DDSURFACEDESC e; int x, y; e.dwSize = sizeof e;
        if (s_lock(me, 0, &e, 0, 0) == DD_OK && s->direct) for (y = 0; y < s->h; y++) { const u16 *a = (u16 *)(s->bits + y * s->pitch); u16 *c = (u16 *)((u8 *)e.lpSurface + y * e.lPitch); for (x = 0; x < s->w; x++) if (a[x] != UNTOUCHED) c[x] = a[x]; }
    }
    return s_unlock(me, 0);
}
M(HRESULT) s_key(void *me, DWORD f, DDCOLORKEY *k) { SELF(surf_t, s); surf_t *m; if (f & DDCKEY_SRCBLT) for (m = s; m; m = m->mip) { m->keyed = k != 0; if (k) { m->ck = *k; m->key = k->dwColorSpaceLowValue; } tex_changed(m); } return DD_OK; }
M(HRESULT) s_getkey(void *me, DWORD f, DDCOLORKEY *k) { SELF(surf_t, s); (void)f; if (!s->keyed) return DDERR_NOCOLORKEY; *k = s->ck; return DD_OK; }
M(HRESULT) s_setpal(void *me, void *p) { SELF(surf_t, s); pal_t *q = p ? (pal_t *)((face_t *)p)->obj : 0; if (q) q->refs++; if (s->pal) pal_rel(&s->pal->f); s->pal = q; tex_changed(s); if (s == card.front && s->bpp == 8) send_rect(s, 0, 0, s->w, s->h); return DD_OK; }
M(HRESULT) s_getpal(void *me, void **p) { SELF(surf_t, s); if (!s->pal) { *p = 0; return DDERR_NOPALETTEATTACHED; } s->pal->refs++; *p = &s->pal->f; return DD_OK; }
M(HRESULT) s_setclip(void *me, void *c) { SELF(surf_t, s); if (c) clip_add(c); s->clip = c; return DD_OK; }
M(HRESULT) s_getclip(void *me, void **c) { SELF(surf_t, s); *c = s->clip; if (!s->clip) return DDERR_NOCLIPPERATTACHED; clip_add(*c); return DD_OK; }
M(HRESULT) s_caps(void *me, DDSCAPS *c) { SELF(surf_t, s); c->dwCaps = s->caps; return DD_OK; }
M(HRESULT) s_pf(void *me, DDPIXELFORMAT *p) { SELF(surf_t, s); *p = s->pf; return DD_OK; }
M(HRESULT) s_desc(void *me, DDSURFACEDESC *d) { SELF(surf_t, s); describe(s, d); return DD_OK; }
M(HRESULT) ok1(void *me) { (void)me; return DD_OK; }
M(HRESULT) ok2(void *me, DWORD a) { (void)me; (void)a; return DD_OK; }
M(HRESULT) bad2(void *me, void *a) { (void)me; (void)a; return DDERR_UNSUPPORTED; }
M(HRESULT) bad3(void *me, void *a, void *b) { (void)me; (void)a; (void)b; return DDERR_UNSUPPORTED; }
M(HRESULT) bad4(void *me, void *a, void *b, void *c) { (void)me; (void)a; (void)b; (void)c; return DDERR_UNSUPPORTED; }
M(HRESULT) bad6(void *me, void *a, void *b, void *c, void *d, void *e) { (void)me; (void)a; (void)b; (void)c; (void)d; (void)e; return DDERR_UNSUPPORTED; }
static face_t *the_dd;
M(HRESULT) s_dd(void *me, void **o) { (void)me; *o = the_dd; return DD_OK; }
void *surf_vt[] = { s_qi, s_add, s_rel, s_attach, bad2, s_blt, bad4, s_bltfast, s_detach, s_enum, bad4, s_flip, s_attached, ok2, s_caps, s_getclip, s_getkey, s_getdc, ok2, bad3, s_getpal, s_pf, s_desc, bad3, ok1, s_lock, s_reldc, ok1,
    s_setclip, s_key, bad3, s_setpal, s_unlock, bad6, ok2, bad3, s_dd, ok2, ok2, bad3 };

/* ------------------------------------------------------------------ textures as objects */
int tex_handle(surf_t *s);
M(HRESULT) t_handle(void *me, void *dev, DWORD *h) { SELF(surf_t, s); (void)dev; *h = tex_handle(s); return D3D_OK; }
M(HRESULT) t_load(void *me, void *from) {
    SELF(surf_t, d); surf_t *s = surf_of(from);
    d->caps &= ~DDSCAPS_ALLOCONLOAD;
    if (s && s->pal) { if (!d->pal) { d->pal = s->pal; s->pal->refs++; } else if (d->pal != s->pal) { memcpy(d->pal->e, s->pal->e, sizeof d->pal->e); d->pal->stamp = ++pal_stamp; } }     /* the colours come along with the picture */
    for (; d && s; d = d->mip, s = s->mip) {
        if (d->bpp == s->bpp && d->w == s->w && d->h == s->h) memcpy(d->bits, s->bits, s->pitch * s->h);
        else { RECT a, b; a.left = a.top = b.left = b.top = 0; a.right = d->w; a.bottom = d->h; b.right = s->w; b.bottom = s->h; copy(d, &a, s, &b, 0); }
        if (s->keyed) { d->keyed = 1; d->key = s->key; d->ck = s->ck; }
        tex_changed(d);
    }
    return D3D_OK;
}
void *tex1_vt[] = { s_qi, s_add, s_rel, ok3, t_handle, ok3, t_load, ok1 };
void *tex2_vt[] = { s_qi, s_add, s_rel, t_handle, ok3, t_load };

/* ------------------------------------------------------------------ DirectDraw */
static struct { face_t v1, v2, d1, d2; int refs; } dd;
M(ULONG) d_add(void *me) { (void)me; return ++dd.refs; }
M(ULONG) d_rel(void *me) { (void)me; if (dd.refs > 0 && !--dd.refs) card_close(); return dd.refs; }
HRESULT __stdcall d_qi(void *me, const GUID *g, void **o) {
    (void)me;
    if (same_guid(g, &iu) || same_guid(g, &idd)) *o = &dd.v1; else if (same_guid(g, &idd2)) *o = &dd.v2;
    else if (same_guid(g, &i3d1)) *o = &dd.d1; else if (same_guid(g, &i3d2)) *o = &dd.d2;
    else { dlog("ddraw: unknown interface %08lx", g->Data1); *o = 0; return E_NOINTERFACE; }
    dd.refs++; return DD_OK;
}
ULONG __stdcall d_add_(void *me) { return d_add(me); } ULONG __stdcall d_rel_(void *me) { return d_rel(me); }
M(HRESULT) d_clipper(void *me, DWORD f, void **o, void *x) { clip_t *c = calloc(1, sizeof *c); (void)me; (void)f; (void)x; c->f.vt = clip_vt; c->f.obj = c; c->refs = 1; *o = &c->f; return DD_OK; }
M(HRESULT) d_palette(void *me, DWORD f, PALETTEENTRY *e, void **o, void *x) { pal_t *p = calloc(1, sizeof *p); (void)me; (void)x; p->f.vt = pal_vt; p->f.obj = p; p->refs = 1; if (e) memcpy(p->e, e, f & DDPCAPS_4BIT ? 64 : 1024); p->stamp = ++pal_stamp; *o = &p->f; return DD_OK; }
M(HRESULT) d_surface(void *me, DDSURFACEDESC *d, void **o, void *x) {
    DWORD caps = d->ddsCaps.dwCaps; DDPIXELFORMAT pf; surf_t *s, *b; int w = d->dwWidth, h = d->dwHeight, n; (void)me; (void)x;
    if (caps & DDSCAPS_PRIMARYSURFACE) {
        if (!mode_w) { mode_w = 640; mode_h = 480; }
        w = mode_w; h = mode_h; rgb_format(&pf, mode_bpp);
        s = surf_new(w, h, &pf, caps | DDSCAPS_FRONTBUFFER | DDSCAPS_VISIBLE | DDSCAPS_VIDEOMEMORY | DDSCAPS_LOCALVIDMEM);
        n = d->dwFlags & DDSD_BACKBUFFERCOUNT ? (int)d->dwBackBufferCount : 0;
        if (n) { b = surf_new(w, h, &pf, (caps & ~(DDSCAPS_PRIMARYSURFACE | DDSCAPS_FRONTBUFFER)) | DDSCAPS_BACKBUFFER | DDSCAPS_VIDEOMEMORY | DDSCAPS_LOCALVIDMEM); s->next = b; b->next = s; }     /* three buffers work as two */
        card.front = s; card_open(w, h);
    } else {
        if (d->dwFlags & DDSD_PIXELFORMAT) pf = d->ddpfPixelFormat; else rgb_format(&pf, mode_bpp);
        if (caps & DDSCAPS_ZBUFFER) { memset(&pf, 0, sizeof pf); pf.dwSize = sizeof pf; pf.dwFlags = DDPF_ZBUFFER; pf.dwZBufferBitDepth = 16; }
        if (!w || !h || w > 2048 || h > 2048) return DDERR_INVALIDPARAMS;
        if (caps & DDSCAPS_TEXTURE && (w > 1024 || h > 1024)) return DDERR_INVALIDPARAMS;
        if (!(caps & (DDSCAPS_SYSTEMMEMORY | DDSCAPS_VIDEOMEMORY))) caps |= DDSCAPS_VIDEOMEMORY | DDSCAPS_LOCALVIDMEM;
        s = surf_new(w, h, &pf, caps);
        if (caps & DDSCAPS_MIPMAP && caps & DDSCAPS_COMPLEX) {
            surf_t *m = s; n = d->dwFlags & DDSD_MIPMAPCOUNT ? (int)d->dwMipMapCount : 32;
            while (--n > 0 && (w > 1 || h > 1)) { if (w > 1) w >>= 1; if (h > 1) h >>= 1; m->mip = surf_new(w, h, &pf, caps); m = m->mip; }
        }
    }
    dlog("surface %dx%d %d bits caps %08lx, masks %lx %lx %lx a %lx", s->w, s->h, s->bpp, caps, pf.dwRBitMask, pf.dwGBitMask, pf.dwBBitMask, pf.dwRGBAlphaBitMask);
    *o = &s->f; return DD_OK;
}
M(HRESULT) d_dup(void *me, void *a, void **b) { (void)me; (void)a; *b = 0; return DDERR_CANTDUPLICATE; }
static const short modes[][2] = { { 320, 200 }, { 320, 240 }, { 512, 384 }, { 640, 400 }, { 640, 480 }, { 800, 600 }, { 1024, 768 } };
static void mode_desc(DDSURFACEDESC *d, int w, int h, int bpp) { DWORD n = d->dwSize; memset(d, 0, sizeof *d); d->dwSize = n; d->dwFlags = DDSD_WIDTH | DDSD_HEIGHT | DDSD_PITCH | DDSD_PIXELFORMAT | DDSD_REFRESHRATE; d->dwWidth = w; d->dwHeight = h; d->lPitch = w * bpp / 8; d->dwRefreshRate = 60; rgb_format(&d->ddpfPixelFormat, bpp); }
M(HRESULT) d_modes(void *me, DWORD f, DDSURFACEDESC *want, void *ctx, HRESULT (__stdcall *cb)(DDSURFACEDESC *, void *)) {
    int i, b; (void)me; (void)f; (void)want;
    for (b = 8; b <= 16; b += 8) for (i = 0; i < (int)(sizeof modes / sizeof *modes); i++) { DDSURFACEDESC d; d.dwSize = sizeof d; mode_desc(&d, modes[i][0], modes[i][1], b); if (cb(&d, ctx) != DDENUMRET_OK) return DD_OK; }
    return DD_OK;
}
M(HRESULT) d_enumsurf(void *me, DWORD a, void *b, void *c, void *d) { (void)me; (void)a; (void)b; (void)c; (void)d; return DD_OK; }
static void caps_of(DDCAPS *c) {
    DWORD n = c->dwSize; if (n < 0x100 || n > sizeof *c) n = 0x13c;
    memset(c, 0, n); c->dwSize = n;
    c->dwCaps = DDCAPS_3D | DDCAPS_BLT | DDCAPS_BLTSTRETCH | DDCAPS_COLORKEY | DDCAPS_BLTCOLORFILL | DDCAPS_BLTDEPTHFILL | DDCAPS_PALETTE | DDCAPS_CANBLTSYSMEM | DDCAPS_GDI;
    c->dwCaps2 = DDCAPS2_NOPAGELOCKREQUIRED | DDCAPS2_WIDESURFACES; c->dwCKeyCaps = DDCKEYCAPS_SRCBLT;
    c->dwPalCaps = DDPCAPS_8BIT | DDPCAPS_ALLOW256 | DDPCAPS_PRIMARYSURFACE; c->dwZBufferBitDepths = DDBD_16;
    c->dwVidMemTotal = 8 << 20; c->dwVidMemFree = 7 << 20; c->dwSVBCaps = c->dwCaps; c->dwSVBCKeyCaps = c->dwCKeyCaps; c->dwMaxVisibleOverlays = 0;
    c->ddsCaps.dwCaps = DDSCAPS_3DDEVICE | DDSCAPS_ALPHA | DDSCAPS_BACKBUFFER | DDSCAPS_COMPLEX | DDSCAPS_FLIP | DDSCAPS_FRONTBUFFER | DDSCAPS_MIPMAP | DDSCAPS_OFFSCREENPLAIN | DDSCAPS_PALETTE | DDSCAPS_PRIMARYSURFACE | DDSCAPS_SYSTEMMEMORY | DDSCAPS_TEXTURE | DDSCAPS_VIDEOMEMORY | DDSCAPS_ZBUFFER | DDSCAPS_LOCALVIDMEM;
    c->dwRops[6] = 0x1000;                                       /* SRCCOPY */
}
M(HRESULT) d_caps(void *me, DDCAPS *a, DDCAPS *b) { (void)me; if (a) caps_of(a); if (b) caps_of(b); return DD_OK; }
M(HRESULT) d_mode(void *me, DDSURFACEDESC *d) { (void)me; mode_desc(d, mode_w ? mode_w : 640, mode_w ? mode_h : 480, mode_bpp); return DD_OK; }
M(HRESULT) d_fourcc(void *me, DWORD *n, DWORD *c) { (void)me; (void)c; if (n) *n = 0; return DD_OK; }
M(HRESULT) d_gdi(void *me, void **o) { (void)me; if (!card.front) { *o = 0; return DDERR_NOTFOUND; } card.front->refs++; *o = &card.front->f; return DD_OK; }
M(HRESULT) d_freq(void *me, DWORD *f) { (void)me; *f = 60; return DD_OK; }
M(HRESULT) d_line(void *me, DWORD *l) { (void)me; *l = GetTickCount() % 17 * 31; return DD_OK; }
M(HRESULT) d_vb(void *me, BOOL *b) { (void)me; *b = GetTickCount() % 17 == 0; return DD_OK; }
M(HRESULT) d_init(void *me, void *g) { (void)me; (void)g; return DDERR_ALREADYINITIALIZED; }
M(HRESULT) d_restore(void *me) { (void)me; card_close(); return DD_OK; }
M(HRESULT) d_coop(void *me, HWND w, DWORD f) { (void)me; if (w) card.win = w; dlog("cooperative level %lx", f); return DD_OK; }
static HRESULT set_mode(int w, int h, int bpp) {
    dlog("mode %dx%dx%d", w, h, bpp);
    if (bpp != 8 && bpp != 16) return DDERR_UNSUPPORTEDMODE;
    if (res_of(w, h) < 0) return DDERR_INVALIDMODE;
    mode_w = w; mode_h = h; mode_bpp = bpp;
    if (card.win) SetWindowPos(card.win, HWND_TOP, 0, 0, w, h, SWP_SHOWWINDOW);
    return card_open(w, h) ? DD_OK : DDERR_GENERIC;
}
M(HRESULT) d1_mode(void *me, DWORD w, DWORD h, DWORD b) { (void)me; return set_mode(w, h, b); }
M(HRESULT) d2_mode(void *me, DWORD w, DWORD h, DWORD b, DWORD r, DWORD f) { (void)me; (void)r; (void)f; return set_mode(w, h, b); }
M(HRESULT) d_wait(void *me, DWORD f, HANDLE h) { (void)me; (void)f; (void)h; return DD_OK; }
M(HRESULT) d_mem(void *me, DDSCAPS *c, DWORD *t, DWORD *f) { (void)me; (void)c; if (t) *t = 8 << 20; if (f) *f = 7 << 20; return DD_OK; }
void *dd1_vt[] = { d_qi, d_add, d_rel, ok1, d_clipper, d_palette, d_surface, d_dup, d_modes, d_enumsurf, ok1, d_caps, d_mode, d_fourcc, d_gdi, d_freq, d_line, d_vb, d_init, d_restore, d_coop, d1_mode, d_wait };
void *dd2_vt[] = { d_qi, d_add, d_rel, ok1, d_clipper, d_palette, d_surface, d_dup, d_modes, d_enumsurf, ok1, d_caps, d_mode, d_fourcc, d_gdi, d_freq, d_line, d_vb, d_init, d_restore, d_coop, d2_mode, d_wait, d_mem };

/* ------------------------------------------------------------------ what the DLL exports */
HRESULT WINAPI DirectDrawCreate(GUID *g, LPDIRECTDRAW *o, IUnknown *x) {
    (void)g; (void)x;
    if (!find_card()) return DDERR_NODIRECTDRAWHW;
    dd.v1.vt = dd1_vt; dd.v2.vt = dd2_vt; dd.d1.vt = d3d1_vt; dd.d2.vt = d3d2_vt; dd.v1.obj = dd.v2.obj = dd.d1.obj = dd.d2.obj = &dd;
    the_dd = &dd.v1; dd.refs++; *o = (LPDIRECTDRAW)&dd.v1; return DD_OK;
}
HRESULT WINAPI DirectDrawCreateClipper(DWORD f, LPDIRECTDRAWCLIPPER *o, IUnknown *x) { return d_clipper(0, f, (void **)o, x); }
HRESULT WINAPI DirectDrawEnumerateA(LPDDENUMCALLBACKA cb, LPVOID ctx) { if (find_card()) cb(0, "Glide ISA", "display", ctx); return DD_OK; }
HRESULT WINAPI DirectDrawEnumerateW(LPDDENUMCALLBACKW cb, LPVOID ctx) { if (find_card()) cb(0, L"Glide ISA", L"display", ctx); return DD_OK; }
