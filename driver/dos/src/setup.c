/* The settings file, finding the card, and moving data to it. The same for DOS and Windows. */
#include "drv.h"
#include "regs.h"
#include "ports.h"

settings_t settings = { 0, 0, 0, 20, 0.0f, 2, 1 };
static int base;

u32  hw_in(int reg) { return inw_(base + reg); }
void hw_out(int reg, u32 v) { outw_(base + reg, v); }
/* A 32-bit OUT to a 16-bit card becomes two cycles, at +0 and +2: exactly one dword of the stream. */
void hw_write(const void *p, u32 n) { outsd_(base, p, n); }
void hw_take(u16 *p, u32 n) { insw_(base, p, n); }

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
    if ((p = value(t, "TMUS")) != 0) settings.tmus = number(p, 10) == 1 ? 1 : 2;
    if ((p = value(t, "READBACK")) != 0) settings.readback = (int)number(p, 10);
    if (settings.rush) settings.tmus = 1;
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
    if (!hw_may_use_ports()) { hw_log("This driver needs Windows 95, 98 or Me."); return 0; }
    if (settings.port) return card_at(settings.port);
    for (i = 0; i < 4; i++) if (card_at(ports[i])) return 1;
    return 0;
}
