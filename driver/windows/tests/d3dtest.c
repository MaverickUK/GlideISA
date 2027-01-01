/* d3dtest SCENE [OUT.RAW]: draws one picture with Direct3D 5, for comparing our ddraw.dll with another Direct3D. */
#define DIRECTDRAW_VERSION 0x0500
#define DIRECT3D_VERSION 0x0500
#include <windows.h>
#include <ddraw.h>
#include <d3d.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static const GUID iid_d3d2 = { 0x6AAE1EC1, 0x662A, 0x11D0, { 0x88, 0x9D, 0, 0xAA, 0, 0xBB, 0xB7, 0x6A } }, iid_tex2 = { 0x93281502, 0x8CF8, 0x11D0, { 0x89, 0xAB, 0, 0xA0, 0xC9, 5, 0x41, 0x29 } },
                  clsid_hal = { 0x84E63DE0, 0x46AA, 0x11CF, { 0x81, 0x6F, 0, 0, 0xC0, 0x20, 0x15, 0x6E } }, iid_dev1 = { 0x64108800, 0x957D, 0x11D0, { 0x89, 0xAB, 0, 0xA0, 0xC9, 5, 0x41, 0x29 } };
static IDirectDraw *dd; static IDirectDrawSurface *front, *back, *zbuf; static IDirect3D2 *d3; static IDirect3DDevice2 *dev; static IDirect3DViewport2 *view;
#define C(x) do { HRESULT h = (x); if (FAILED(h)) { printf("line %d: %08lx\n", __LINE__, h); exit(1); } } while (0)
#define RS(k, v) dev->lpVtbl->SetRenderState(dev, k, v)
typedef struct { float x, y, z, nx, ny, nz, tu, tv; } vert_t;     /* the compiler's header gets this one wrong */
static DWORD F(float f) { return *(DWORD *)&f; }

/* what: 0 565 pattern, 1 1555 with holes, 2 4444 with an alpha ramp, 3 8 bits with a palette, 4 565 with a colour key, 5 565 with mipmaps of different colours */
static DWORD texture(int what, int w, int h, IDirectDrawSurface **keep) {
    static const DWORD m[4][4] = { { 0xf800, 0x7e0, 0x1f, 0 }, { 0x7c00, 0x3e0, 0x1f, 0x8000 }, { 0xf00, 0xf0, 0xf, 0xf000 }, { 0, 0, 0, 0 } };
    DDSURFACEDESC d; IDirectDrawSurface *s, *l; IDirect3DTexture2 *t; DWORD hd; int f = what > 3 ? 0 : what, x, y, lev = 0, conv = 0; DDSCAPS mc;
    memset(&d, 0, sizeof d); d.dwSize = sizeof d; d.dwFlags = DDSD_CAPS | DDSD_WIDTH | DDSD_HEIGHT | DDSD_PIXELFORMAT; d.dwWidth = w; d.dwHeight = h; d.ddsCaps.dwCaps = DDSCAPS_TEXTURE | DDSCAPS_VIDEOMEMORY;
    if (what == 5) { d.dwFlags |= DDSD_MIPMAPCOUNT; d.dwMipMapCount = 7; d.ddsCaps.dwCaps |= DDSCAPS_MIPMAP | DDSCAPS_COMPLEX; }
    d.ddpfPixelFormat.dwSize = sizeof(DDPIXELFORMAT); d.ddpfPixelFormat.dwFlags = DDPF_RGB | (f == 3 ? DDPF_PALETTEINDEXED8 : f ? DDPF_ALPHAPIXELS : 0); d.ddpfPixelFormat.dwRGBBitCount = f == 3 ? 8 : 16;
    d.ddpfPixelFormat.dwRBitMask = m[f][0]; d.ddpfPixelFormat.dwGBitMask = m[f][1]; d.ddpfPixelFormat.dwBBitMask = m[f][2]; d.ddpfPixelFormat.dwRGBAlphaBitMask = m[f][3];
    if (f == 3 && FAILED(dd->lpVtbl->CreateSurface(dd, &d, &s, 0))) { conv = 1; f = 0; d.ddpfPixelFormat.dwFlags = DDPF_RGB; d.ddpfPixelFormat.dwRGBBitCount = 16; d.ddpfPixelFormat.dwRBitMask = 0xf800; d.ddpfPixelFormat.dwGBitMask = 0x7e0; d.ddpfPixelFormat.dwBBitMask = 0x1f; }     /* no such textures there: the same colours in 16 bits */
    if (f != 3) C(dd->lpVtbl->CreateSurface(dd, &d, &s, 0));
    if (f == 3) { PALETTEENTRY e[256]; IDirectDrawPalette *p; for (x = 0; x < 256; x++) { e[x].peRed = (BYTE)x; e[x].peGreen = (BYTE)(255 - x); e[x].peBlue = (BYTE)(x * 7); e[x].peFlags = 0; } C(dd->lpVtbl->CreatePalette(dd, DDPCAPS_8BIT | DDPCAPS_ALLOW256, e, &p, 0)); C(s->lpVtbl->SetPalette(s, p)); }
    for (l = s;;) {
        memset(&d, 0, sizeof d); d.dwSize = sizeof d; C(l->lpVtbl->Lock(l, 0, &d, DDLOCK_WAIT, 0));
        for (y = 0; y < h; y++) for (x = 0; x < w; x++) {
            unsigned short *q = (unsigned short *)((BYTE *)d.lpSurface + y * d.lPitch) + x; int on = (x * 8 / w ^ y * 8 / h) & 1, r = x * 31 / (w > 1 ? w - 1 : 1), g = y * 31 / (h > 1 ? h - 1 : 1), b = on ? 31 : 0;
            if (f == 3) ((BYTE *)d.lpSurface)[y * d.lPitch + x] = (BYTE)(x * 256 / w ^ (y & 15));
            else if (conv) { int k = x * 256 / w ^ (y & 15); *q = (unsigned short)((k & 0xf8) << 8 | (255 - k & 0xfc) << 3 | (k * 7 & 255) >> 3); }
            else if (what == 5) *q = (unsigned short)(lev % 3 == 0 ? 0xf800 >> (on * 2) : lev % 3 == 1 ? 0x7e0 >> on : 0x1f >> on);
            else if (f == 0) *q = (unsigned short)(what == 4 && on ? 0 : r << 11 | g << 6 | b | 0x20);
            else if (f == 1) *q = (unsigned short)(r << 10 | g << 5 | b | (on ? 0x8000 : 0));
            else *q = (unsigned short)((x * 15 / (w - 1)) << 12 | (r >> 1) << 8 | (g >> 1) << 4 | b >> 1);
        }
        l->lpVtbl->Unlock(l, 0);
        if (what != 5) break;
        mc.dwCaps = DDSCAPS_TEXTURE | DDSCAPS_MIPMAP; lev++; w = w > 1 ? w / 2 : 1; h = h > 1 ? h / 2 : 1;
        if (FAILED(l->lpVtbl->GetAttachedSurface(l, &mc, &l))) break;
    }
    if (what == 4) { DDCOLORKEY k; k.dwColorSpaceLowValue = k.dwColorSpaceHighValue = 0; C(s->lpVtbl->SetColorKey(s, DDCKEY_SRCBLT, &k)); }
    C(s->lpVtbl->QueryInterface(s, (REFIID)&iid_tex2, (void **)&t)); C(t->lpVtbl->GetHandle(t, dev, &hd)); if (keep) *keep = s; return hd;
}
static void tlv(D3DTLVERTEX *v, float x, float y, float z, float w, DWORD c, DWORD s, float u, float t) { v->sx = x; v->sy = y; v->sz = z; v->rhw = w; v->color = c; v->specular = s; v->tu = u; v->tv = t; }
static void quad(float x, float y, float w, float h, float z, DWORD c0, DWORD c1, DWORD s0, DWORD s1, float u) {
    D3DTLVERTEX v[4]; tlv(v, x, y, z, 1, c0, s0, 0, 0); tlv(v + 1, x + w, y, z, 1, c1, s1, u, 0); tlv(v + 2, x, y + h, z, 1, c0, s0, 0, u); tlv(v + 3, x + w, y + h, z, 1, c1, s1, u, u);
    C(dev->lpVtbl->DrawPrimitive(dev, D3DPT_TRIANGLESTRIP, D3DVT_TLVERTEX, v, 4, D3DDP_DONOTCLIP | D3DDP_DONOTUPDATEEXTENTS));
}
static void put(BYTE *base, int *at, const void *p, int n) { memcpy(base + *at, p, n); *at += n; }

static void scene(int n) {
    DWORD t[6]; int i, j; IDirectDrawSurface *keyed;
    for (i = 0; i < 6; i++) t[i] = texture(i, 64, i == 1 ? 32 : 64, i == 4 ? &keyed : 0);
    RS(D3DRENDERSTATE_ZENABLE, 0); RS(D3DRENDERSTATE_CULLMODE, 1); RS(D3DRENDERSTATE_SPECULARENABLE, 0); RS(D3DRENDERSTATE_TEXTUREMAG, 1); RS(D3DRENDERSTATE_TEXTUREMIN, 1); RS(D3DRENDERSTATE_TEXTUREPERSPECTIVE, 1); RS(D3DRENDERSTATE_DITHERENABLE, 0);
    quad(0, 0, 640, 480, 0.5f, 0xff203060, 0xff806040, 0, 0, 1);
    switch (n) {
    case 0:                                                       /* texture blending modes by texture format */
        RS(D3DRENDERSTATE_ALPHABLENDENABLE, 1); RS(D3DRENDERSTATE_SRCBLEND, 5); RS(D3DRENDERSTATE_DESTBLEND, 6);
        for (j = 0; j < 4; j++) for (i = 0; i < 6; i++) { static const int m[6] = { 1, 2, 3, 4, 7, 8 }; RS(D3DRENDERSTATE_TEXTUREHANDLE, t[j]); RS(D3DRENDERSTATE_TEXTUREMAPBLEND, m[i]); quad(10 + i * 105, 10 + j * 118, 96, 96, 0.5f, 0xff80c0ff, 0x60ff8040, 0, 0, 1); }
        break;
    case 1:                                                       /* blend factors */
        RS(D3DRENDERSTATE_ALPHABLENDENABLE, 1);
        for (i = 0; i < 24; i++) { static const char sf[] = { 2, 5, 6, 9, 10, 1 }, df[] = { 1, 2, 5, 6 }; RS(D3DRENDERSTATE_TEXTUREHANDLE, i % 2 ? t[0] : 0); RS(D3DRENDERSTATE_SRCBLEND, sf[i % 6]); RS(D3DRENDERSTATE_DESTBLEND, df[i / 6]); quad(10 + i % 6 * 105, 10 + i / 6 * 118, 96, 96, 0.5f, 0x20c08040, 0xe04080c0, 0, 0, 1); }
        break;
    case 2:                                                       /* depth: every comparison, against a wall at 0.5 */
        RS(D3DRENDERSTATE_TEXTUREHANDLE, t[0]); quad(600, 440, 32, 32, 0.5f, ~0, ~0, 0, 0, 1); RS(D3DRENDERSTATE_TEXTUREHANDLE, 0); RS(D3DRENDERSTATE_ZENABLE, 1);
        for (i = 0; i < 8; i++) {
            float x = 10 + i % 4 * 158, y = 20 + i / 4 * 230; D3DTLVERTEX v[3];
            RS(D3DRENDERSTATE_ZFUNC, 8); RS(D3DRENDERSTATE_ZWRITEENABLE, 1); quad(x, y, 140, 100, 0.5f, 0xff408040, 0xff408040, 0, 0, 1);
            RS(D3DRENDERSTATE_ZFUNC, i + 1); RS(D3DRENDERSTATE_ZWRITEENABLE, i & 1);
            tlv(v, x, y, 0.2f, 1, 0xffff0000, 0, 0, 0); tlv(v + 1, x + 140, y + 50, 0.8f, 1, 0xff0000ff, 0, 0, 0); tlv(v + 2, x, y + 100, 0.2f, 1, 0xffffff00, 0, 0, 0); C(dev->lpVtbl->DrawPrimitive(dev, D3DPT_TRIANGLELIST, D3DVT_TLVERTEX, v, 3, 0));
            quad(x + 60, y, 20, 200, 0.5f, 0xffffffff, 0xffffffff, 0, 0, 1);
        }
        break;
    case 3:                                                       /* fog, by vertex, alone and with blending */
        RS(D3DRENDERSTATE_FOGENABLE, 1); RS(D3DRENDERSTATE_FOGCOLOR, 0xff8000);
        for (i = 0; i < 4; i++) { RS(D3DRENDERSTATE_TEXTUREHANDLE, i & 1 ? t[0] : 0); RS(D3DRENDERSTATE_ALPHABLENDENABLE, i >> 1); RS(D3DRENDERSTATE_SRCBLEND, 5); RS(D3DRENDERSTATE_DESTBLEND, 6); quad(20 + i % 2 * 300, 20 + i / 2 * 220, 280, 200, 0.5f, 0x80a0c0ff, 0x80a0c0ff, 0xff000000, 0, 2); }
        break;
    case 4:                                                       /* filters, wrap and clamp, mipmaps with a sloping floor */
        for (i = 0; i < 4; i++) { RS(D3DRENDERSTATE_TEXTUREHANDLE, t[0]); RS(D3DRENDERSTATE_TEXTUREMAG, 1 + (i & 1)); RS(D3DRENDERSTATE_TEXTUREADDRESS, i & 2 ? 3 : 1); quad(10 + i * 158, 10, 150, 150, 0.5f, 0xffffffff, 0xffffffff, 0, 0, 1.5f); }
        RS(D3DRENDERSTATE_TEXTUREADDRESS, 1);
        for (i = 0; i < 2; i++) { D3DTLVERTEX v[4]; float x = 10 + i * 316; RS(D3DRENDERSTATE_TEXTUREHANDLE, i ? t[5] : t[0]); RS(D3DRENDERSTATE_TEXTUREMIN, i ? 3 : 1);
            tlv(v, x + 100, 180, 0.9f, 0.1f, ~0, 0, 0, 10); tlv(v + 1, x + 200, 180, 0.9f, 0.1f, ~0, 0, 4, 10); tlv(v + 2, x, 470, 0.1f, 1, ~0, 0, 0, 0); tlv(v + 3, x + 300, 470, 0.1f, 1, ~0, 0, 4, 0); C(dev->lpVtbl->DrawPrimitive(dev, D3DPT_TRIANGLESTRIP, D3DVT_TLVERTEX, v, 4, 0)); }
        break;
    case 5:                                                       /* colour key, alpha test, 2D copies with and without key, stretched */
        RS(D3DRENDERSTATE_COLORKEYENABLE, 1); RS(D3DRENDERSTATE_TEXTUREHANDLE, t[4]); quad(10, 10, 200, 200, 0.5f, ~0, ~0, 0, 0, 1);
        RS(D3DRENDERSTATE_COLORKEYENABLE, 0); quad(220, 10, 200, 200, 0.5f, ~0, ~0, 0, 0, 1);
        RS(D3DRENDERSTATE_ALPHATESTENABLE, 1); RS(D3DRENDERSTATE_ALPHAREF, 100); RS(D3DRENDERSTATE_ALPHAFUNC, 7); RS(D3DRENDERSTATE_TEXTUREHANDLE, t[2]); quad(430, 10, 200, 200, 0.5f, ~0, ~0, 0, 0, 1);
        dev->lpVtbl->EndScene(dev);
        { RECT a = { 10, 240, 74, 304 }, b = { 100, 240, 300, 400 }; DDBLTFX fx; C(back->lpVtbl->Blt(back, &a, keyed, 0, DDBLT_KEYSRC | DDBLT_WAIT, 0)); C(back->lpVtbl->Blt(back, &b, keyed, 0, DDBLT_WAIT, 0)); C(back->lpVtbl->BltFast(back, 320, 240, keyed, 0, DDBLTFAST_SRCCOLORKEY | DDBLTFAST_WAIT));
          memset(&fx, 0, sizeof fx); fx.dwSize = sizeof fx; fx.dwFillColor = 0xf81f; a.left = 400; a.right = 620; a.top = 300; a.bottom = 310; C(back->lpVtbl->Blt(back, &a, 0, 0, DDBLT_COLORFILL | DDBLT_WAIT, &fx)); }
        C(dev->lpVtbl->BeginScene(dev)); RS(D3DRENDERSTATE_ALPHATESTENABLE, 0); RS(D3DRENDERSTATE_TEXTUREHANDLE, 0); quad(320, 400, 200, 60, 0.5f, 0xff00ff00, 0xffff0000, 0, 0, 1);
        break;
    case 6: {                                                     /* the whole way: matrices, a light, materials, clipping against the eye, fog, indexed */
        D3DMATRIX p, v, w; D3DMATERIAL m; IDirect3DMaterial2 *mat; IDirect3DLight *l; D3DLIGHT2 q; DWORD h; vert_t c[24]; WORD ix[36]; int k; D3DLVERTEX f[4];
        memset(&p, 0, sizeof p); p._11 = 1.2f; p._22 = 1.6f; p._33 = 50.0f / 49.0f; p._34 = 1; p._43 = -50.0f / 49.0f; memset(&v, 0, sizeof v); v._11 = v._22 = v._33 = v._44 = 1; v._43 = 6; v._42 = -0.5f;
        memset(&w, 0, sizeof w); w._11 = w._33 = 0.8f; w._13 = 0.6f; w._31 = -0.6f; w._22 = w._44 = 1;
        dev->lpVtbl->SetTransform(dev, D3DTRANSFORMSTATE_PROJECTION, &p); dev->lpVtbl->SetTransform(dev, D3DTRANSFORMSTATE_VIEW, &v);
        memset(&m, 0, sizeof m); m.dwSize = sizeof m; m.diffuse.r = 1; m.diffuse.g = 0.8f; m.diffuse.b = 0.5f; m.diffuse.a = 1; m.ambient = m.diffuse; C(d3->lpVtbl->CreateMaterial(d3, &mat, 0)); mat->lpVtbl->SetMaterial(mat, &m); mat->lpVtbl->GetHandle(mat, dev, &h);
        dev->lpVtbl->SetLightState(dev, D3DLIGHTSTATE_MATERIAL, h); dev->lpVtbl->SetLightState(dev, D3DLIGHTSTATE_AMBIENT, 0x404040);
        memset(&q, 0, sizeof q); q.dwSize = sizeof q; q.dltType = D3DLIGHT_DIRECTIONAL; q.dcvColor.r = q.dcvColor.g = q.dcvColor.b = 0.8f; q.dvDirection.x = 0.5f; q.dvDirection.y = -0.7f; q.dvDirection.z = 0.6f; q.dwFlags = D3DLIGHT_ACTIVE; C(d3->lpVtbl->CreateLight(d3, &l, 0)); C(l->lpVtbl->SetLight(l, (D3DLIGHT *)&q)); C(view->lpVtbl->AddLight(view, l));
        for (k = i = 0; i < 6; i++) for (j = 0; j < 4; j++, k++) { float s = i & 1 ? 1 : -1, a = j & 1 ? 1 : -1, b = j & 2 ? 1 : -1; float P[3], N[3] = { 0, 0, 0 }; int ax = i / 2; P[ax] = s; P[(ax + 1) % 3] = a * s; P[(ax + 2) % 3] = b; N[ax] = s; c[k].x = P[0]; c[k].y = P[1]; c[k].z = P[2]; c[k].nx = N[0]; c[k].ny = N[1]; c[k].nz = N[2]; c[k].tu = (a + 1) / 2; c[k].tv = (b + 1) / 2; }
        for (i = 0; i < 6; i++) { static const char o[6] = { 0, 1, 2, 2, 1, 3 }; for (j = 0; j < 6; j++) ix[i * 6 + j] = (WORD)(i * 4 + o[j]); }
        RS(D3DRENDERSTATE_ZENABLE, 1); RS(D3DRENDERSTATE_ZFUNC, 4); RS(D3DRENDERSTATE_TEXTUREHANDLE, t[0]); RS(D3DRENDERSTATE_CULLMODE, 3); RS(D3DRENDERSTATE_TEXTUREMAG, 2);
        dev->lpVtbl->SetTransform(dev, D3DTRANSFORMSTATE_WORLD, &w); C(dev->lpVtbl->DrawIndexedPrimitive(dev, D3DPT_TRIANGLELIST, D3DVT_VERTEX, c, 24, ix, 36, 0));
        w._41 = 2.5f; w._43 = 3; C(dev->lpVtbl->DrawIndexedPrimitive(dev, D3DPT_TRIANGLELIST, D3DVT_VERTEX, c, 24, ix, 36, 0)); dev->lpVtbl->SetTransform(dev, D3DTRANSFORMSTATE_WORLD, &w); RS(D3DRENDERSTATE_CULLMODE, 2); C(dev->lpVtbl->DrawIndexedPrimitive(dev, D3DPT_TRIANGLELIST, D3DVT_VERTEX, c, 24, ix, 36, 0));
        memset(&w, 0, sizeof w); w._11 = w._22 = w._33 = w._44 = 1; dev->lpVtbl->SetTransform(dev, D3DTRANSFORMSTATE_WORLD, &w); RS(D3DRENDERSTATE_CULLMODE, 1); RS(D3DRENDERSTATE_FOGENABLE, 1); RS(D3DRENDERSTATE_FOGCOLOR, 0x8080c0);
        dev->lpVtbl->SetLightState(dev, D3DLIGHTSTATE_FOGMODE, 3); dev->lpVtbl->SetLightState(dev, D3DLIGHTSTATE_FOGSTART, F(4)); dev->lpVtbl->SetLightState(dev, D3DLIGHTSTATE_FOGEND, F(30)); memset(f, 0, sizeof f);
        for (i = 0; i < 4; i++) { f[i].x = i & 1 ? 20.0f : -20.0f; f[i].y = -1.2f; f[i].z = i & 2 ? 30.0f : -12.0f; f[i].color = i & 2 ? 0xff60ff60 : 0xffffff60; f[i].specular = 0; f[i].tu = f[i].x / 4; f[i].dvTV = f[i].z / 4; }
        C(dev->lpVtbl->DrawPrimitive(dev, D3DPT_TRIANGLESTRIP, D3DVT_LVERTEX, f, 4, 0)); break; }
    case 7: {                                                     /* an execute buffer, as the older games do it, lines, a fan, off the screen, flat colours */
        IDirect3DDevice *d1; IDirect3DExecuteBuffer *eb; D3DEXECUTEBUFFERDESC bd; D3DEXECUTEDATA ed; BYTE *b; int at = 0, st; D3DTLVERTEX v[8]; D3DINSTRUCTION in; D3DSTATE s; D3DPROCESSVERTICES pv; D3DTRIANGLE tr; IDirect3DViewport *v1; static const GUID iv1 = { 0x4417C146, 0x33AD, 0x11CF, { 0x81, 0x6F, 0, 0, 0xC0, 0x20, 0x15, 0x6E } };
        C(dev->lpVtbl->QueryInterface(dev, (REFIID)&iid_dev1, (void **)&d1)); C(view->lpVtbl->QueryInterface(view, (REFIID)&iv1, (void **)&v1)); memset(&bd, 0, sizeof bd); bd.dwSize = sizeof bd; bd.dwFlags = D3DDEB_BUFSIZE; bd.dwBufferSize = 4096; C(d1->lpVtbl->CreateExecuteBuffer(d1, &bd, &eb, 0)); C(eb->lpVtbl->Lock(eb, &bd)); b = bd.lpData;
        tlv(v, 20, 20, 0, 1, 0xffff0000, 0, 0, 0); tlv(v + 1, 200, 40, 0, 1, 0xff00ff00, 0, 1, 0); tlv(v + 2, 60, 200, 0, 1, 0xff0000ff, 0, 0, 1); tlv(v + 3, 260, 220, 0, 1, 0xffffffff, 0, 1, 1); put(b, &at, v, 4 * 32); st = at;
#define OP(o, z, n) in.bOpcode = o; in.bSize = z; in.wCount = n; put(b, &at, &in, 4)
        OP(D3DOP_STATERENDER, sizeof s, 1); s.drstRenderStateType = D3DRENDERSTATE_TEXTUREHANDLE; s.dwArg[0] = t[0]; put(b, &at, &s, sizeof s); OP(D3DOP_PROCESSVERTICES, sizeof pv, 1); memset(&pv, 0, sizeof pv); pv.dwFlags = D3DPROCESSVERTICES_COPY; pv.dwCount = 4; put(b, &at, &pv, sizeof pv);
        OP(D3DOP_TRIANGLE, sizeof tr, 2); tr.v1 = 0; tr.v2 = 1; tr.v3 = 2; tr.wFlags = D3DTRIFLAG_EDGEENABLETRIANGLE; put(b, &at, &tr, 8); tr.v1 = 2; tr.v2 = 1; tr.v3 = 3; put(b, &at, &tr, 8); OP(D3DOP_EXIT, 0, 0); C(eb->lpVtbl->Unlock(eb));
        memset(&ed, 0, sizeof ed); ed.dwSize = sizeof ed; ed.dwVertexCount = 4; ed.dwInstructionOffset = st; ed.dwInstructionLength = at - st; C(eb->lpVtbl->SetExecuteData(eb, &ed)); C(d1->lpVtbl->Execute(d1, eb, v1, D3DEXECUTE_UNCLIPPED));
        RS(D3DRENDERSTATE_TEXTUREHANDLE, 0); tlv(v, 450, 120, 0, 1, 0xffffffff, 0, 0, 0); for (i = 1; i < 8; i++) tlv(v + i, 450 + 100 * (float)cos(i * 0.8), 120 + 100 * (float)sin(i * 0.8), 0, 1, 0xff000000 | 0x204080 * i, 0, 0, 0);
        C(dev->lpVtbl->DrawPrimitive(dev, D3DPT_TRIANGLEFAN, D3DVT_TLVERTEX, v, 8, 0)); C(dev->lpVtbl->DrawPrimitive(dev, D3DPT_LINESTRIP, D3DVT_TLVERTEX, v + 1, 4, 0));
        RS(D3DRENDERSTATE_TEXTUREHANDLE, t[0]); tlv(v, -3000, 300, 0, 1, 0xffff8080, 0, -30, 0); tlv(v + 1, 4000, 260, 0, 1, 0xff80ff80, 0, 40, 0); tlv(v + 2, 300, 2500, 0, 1, 0xff8080ff, 0, 0, 20); C(dev->lpVtbl->DrawPrimitive(dev, D3DPT_TRIANGLELIST, D3DVT_TLVERTEX, v, 3, 0));
        RS(D3DRENDERSTATE_TEXTUREHANDLE, 0); RS(D3DRENDERSTATE_SHADEMODE, 1); quad(400, 380, 200, 80, 0, 0xffff0000, 0xff0000ff, 0, 0, 1); break; }
    }
}
/* Windows has two software renderers before the card, and some games count on it. Wine's own list has other names, so it passes. */
static int listed, good = 1;
static HRESULT CALLBACK in_list(GUID *g, char *about, char *name, D3DDEVICEDESC *card, D3DDEVICEDESC *soft, void *x) {
    (void)g; (void)name; (void)x;
    if (!strcmp(about, "Glide ISA Direct3D")) good = listed == 2 && card->dwFlags && card->dcmColorModel == D3DCOLOR_RGB; else if (!listed) good = !card->dwFlags && soft->dwFlags;
    listed++; return D3DENUMRET_OK;
}
int main(int argc, char **argv) {
    WNDCLASS wc; HWND w; DDSURFACEDESC d; DDSCAPS c; D3DVIEWPORT2 v; MSG m; D3DRECT r; int i;
    memset(&wc, 0, sizeof wc); wc.lpfnWndProc = DefWindowProc; wc.lpszClassName = "d3dtest"; wc.hInstance = GetModuleHandle(0); RegisterClass(&wc); w = CreateWindow("d3dtest", "d3dtest", WS_POPUP | WS_VISIBLE, 0, 0, 640, 480, 0, 0, wc.hInstance, 0);
    C(DirectDrawCreate(0, &dd, 0)); C(dd->lpVtbl->SetCooperativeLevel(dd, w, DDSCL_EXCLUSIVE | DDSCL_FULLSCREEN)); C(dd->lpVtbl->SetDisplayMode(dd, 640, 480, 16));
    memset(&d, 0, sizeof d); d.dwSize = sizeof d; d.dwFlags = DDSD_CAPS | DDSD_BACKBUFFERCOUNT; d.ddsCaps.dwCaps = DDSCAPS_PRIMARYSURFACE | DDSCAPS_FLIP | DDSCAPS_COMPLEX | DDSCAPS_3DDEVICE; d.dwBackBufferCount = 1; C(dd->lpVtbl->CreateSurface(dd, &d, &front, 0)); c.dwCaps = DDSCAPS_BACKBUFFER; C(front->lpVtbl->GetAttachedSurface(front, &c, &back));
    memset(&d, 0, sizeof d); d.dwSize = sizeof d; d.dwFlags = DDSD_CAPS | DDSD_WIDTH | DDSD_HEIGHT | DDSD_ZBUFFERBITDEPTH; d.dwWidth = 640; d.dwHeight = 480; d.dwZBufferBitDepth = 16; d.ddsCaps.dwCaps = DDSCAPS_ZBUFFER | DDSCAPS_VIDEOMEMORY; C(dd->lpVtbl->CreateSurface(dd, &d, &zbuf, 0)); C(back->lpVtbl->AddAttachedSurface(back, zbuf));
    C(dd->lpVtbl->QueryInterface(dd, (REFIID)&iid_d3d2, (void **)&d3)); C(d3->lpVtbl->EnumDevices(d3, in_list, 0)); if (getenv("GLIDEISA_STREAM") && (!good || listed != 3)) { printf("the list of 3D devices is wrong: %d\n", listed); exit(1); }
    C(d3->lpVtbl->CreateDevice(d3, (REFCLSID)&clsid_hal, back, &dev)); C(d3->lpVtbl->CreateViewport(d3, &view, 0)); C(dev->lpVtbl->AddViewport(dev, view));
    memset(&v, 0, sizeof v); v.dwSize = sizeof v; v.dwWidth = 640; v.dwHeight = 480; v.dvClipX = -1; v.dvClipY = 1; v.dvClipWidth = v.dvClipHeight = 2; v.dvMaxZ = 1; C(view->lpVtbl->SetViewport2(view, &v)); C(dev->lpVtbl->SetCurrentViewport(dev, view));
    r.x1 = r.y1 = 0; r.x2 = 640; r.y2 = 480; C(view->lpVtbl->Clear(view, 1, &r, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER));
    C(dev->lpVtbl->BeginScene(dev)); scene(atoi(argv[1])); C(dev->lpVtbl->EndScene(dev));
    if (argc > 2) { FILE *f = fopen(argv[2], "wb"); memset(&d, 0, sizeof d); d.dwSize = sizeof d; C(back->lpVtbl->Lock(back, 0, &d, DDLOCK_WAIT, 0)); for (i = 0; i < 480; i++) fwrite((BYTE *)d.lpSurface + i * d.lPitch, 2, 640, f); back->lpVtbl->Unlock(back, 0); fclose(f); }
    C(front->lpVtbl->Flip(front, 0, DDFLIP_WAIT)); while (PeekMessage(&m, 0, 0, 0, PM_REMOVE)) DispatchMessage(&m);
    printf("scene %s ok\n", argv[1]); dd->lpVtbl->RestoreDisplayMode(dd); dd->lpVtbl->Release(dd); return 0;
}
