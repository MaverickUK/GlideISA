/* DOS side: port access, settings file, memory. No C library: a DOS/4G DLL gets no start-up code. */
#include "drv.h"
#include "regs.h"

u32  inw_(int port);
#pragma aux inw_ = "xor eax,eax" "in ax,dx" __parm [__edx] __value [__eax]
u32  inb_(int port);
#pragma aux inb_ = "xor eax,eax" "in al,dx" __parm [__edx] __value [__eax]
void outb_(int port, u32 v);
#pragma aux outb_ = "out dx,al" __parm [__edx] [__eax]
void outw_(int port, u32 v);
#pragma aux outw_ = "out dx,ax" __parm [__edx] [__eax]
void outsd_(int port, const void *p, u32 n);
#pragma aux outsd_ = "cld" "rep outsd" __parm [__edx] [__esi] [__ecx] __modify [__esi __ecx]
/* DOS calls through the extender, with flat pointers in EDX. Return -1 on error. */
int dos3(u32 ax, u32 bx, u32 cx, const void *dx);
#pragma aux dos3 = "int 21h" "jnc ok" "mov eax,-1" "ok:" __parm [__eax] [__ebx] [__ecx] [__edx] __value [__eax]
u32 dpmi_alloc(u32 bx, u32 cx);
#pragma aux dpmi_alloc = "push edi" "push esi" "mov eax,0501h" "int 31h" "jc bad" "shl ebx,16" "mov bx,cx" "mov eax,ebx" "jmp done" "bad: xor eax,eax" "done: pop esi" "pop edi" \
    __parm [__ebx] [__ecx] __value [__eax] __modify [__ebx __ecx __edx]

settings_t settings = { 0, 0, 0, 20, 0.0f };
static int base;

u32  hw_in(int reg) { return inw_(base + reg); }
void hw_out(int reg, u32 v) { outw_(base + reg, v); }
/* A 32-bit OUT to a 16-bit card becomes two cycles, at +0 and +2: exactly one dword of the stream. */
void hw_write(const void *p, u32 n) { outsd_(base, p, n); }
static u32 cmos(int r) { outb_(0x70, (u32)r); return inb_(0x71); }
static u32 from_bcd(u32 v, int bcd) { return bcd ? (v >> 4) * 10 + (v & 15) : v; }
/* The battery-backed clock. Read until two looks agree, so that a change half-way through does no harm. */
u32  hw_seconds(void) {
    u32 s, m, h, s2, tries = 0; int bcd = !(cmos(11) & 4);
    do { s = cmos(0); m = cmos(2); h = cmos(4) & 0x3f; s2 = cmos(0); } while (s != s2 && ++tries < 10);
    return from_bcd(h, bcd) * 3600 + from_bcd(m, bcd) * 60 + from_bcd(s, bcd);
}
void *hw_alloc(u32 n) { n = (n + 4095) & ~4095u; return (void *)dpmi_alloc(n >> 16, n & 0xffff); }
int  hw_open(const char *name) { int h = dos3(0x3D00, 0, 0, name); return h < 0 ? -1 : h & 0xffff; }
int  hw_read(int f, void *p, u32 n) { int r = dos3(0x3F00, (u32)f, n, p); return r < 0 ? 0 : r; }
void hw_close(int f) { dos3(0x3E00, (u32)f, 0, 0); }

void hw_log(const char *t) {
    static int started; int f, n = 0;
    f = started ? dos3(0x3D01, 0, 0, "GLIDEISA.LOG") : dos3(0x3C00, 0, 0, "GLIDEISA.LOG");
    if (f < 0) return;
    f &= 0xffff;
    if (started) dos3(0x4202, (u32)f, 0, 0);
    else dos3(0x4000, (u32)f, sizeof DRIVER_VERSION - 1, DRIVER_VERSION), dos3(0x4000, (u32)f, 2, "\r\n");
    started = 1;
    while (t[n]) n++;
    dos3(0x4000, (u32)f, (u32)n, t); dos3(0x4000, (u32)f, 2, "\r\n");
    hw_close(f);
}

/* ------------------------------------------------------------------ GLIDEISA.CFG */
static int up(int c) { return c >= 'a' && c <= 'z' ? c - 32 : c; }
static const char *value(const char *text, const char *name) {
    const char *p = text;
    while (*p) {
        const char *a = p, *b = name;
        while (*b && up(*a) == *b) { a++; b++; }
        while (*a == ' ') a++;
        if (!*b && *a == '=') { a++; while (*a == ' ') a++; return a; }
        while (*p && *p != '\n') p++;
        if (*p) p++;
    }
    return 0;
}
static u32 number(const char *p, u32 radix) {
    u32 v = 0;
    for (;; p++) { int c = up(*p), d = c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10 : 99; if ((u32)d >= radix) return v; v = v * radix + (u32)d; }
}
static void read_settings(void) {
    static char t[1025]; const char *p; int f = hw_open("GLIDEISA.CFG"), n;
    if (f < 0) return;
    n = hw_read(f, t, 1024); t[n] = 0; hw_close(f);
    if ((p = value(t, "PORT")) != 0) settings.port = (int)number(p, 16);
    if ((p = value(t, "BOARD")) != 0) settings.rush = up(*p) == 'R';
    if ((p = value(t, "LOG")) != 0) settings.log = (int)number(p, 10);
    if ((p = value(t, "WAIT")) != 0) settings.wait = (int)number(p, 10);
    if ((p = value(t, "GAMMA")) != 0) {
        settings.gamma = (float)number(p, 10);
        while (*p >= '0' && *p <= '9') p++;
        if (*p == '.') { float s = 0.1f; for (p++; *p >= '0' && *p <= '9'; p++, s *= 0.1f) settings.gamma += (float)(*p - '0') * s; }
    }
}
static int card_at(int port) { base = port; return hw_in(REG_ID) == CARD_ID; }
int hw_find(void) {
    static const short ports[4] = { 0x300, 0x320, 0x340, 0x240 }; int i;
    read_settings();
    if (settings.port) return card_at(settings.port);
    for (i = 0; i < 4; i++) if (card_at(ports[i])) return 1;
    return 0;
}

/* The extender calls this when it loads the file. There is nothing to do yet. */
int __DLLstart_(void) { return 1; }
