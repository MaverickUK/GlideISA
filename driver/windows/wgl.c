/* The Windows half of opengl32.dll: pixel formats, contexts and the extension list. OpenGL itself is driver/opengl/minigl.c.
 * GDI32 passes ChoosePixelFormat, SetPixelFormat and SwapBuffers on to whichever opengl32.dll the game has loaded, so they arrive here. */
#define WIN32_LEAN_AND_MEAN
#define NOGDICAPMASKS
#include <windows.h>
#include <string.h>
#define W
int mgl_open(int w, int h); void mgl_close(void); void mgl_swap(int interval);

static HGLRC current; static HDC current_dc; static int contexts, opened, format, interval = 1;

static void describe(PIXELFORMATDESCRIPTOR *p) {
    memset(p, 0, sizeof *p);
    p->nSize = sizeof *p; p->nVersion = 1; p->dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    p->iPixelType = PFD_TYPE_RGBA; p->cColorBits = 16; p->cRedBits = 5; p->cGreenBits = 6; p->cBlueBits = 5; p->cRedShift = 11; p->cGreenShift = 5; p->cDepthBits = 16;
}
W int WINAPI wglChoosePixelFormat(HDC dc, const PIXELFORMATDESCRIPTOR *p) { (void)dc; (void)p; return 1; }
W int WINAPI wglDescribePixelFormat(HDC dc, int f, UINT n, PIXELFORMATDESCRIPTOR *p) { (void)dc; if (p && f == 1 && n >= sizeof *p) describe(p); return 1; }
W int WINAPI wglGetPixelFormat(HDC dc) { (void)dc; return format; }
W BOOL WINAPI wglSetPixelFormat(HDC dc, int f, const PIXELFORMATDESCRIPTOR *p) { (void)dc; (void)p; format = f; return f == 1; }
W HGLRC WINAPI wglCreateContext(HDC dc) { (void)dc; contexts++; return (HGLRC)(LONG_PTR)contexts; }
W HGLRC WINAPI wglCreateLayerContext(HDC dc, int l) { return l ? 0 : wglCreateContext(dc); }
/* The card is opened when a context is first used: by then the window has its size. */
W BOOL WINAPI wglMakeCurrent(HDC dc, HGLRC c) {
    if (c && !opened) {
        RECT r; HWND w = WindowFromDC(dc);
        if (!w || !GetClientRect(w, &r) || r.right < 64) { r.right = 640; r.bottom = 480; }
        if (!mgl_open(r.right, r.bottom)) return FALSE;
        opened = 1;
    }
    current = c; current_dc = c ? dc : 0;
    return TRUE;
}
W BOOL WINAPI wglDeleteContext(HGLRC c) { if (c == current) current = 0; if (contexts && !--contexts && opened) { mgl_close(); opened = 0; } return TRUE; }
W HGLRC WINAPI wglGetCurrentContext(void) { return current; }
W HDC WINAPI wglGetCurrentDC(void) { return current_dc; }
W BOOL WINAPI wglSwapBuffers(HDC dc) { (void)dc; if (opened) mgl_swap(interval); return TRUE; }
W BOOL WINAPI wglSwapLayerBuffers(HDC dc, UINT f) { (void)f; return wglSwapBuffers(dc); }
W BOOL WINAPI wglShareLists(HGLRC a, HGLRC b) { (void)a; (void)b; return TRUE; }
W BOOL WINAPI wglCopyContext(HGLRC a, HGLRC b, UINT m) { (void)a; (void)b; (void)m; return FALSE; }
W BOOL WINAPI wglUseFontBitmapsA(HDC d, DWORD a, DWORD b, DWORD c) { (void)d; (void)a; (void)b; (void)c; return FALSE; }
W BOOL WINAPI wglUseFontBitmapsW(HDC d, DWORD a, DWORD b, DWORD c) { (void)d; (void)a; (void)b; (void)c; return FALSE; }
W BOOL WINAPI wglUseFontOutlinesA(HDC d, DWORD a, DWORD b, DWORD c, FLOAT e, FLOAT f, int g, LPGLYPHMETRICSFLOAT h) { (void)d; (void)a; (void)b; (void)c; (void)e; (void)f; (void)g; (void)h; return FALSE; }
W BOOL WINAPI wglUseFontOutlinesW(HDC d, DWORD a, DWORD b, DWORD c, FLOAT e, FLOAT f, int g, LPGLYPHMETRICSFLOAT h) { (void)d; (void)a; (void)b; (void)c; (void)e; (void)f; (void)g; (void)h; return FALSE; }
W BOOL WINAPI wglDescribeLayerPlane(HDC d, int a, int b, UINT c, LPLAYERPLANEDESCRIPTOR e) { (void)d; (void)a; (void)b; (void)c; (void)e; return FALSE; }
W int WINAPI wglSetLayerPaletteEntries(HDC d, int a, int b, int c, const COLORREF *e) { (void)d; (void)a; (void)b; (void)c; (void)e; return 0; }
W int WINAPI wglGetLayerPaletteEntries(HDC d, int a, int b, int c, COLORREF *e) { (void)d; (void)a; (void)b; (void)c; (void)e; return 0; }
W BOOL WINAPI wglRealizeLayerPalette(HDC d, int a, BOOL b) { (void)d; (void)a; (void)b; return FALSE; }
W BOOL WINAPI wglSwapIntervalEXT(int n) { interval = n; return TRUE; }

/* "..EXT" functions are found by name in this file's own export list. */
static HINSTANCE self;
W PROC WINAPI wglGetProcAddress(LPCSTR n) {
    static const char *const ext[] = { "glColorTableEXT", "gl3DfxSetPaletteEXT", "glLockArraysEXT", "glUnlockArraysEXT", "wglSwapIntervalEXT", "glSelectTextureSGIS", "glMTexCoord2fSGIS",
        "glActiveTextureARB", "glClientActiveTextureARB", "glMultiTexCoord2fARB", "glMultiTexCoord2fvARB" };
    int i; for (i = 0; i < (int)(sizeof ext / sizeof *ext); i++) if (!strcmp(n, ext[i])) return (PROC)GetProcAddress(self, n);
    return 0;
}
W PROC WINAPI wglGetDefaultProcAddress(LPCSTR n) { return wglGetProcAddress(n); }
BOOL WINAPI DllMain(HINSTANCE h, DWORD why, LPVOID r) { (void)r; if (why == DLL_PROCESS_ATTACH) self = h; return TRUE; }
