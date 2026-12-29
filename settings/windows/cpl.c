/* GLIDEISA.CPL: puts Glide ISA in the Control Panel. It starts GLIDESET.EXE, which must be in the same folder. */
#include <windows.h>
#include <cpl.h>
#include <string.h>
static HINSTANCE self;
BOOL WINAPI LibMain(HINSTANCE h, DWORD why, LPVOID r) { (void)r; if (why == DLL_PROCESS_ATTACH) self = h; return TRUE; }
LONG CALLBACK __export CPlApplet(HWND w, UINT m, LPARAM a, LPARAM b) {
    char p[MAX_PATH + 16], *e; (void)a;
    switch (m) {
    case CPL_INIT: return 1; case CPL_GETCOUNT: return 1;
    case CPL_INQUIRE: { CPLINFO *i = (CPLINFO *)b; i->idIcon = 1; i->idName = 1; i->idInfo = 2; i->lData = 0; return 0; }
    case CPL_DBLCLK:
        GetModuleFileName(self, p, MAX_PATH); e = strrchr(p, '\\'); lstrcpy(e ? e + 1 : p, "GLIDESET.EXE");
        if (WinExec(p, SW_SHOWNORMAL) < 32) MessageBox(w, "GLIDESET.EXE has to be in the same folder as GLIDEISA.CPL.", "Glide ISA", MB_OK | MB_ICONEXCLAMATION);
        return 0;
    }
    return 0;
}
