/* Windows 95, 98 and Me side: clock, files, memory, start and end. Uses only KERNEL32, no C library.
 * These versions let any program use ports, so no VxD is needed. NT, 2000 and XP do not: there the driver says it has no card. */
#include <windows.h>
#include "drv.h"
#include "ports.h"

extern void GAPI grSstWinClose(void);
static HINSTANCE self;
static HANDLE claim;

int  hw_may_use_ports(void) { return (GetVersion() & 0x80000000u) != 0; }
u32  hw_seconds(void) { return GetTickCount() / 1000 % 86400; }
void *hw_alloc(u32 n) { return VirtualAlloc(0, n, MEM_COMMIT, PAGE_READWRITE); }

/* A name that exists only while the program using the card runs, even if it crashes. */
int  hw_claim(void) {
    claim = CreateMutexA(0, 0, "Glide ISA card");
    if (claim && GetLastError() == ERROR_ALREADY_EXISTS) { CloseHandle(claim); claim = 0; return 0; }
    return 1;
}
void hw_release(void) { if (claim) CloseHandle(claim); claim = 0; }

static HANDLE open_read(const char *name) { return CreateFileA(name, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0); }
/* The game's folder first, then the driver's own, then WINDOWS, where the settings program keeps those for all games. */
int  hw_open(const char *name) {
    HANDLE h = open_read(name); char path[MAX_PATH + 16]; int n, i;
    if (h != INVALID_HANDLE_VALUE) return (int)h;
    n = (int)GetModuleFileNameA(self, path, MAX_PATH);
    while (n && path[n - 1] != '\\') n--;
    for (i = 0; i < 13 && name[i]; i++) path[n + i] = name[i];
    path[n + i] = 0;
    h = open_read(path);
    if (h == INVALID_HANDLE_VALUE && (n = (int)GetWindowsDirectoryA(path, MAX_PATH)) > 0) {
        if (path[n - 1] != '\\') path[n++] = '\\';
        for (i = 0; i < 13 && name[i]; i++) path[n + i] = name[i];
        path[n + i] = 0;
        h = open_read(path);
    }
    return h == INVALID_HANDLE_VALUE ? -1 : (int)h;
}
int  hw_read(int f, void *p, u32 n) { DWORD got = 0; return ReadFile((HANDLE)f, p, n, &got, 0) ? (int)got : 0; }
void hw_close(int f) { CloseHandle((HANDLE)f); }

int  hw_name(char *to, int room) { int n = (int)GetModuleFileNameA(0, to, (DWORD)room); return n < room ? n : 0; }

void hw_log(const char *t) {
    static int started; DWORD did; int n = 0;
    HANDLE h = CreateFileA("GLIDEISA.LOG", GENERIC_WRITE, FILE_SHARE_READ, 0, started ? OPEN_ALWAYS : CREATE_ALWAYS, 0, 0);
    if (h == INVALID_HANDLE_VALUE) return;
    if (started) SetFilePointer(h, 0, 0, FILE_END);
    else WriteFile(h, DRIVER_VERSION " for Windows\r\n", sizeof DRIVER_VERSION - 1 + 14, &did, 0);
    started = 1;
    while (t[n]) n++;
    WriteFile(h, t, (DWORD)n, &did, 0); WriteFile(h, "\r\n", 2, &did, 0);
    CloseHandle(h);
}

/* A game that ends without closing Glide still leaves a black screen and a free card. */
BOOL WINAPI DllMain(HINSTANCE h, DWORD why, LPVOID r) {
    (void)r;
    if (why == DLL_PROCESS_ATTACH) { self = h; DisableThreadLibraryCalls(h); }
    if (why == DLL_PROCESS_DETACH && drv.open) grSstWinClose();
    return TRUE;
}

/* The Windows version exports a few more PCI calls. Nothing useful to say, but a program that lists them must still start. */
int  GAPI pciFindFreeMTRR(int *a) { (void)a; return 0; }
int  GAPI pciFindMTRRMatch(u32 a, u32 b, int c, int *d) { (void)a; (void)b; (void)c; (void)d; return 0; }
int  GAPI pciSetMTRR(int a, u32 b, u32 c, int d) { (void)a; (void)b; (void)c; (void)d; return 0; }
int  GAPI pciLinearRangeSetPermission(u32 a, u32 b, int c) { (void)a; (void)b; (void)c; return 0; }
int  GAPI pciOutputDebugString(const char *s) { (void)s; return 0; }
int  GAPI pciSetPassThroughBase(u32 *a, u32 b) { (void)a; (void)b; return 0; }
u32  GAPI pciGetErrorCode(void) { return 0; }
const char *GAPI pciGetErrorString(void) { return ""; }
