/* WINCHECK.EXE: does this Windows load our DLLs, and do they behave without a card (or with one)? Put it in a folder with them. Writes WINCHECK.TXT. */
#define DIRECTDRAW_VERSION 0x0500
#include <windows.h>
#include <ddraw.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
static char text[6000]; static int bad, card;
static void say(const char *f, ...) { va_list a; int n = strlen(text); if (n > 5400) return; va_start(a, f); vsprintf(text + n, f, a); va_end(a); }
static HMODULE load(const char *name) {
    char here[300], path[300], *p; HMODULE h; GetModuleFileName(0, here, sizeof here); p = strrchr(here, '\\'); if (p) p[1] = 0;
    h = LoadLibrary(name);                              /* by name alone, exactly as a game does */
    if (!h) { say("%-13s NOT LOADED, error %lu\r\n", name, GetLastError()); bad++; return 0; }
    GetModuleFileName(h, path, sizeof path);
    if (strnicmp(path, here, strlen(here))) { say("%-13s WRONG ONE: %s\r\n", name, path); bad++; return 0; }
    say("%-13s loaded, ours\r\n", name); return h;
}
static void glide(const char *name) {
    HMODULE h = load(name); void (__stdcall *init)(void), (__stdcall *version)(char *), (__stdcall *end)(void); int (__stdcall *query)(void *); char v[100] = "", hw[600]; int r;
    if (!h) return;
    *(FARPROC *)&init = GetProcAddress(h, "_grGlideInit@0"); *(FARPROC *)&version = GetProcAddress(h, "_grGlideGetVersion@4"); *(FARPROC *)&query = GetProcAddress(h, "_grSstQueryHardware@4"); *(FARPROC *)&end = GetProcAddress(h, "_grGlideShutdown@0");
    if (!init || !version || !query || !end) { say("              its functions are missing\r\n"); bad++; return; }
    memset(hw, 0, sizeof hw); init(); version(v); r = query(hw); say("              Glide %s, card: %s\r\n", v, r ? "FOUND" : "none"); if (r) card = 1; end();
}
static void directdraw(void) {
    HMODULE h = load("ddraw.dll"); HRESULT (__stdcall *make)(GUID *, IDirectDraw **, IUnknown *); IDirectDraw *d = 0; HRESULT r;
    if (!h) return;
    *(FARPROC *)&make = GetProcAddress(h, "DirectDrawCreate"); if (!make) { say("              its functions are missing\r\n"); bad++; return; }
    r = make(0, &d, 0); say("              DirectDraw: %s\r\n", r == DD_OK ? "starts" : r == DDERR_NODIRECTDRAWHW ? "no card, and says so" : "UNEXPECTED ANSWER"); if (r == DD_OK) d->lpVtbl->Release(d); else if (r != DDERR_NODIRECTDRAWHW) bad++;
}
int WINAPI WinMain(HINSTANCE i, HINSTANCE p, LPSTR c, int s) {
    OSVERSIONINFO v; MEMORYSTATUS m; HDC dc = GetDC(0); FILE *f; HMODULE h; int quiet = strstr(c, "/q") != 0; (void)i; (void)p; (void)s;
    v.dwOSVersionInfoSize = sizeof v; GetVersionEx(&v); GlobalMemoryStatus(&m);
    say("WINCHECK 1, for the Glide ISA card\r\n\r\nWindows       %lu.%02lu build %lu %s%s\r\n", v.dwMajorVersion, v.dwMinorVersion, v.dwBuildNumber & 0xffff, v.szCSDVersion, v.dwPlatformId == VER_PLATFORM_WIN32_NT ? "  (NT: the card needs 95, 98 or Me)" : "");
    say("Memory        %lu MB\r\nDesktop       %dx%d, %d bits\r\n\r\n", (m.dwTotalPhys + 0x80000) >> 20, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN), GetDeviceCaps(dc, BITSPIXEL) * GetDeviceCaps(dc, PLANES)); ReleaseDC(0, dc);
    glide("glide2x.dll"); glide("glide.dll"); h = load("opengl32.dll"); if (h && !GetProcAddress(h, "wglCreateContext")) { say("              its functions are missing\r\n"); bad++; }
    directdraw();
    say("\r\n%s\r\n", bad ? "Something is wrong. Please send WINCHECK.TXT." : card ? "All good, and the card is there." : "All good. The DLLs work here and are waiting for the card.");
    f = fopen("WINCHECK.TXT", "wb"); if (f) { fputs(text, f); fclose(f); }
    if (!quiet) MessageBox(0, text, "Glide ISA: WINCHECK", MB_OK | (bad ? MB_ICONSTOP : MB_ICONINFORMATION));
    return bad;
}
