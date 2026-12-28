/* A virtual Glide ISA card for Windows programs under Wine: catches the port instructions a program makes and answers as the card would.
 * What the PC sends goes to the file in GLIDEISA_STREAM, for glide_pi --play. Loaded into the program by run.exe. */
#include <windows.h>
#define BASE 0x300u

static HANDLE out = INVALID_HANDLE_VALUE;
static unsigned char buf[65536]; static DWORD fill;
static DWORD got, left_in_cmd, swaps, sum, partial, token;
static int have_low, in_cmd, is_swap, test;

static void flush(void) { DWORD n; if (fill) WriteFile(out, buf, fill, &n, 0); fill = 0; }
static void put(DWORD v) { *(DWORD *)(buf + fill) = v; if ((fill += 4) == sizeof buf) flush(); }
static void dword(DWORD v) {
    got++;
    if (test) { sum += v; return; }
    put(v);
    if (!in_cmd) { if (!v) return; left_in_cmd = v & 0xffff; is_swap = v >> 24 == 2; in_cmd = left_in_cmd != 0; return; }
    if (!--left_in_cmd) { in_cmd = 0; if (is_swap) { swaps++; flush(); } }
}
static void reset(void) {
    while (in_cmd) { put(0); if (!--left_in_cmd) in_cmd = 0; }
    have_low = 0; got = sum = 0; flush();
}
static void write16(DWORD r, DWORD v) {
    if (r < 0x10) { if (!have_low) { partial = v; have_low = 1; } else { have_low = 0; dword(partial | v << 16); } }
    else if (r == 0x10) { if (v & 1) reset(); test = (v & 2) != 0; token = v >> 8; }
}
static DWORD read16(DWORD r) {
    switch (r) {
    case 0x10: return 0x4733;
    case 0x12: return 2;
    case 0x14: return 1 | 4 | (test ? 8 : 0) | token << 8;
    case 0x16: return got >> 2 & 0xffff;
    case 0x18: return swaps & 0xffff;
    case 0x1C: return sum & 0xffff;
    case 0x1E: return sum >> 16;
    }
    return 0xffff;
}
static void port_out(DWORD p, DWORD v, int size) {
    DWORD r = p - BASE;
    if (r >= 0x20 || size == 1) return;
    write16(r, v & 0xffff); if (size == 4) write16(r + 2, v >> 16);
}
static DWORD port_in(DWORD p, int size) {
    DWORD r = p - BASE;
    if (r >= 0x20) return ~0u;
    return size == 4 ? read16(r) | read16(r + 2) << 16 : read16(r);
}
static LONG CALLBACK trap(EXCEPTION_POINTERS *e) {
    CONTEXT *c = e->ContextRecord; unsigned char *p = (unsigned char *)c->Eip; int size = 4, rep = 0; DWORD port;
    if (e->ExceptionRecord->ExceptionCode != 0xC0000096) return EXCEPTION_CONTINUE_SEARCH;       /* privileged instruction */
    for (;; p++) { if (*p == 0x66) size = 2; else if (*p == 0xF3) rep = 1; else break; }
    port = c->Edx & 0xffff;
    if (*p >= 0xE4 && *p <= 0xE7) port = p[1];
    if (!(*p & 1)) size = 1;
    switch (*p) {
    case 0xEC: case 0xED: case 0xE4: case 0xE5: {
        DWORD v = port_in(port, size), m = size == 1 ? 0xff : size == 2 ? 0xffff : ~0u; c->Eax = (c->Eax & ~m) | (v & m); break; }
    case 0xEE: case 0xEF: case 0xE6: case 0xE7: port_out(port, c->Eax, size); break;
    case 0x6E: case 0x6F: {
        DWORD n = rep ? c->Ecx : 1; unsigned char *s = (unsigned char *)c->Esi;
        for (; n; n--, s += size) port_out(port, size == 4 ? *(DWORD *)s : size == 2 ? *(WORD *)s : *s, size);
        c->Esi = (DWORD)s; if (rep) c->Ecx = 0; break; }
    default: return EXCEPTION_CONTINUE_SEARCH;
    }
    c->Eip = (DWORD)(p + (*p >= 0xE4 && *p <= 0xE7 ? 2 : 1));
    return EXCEPTION_CONTINUE_EXECUTION;
}
typedef void *(WINAPI *add_t)(ULONG, LONG (CALLBACK *)(EXCEPTION_POINTERS *));
BOOL WINAPI DllMain(HINSTANCE h, DWORD why, LPVOID r) {
    char path[MAX_PATH]; add_t add; (void)r;
    if (why == DLL_PROCESS_ATTACH) DisableThreadLibraryCalls(h);
    if (why == DLL_PROCESS_ATTACH && GetEnvironmentVariableA("GLIDEISA_STREAM", path, MAX_PATH)) {
        out = CreateFileA(path, GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
        add = (add_t)GetProcAddress(GetModuleHandleA("kernel32"), "AddVectoredExceptionHandler");
        if (add) add(1, trap);
    }
    if (why == DLL_PROCESS_DETACH) flush();
    return TRUE;
}
