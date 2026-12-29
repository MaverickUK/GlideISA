/* Shared by ddraw.c (surfaces, 2D) and d3d.c (Direct3D) */
#ifndef DX_H
#define DX_H
#define WIN32_LEAN_AND_MEAN
#define DIRECTDRAW_VERSION 0x0500
#define DIRECT3D_VERSION 0x0500
#include <windows.h>
#include <ddraw.h>
#include <directx/d3d.h>
#include "glide2x.h"

/* COM by hand. What the game holds points to one of these: a table of functions and the object they belong to. */
typedef struct { void **vt; void *obj; } face_t;
#define M(ret) static ret __stdcall
#define SELF(type, name) type *name = (type *)((face_t *)me)->obj

typedef struct surf {
    face_t f, tex1, tex2;                /* IDirectDrawSurface to 3, IDirect3DTexture, IDirect3DTexture2 */
    int refs, w, h, bpp, pitch;
    DWORD caps; DDPIXELFORMAT pf;
    u8 *bits; int own;                   /* in the PC's memory, always */
    struct surf *next, *mip, *z;         /* flip chain, smaller level, depth buffer */
    struct pal *pal; IDirectDrawClipper *clip;
    int keyed; DWORD key; DDCOLORKEY ck;
    int direct;                          /* locked straight in the Glide driver */
    int gpu;                             /* the card has drawn on it since bits was last right */
    HDC dc; HBITMAP bmp, old;
    /* as a texture */
    int handle, addr, bytes, stale, ready, alpha; float ss, ts; GrTexInfo info; u32 used;
} surf_t;
typedef struct pal { face_t f; int refs; PALETTEENTRY e[256]; u32 stamp; } pal_t;

typedef struct { int open, w, h, bpp; HWND win; surf_t *front; surf_t *target; surf_t *stand; int mirror, fresh; } card_t;
extern card_t card;

extern void *d3d1_vt[], *d3d2_vt[];
surf_t *surf_of(void *iface);
int  on_card(const surf_t *s);
void settle(void);                       /* what was written to a hidden picture goes to the card now */
void stand_in(surf_t *s);                /* s is what the game draws 3D into from now on */
int  dev_create(surf_t *target, int version, void **out);
int  dev_query(surf_t *target, const GUID *g, void **out);
void tex_changed(surf_t *s);
void tex_gone(surf_t *s);
void d3d_reset(void);                    /* the card was opened: nothing is in its texture memory */
void d3d_state_lost(void);               /* 2D drawing changed the card's settings */
void card_clear(surf_t *s, const RECT *r, int colour, u32 rgb565, int depth, float z);
u32  to_rgb(DWORD c565);
void dlog(const char *fmt, ...);
int  same_guid(const GUID *a, const GUID *b);

#define GI(r, n, a) extern r __declspec(dllimport) __stdcall n a;
GI(void, grGlideInit, (void)) GI(void, grGlideShutdown, (void)) GI(FxBool, grSstQueryHardware, (GrHwConfiguration *)) GI(void, grSstSelect, (int))
GI(FxBool, grSstWinOpen, (u32, u32, u32, int, int, int, int)) GI(void, grSstWinClose, (void)) GI(void, grBufferClear, (u32, u8, u16)) GI(void, grBufferSwap, (int))
GI(void, grDrawTriangle, (const GrVertex *, const GrVertex *, const GrVertex *)) GI(void, grDrawPolygonVertexList, (int, const GrVertex *)) GI(void, grDrawLine, (const GrVertex *, const GrVertex *)) GI(void, grDrawPoint, (const GrVertex *))
GI(void, grColorCombine, (int, int, int, int, FxBool)) GI(void, grAlphaCombine, (int, int, int, int, FxBool)) GI(void, grConstantColorValue, (u32))
GI(void, grAlphaBlendFunction, (int, int, int, int)) GI(void, grAlphaTestFunction, (int)) GI(void, grAlphaTestReferenceValue, (u8))
GI(void, grDepthBufferMode, (int)) GI(void, grDepthBufferFunction, (int)) GI(void, grDepthMask, (FxBool)) GI(void, grDepthBiasLevel, (s16)) GI(void, grColorMask, (FxBool, FxBool)) GI(void, grCullMode, (int))
GI(void, grClipWindow, (u32, u32, u32, u32)) GI(void, grTexCombine, (int, int, int, int, int, FxBool, FxBool)) GI(void, grHints, (int, u32)) GI(void, grRenderBuffer, (int))
GI(u32, grTexTextureMemRequired, (u32, GrTexInfo *)) GI(u32, grTexMaxAddress, (int)) GI(void, grTexSource, (int, u32, u32, GrTexInfo *)) GI(void, grTexDownloadMipMapLevel, (int, u32, int, int, int, int, u32, void *))
GI(void, grTexFilterMode, (int, int, int)) GI(void, grTexClampMode, (int, int, int)) GI(void, grTexMipMapMode, (int, int, FxBool)) GI(void, grFogMode, (int)) GI(void, grFogColorValue, (u32)) GI(void, grFogTable, (const u8 *))
GI(FxBool, grLfbLock, (u32, int, int, int, FxBool, GrLfbInfo_t *)) GI(FxBool, grLfbUnlock, (u32, int)) GI(FxBool, grLfbReadRegion, (int, u32, u32, u32, u32, u32, void *)) GI(FxBool, grLfbWriteRegion, (int, u32, u32, int, u32, u32, int, void *))
GI(void, grGammaCorrectionValue, (float))
#endif
