/* The settings file, finding the card, and moving data to it. The same for DOS and Windows. */
#include "drv.h"
#include "regs.h"
#include "ports.h"

settings_t settings = { 0, 0, 0, 20, 0.0f, 2, 1, 0, 1, 0 };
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
/* A value that is one of some words, or its number: "OFF FXAA MSAA" gives 1 for FXAA and for 1. */
static u32 choice(const char *text, const char *name, const char *words, u32 otherwise) {
    const char *p = value(text, name), *a; u32 i = 0;
    if (!p) return otherwise;
    if (*p >= '0' && *p <= '9') return number(p, 10);
    for (; *words; i++) {
        for (a = p; *words && *words != ' ' && up(*a) == *words; a++) words++;
        if ((!*words || *words == ' ') && !(up(*a) >= 'A' && up(*a) <= 'Z')) return i;
        while (*words && *words != ' ') words++;
        if (*words) words++;
    }
    return otherwise;
}
/* How the picture is drawn: everything in one dword for the Pi. */
static u32 read_look(const char *t) {
    static const char level[] = "OFF LOW MEDIUM HIGH", onoff[] = "OFF ON";
    u32 real = choice(t, "AUTHENTIC", onoff, 0) != 0, few = choice(t, "COLOR", "", real ? 16 : 32) == 16, look = 0, aa, size;
    if (few) look = GS_LOOK_PUT(1, GS_LOOK_16BIT) | GS_LOOK_PUT(choice(t, "DITHER", onoff, real) != 0, GS_LOOK_DITHER) | GS_LOOK_PUT(choice(t, "OUTFILTER", "OFF VOODOO1 VOODOO3", real), GS_LOOK_OUT);
    look |= GS_LOOK_PUT(choice(t, "STATS", "OFF FPS ALL", 0), GS_LOOK_STATS);
    if (real) return look;              /* a real Voodoo had none of the rest */
    size = choice(t, "SCALE", "", 1); size = size == 800 ? 1 : size == 1024 ? 2 : size == 2 ? 3 : 0;      /* 1 = the size the game asks for */
    aa = choice(t, "AA", "OFF FXAA MSAA TBUFFER", 0);
    return look | GS_LOOK_PUT(aa == 4 ? 2 : aa, GS_LOOK_AA) | GS_LOOK_PUT(size, GS_LOOK_SIZE) | GS_LOOK_PUT(choice(t, "FILTER", "GAME POINT BILINEAR TRILINEAR", 0), GS_LOOK_FILTER)
        | GS_LOOK_PUT(choice(t, "SHARP", level, 0), GS_LOOK_SHARP) | GS_LOOK_PUT(choice(t, "BLUR", level, 0), GS_LOOK_BLUR) | GS_LOOK_PUT(choice(t, "DOF", level, 0), GS_LOOK_DOF)
        | GS_LOOK_PUT(choice(t, "BLOOM", level, 0), GS_LOOK_BLOOM) | GS_LOOK_PUT(choice(t, "VIBRANCE", level, 0), GS_LOOK_VIB) | GS_LOOK_PUT(choice(t, "STYLE", "NORMAL MONO GREEN AMBER CEL VGA EGA CGA", 0), GS_LOOK_STYLE);
}
/* A speed for the Pi in MHz, as the stream wants it: 0 = normal, and never more than the most it may be. */
static u32 mhz(const char *t, const char *name, u32 normal, u32 most) {
    const char *p = value(t, name); u32 v = p ? number(p, 10) : 0;
    v = v > most ? most : v / GS_SPEED_STEP * GS_SPEED_STEP;
    return v > normal ? v : 0;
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
    settings.look = read_look(t);
    settings.shapes = choice(t, "SHAPES", "OFF ON", 0) == 1;
    settings.intro = choice(t, "INTRO", "OFF ON FIRST", 1); if (settings.intro > 2) settings.intro = 1;
    n = choice(t, "PISPEED", "NORMAL FAST", 0) == 1 ? 1100 : (int)mhz(t, "PISPEED", GS_CPU_NORMAL, GS_CPU_MAX);      /* FAST: from driver 0.18 */
    settings.speed = GS_SPEED_PUT(n, mhz(t, "PIGRAPHICS", GS_GRAPHICS_NORMAL, GS_GRAPHICS_MAX));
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
