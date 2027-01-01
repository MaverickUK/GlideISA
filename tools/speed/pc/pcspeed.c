/* PCSPEED.EXE: what our driver costs this PC's processor, and how quick its ISA bus is. For DOS; needs no card.
 * The driver's own source is built in, with a pretend card that only counts what it is sent. So this is the processor's work alone:
 * waiting for the bus comes on top, and is worked out from the bus figures. Adds its report to PCSPEED.TXT.
 * Nothing here waits without a limit: PCCHECK 1 did, and hung on the first real PC. */
#include <conio.h>
#include <i86.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "hw.h"
#include "regs.h"
#include "protos.h"
#ifndef BUILD
#define BUILD "now"
#endif

/* ------------------------------------------------------------------ the pretend card */
settings_t settings = { 0, 0, 0, 20, 0.0f, 2, 1, 0, 1 };
static u32 total, token, swaps;                                      /* every look finds one more frame shown */
u32 hw_in(int r) {
    switch (r) { case REG_ID: return CARD_ID; case REG_STATUS: return ST_PI_READY | ST_EMPTY | token << 8; case REG_CONSUMED: return total / 4 & 0xffff;
    case REG_SWAPS: return ++swaps & 0xffff; case REG_VERSION: return 2; } return 0xffff; }
void hw_out(int r, u32 v) { if (r == REG_CONTROL) token = v >> 8 & 0xff; }
void through(const void *p, u32 n);  /* reads it, as REP OUTSD does: that is what brings it into the cache */
#pragma aux through = "cld" "rep lodsd" __parm [__esi] [__ecx] __modify [__eax __esi __ecx]
void hw_write(const void *p, u32 n) { total += n; through(p, n); }
void hw_take(u16 *p, u32 n) { (void)p; (void)n; }
u32 hw_seconds(void) { return 0; }
void *hw_alloc(u32 n) { return malloc(n); }
int hw_open(const char *n) { (void)n; return -1; }
int hw_read(int f, void *p, u32 n) { (void)f; (void)p; (void)n; return 0; }
void hw_close(int f) { (void)f; }
void hw_log(const char *t) { printf("driver: %s\n", t); }
int hw_find(void) { return 1; }
int hw_name(char *to, int room) { (void)to; (void)room; return 0; }
int hw_claim(void) { return 1; }
void hw_release(void) { }
int hw_may_use_ports(void) { return 1; }

/* ------------------------------------------------------------------ time */
#define NAME "PCSPEED.TXT"
static FILE *out;
/* Every line is safe on the disk before the next test starts. */
static void say(const char *f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); fflush(stdout); if ((out = fopen(NAME, "a")) != NULL) { va_start(a, f); vfprintf(out, f, a); va_end(a); fclose(out); } }
#define TICKS (*(volatile u32 *)0x46C)
#define SPAN 12                     /* ticks of 54.9 ms: 0.66 seconds a test */
static int edge(void) { u32 t = TICKS, n = 0; while (TICKS == t) { inp(0x61); if (++n > 1500000u) return 0; } return 1; }
static void nothing(int n) { (void)n; }
/* A Pentium counts its own clocks, and in ring 0 also what it waits for: Intel's manual 241430, volume 3, "Model-specific registers".
 * Without that, a test ends on a tick of the PC's clock, and its answer is a whole number of runs: up to 5% out for the longest. */
static int has_tsc, has_counters; static double mhz;
u32 rdtsc_(void);
#pragma aux rdtsc_ = ".586" "rdtsc" __value [__eax] __modify [__edx]
u32 has_cpuid(void);
#pragma aux has_cpuid = "pushfd" "pop eax" "mov edx,eax" "xor eax,200000h" "push eax" "popfd" "pushfd" "pop eax" "xor eax,edx" "and eax,200000h" "push edx" "popfd" __value [__eax] __modify [__edx]
u32 cpu_features(void);
#pragma aux cpu_features = ".586" "mov eax,1" "cpuid" __value [__edx] __modify [__eax __ebx __ecx]
u32 cpu_kind(void);
#pragma aux cpu_kind = ".586" "mov eax,1" "cpuid" __value [__eax] __modify [__ebx __ecx __edx]
u32 cpu_maker(void);
#pragma aux cpu_maker = ".586" "xor eax,eax" "cpuid" __value [__ebx] __modify [__eax __ecx __edx]
u32 ring(void);
#pragma aux ring = "mov eax,cs" "and eax,3" __value [__eax]
void wrmsr_(u32 nr, u32 v);
#pragma aux wrmsr_ = ".586" "xor edx,edx" "wrmsr" __parm [__ecx] [__eax] __modify [__edx]
u32 rdmsr_(u32 nr);
#pragma aux rdmsr_ = ".586" "rdmsr" __parm [__ecx] __value [__eax] __modify [__edx]
static void look_at_processor(void) {
    u32 t, c;
    if (!has_cpuid()) return;
    has_tsc = cpu_features() >> 4 & 1;
    has_counters = has_tsc && (cpu_features() >> 5 & 1) && cpu_maker() == 0x756e6547u && (cpu_kind() >> 8 & 15) == 5 && ring() == 0;
    if (!has_tsc || !edge()) { has_tsc = has_counters = 0; return; }
    t = TICKS; c = rdtsc_(); while (TICKS - t < SPAN) inp(0x61);
    mhz = (rdtsc_() - c) / (SPAN * 54925.4);
}
/* Microseconds for one call of f(n). It is called for a fixed time, so a slow PC takes no longer. */
static double timed(void (*f)(int), int n) {
    u32 t, k = 0, c;
    if (!edge()) return 0;
    t = TICKS; c = has_tsc ? rdtsc_() : 0; do { f(n); k++; } while (TICKS - t < SPAN && k < 100000000u);
    if (has_tsc) return (rdtsc_() - c) / mhz / k;
    return SPAN * 54925.4 / k;
}

void spin_(u32 n);                  /* one clock a turn on a Pentium: DEC and JNZ pair */
#pragma aux spin_ = "again: dec eax" "jnz again" __parm [__eax] __modify [__eax]
static void spin(int n) { spin_((u32)n); }

/* ------------------------------------------------------------------ memory */
static u32 *big;
u32 readall(const u32 *p, u32 lines);
#pragma aux readall = "again: mov eax,[esi]" "add esi,32" "dec ecx" "jnz again" __parm [__esi] [__ecx] __value [__eax] __modify [__esi __ecx]
void fill_(u32 *p, u32 n);
#pragma aux fill_ = "cld" "xor eax,eax" "rep stosd" __parm [__edi] [__ecx] __modify [__eax __edi __ecx]
static void rd(int kb) { readall(big, (u32)kb * 32); }
static void wr(int kb) { fill_(big, (u32)kb * 256); }

/* ------------------------------------------------------------------ the bus */
#ifdef WITH_BUS
void o32(int port, u32 n);
#pragma aux o32 = "xor eax,eax" "again: out dx,eax" "dec ecx" "jnz again" __parm [__edx] [__ecx] __modify [__eax __ecx]
void o16(int port, u32 n);
#pragma aux o16 = "xor eax,eax" "again: out dx,ax" "dec ecx" "jnz again" __parm [__edx] [__ecx] __modify [__eax __ecx]
void o8(int port, u32 n);
#pragma aux o8 = "xor eax,eax" "again: out dx,al" "dec ecx" "jnz again" __parm [__edx] [__ecx] __modify [__eax __ecx]
u32 i16(int port);
#pragma aux i16 = "xor eax,eax" "in ax,dx" __parm [__edx] __value [__eax]
u32 i32(int port);
#pragma aux i32 = "in eax,dx" __parm [__edx] __value [__eax]
void w32(int port, u32 v);
#pragma aux w32 = "out dx,eax" __parm [__edx] [__eax]
static int port;
static void t8(int n) { o8(port, (u32)n); }
static void t16(int n) { o16(port, (u32)n); }
static void t32(int n) { o32(port, (u32)n); }
static void r8(int n) { while (n--) inp(port); }
static void r16(int n) { while (n--) i16(port); }
static u32 pci(int dev, int fn, int reg) { u32 v; w32(0xCF8, 0x80000000u | (u32)dev << 11 | (u32)fn << 8 | (u32)reg); v = i32(0xCFC); w32(0xCF8, 0); return v; }
static int bridge = -1;                 /* Intel's PCI to ISA bridge, if there is one */
static void chipset(void) {
    int d, f; u32 v;
    w32(0xCF8, 0x80000000u); v = i32(0xCF8); w32(0xCF8, 0);
    if (v != 0x80000000u) { say("No PCI bus found\n"); return; }
    for (d = 0; d < 32; d++) for (f = 0; f < 8; f++) {
        u32 id = pci(d, f, 0), cls;
        if (id == 0xffffffffu || !id) { if (!f) break; continue; }
        cls = pci(d, f, 8) >> 8;
        say("  %02d.%d  %04lX:%04lX class %06lX", d, f, id & 0xffff, id >> 16, cls);
        if ((id & 0xffff) == 0x8086 && cls >> 8 == 0x0601) {       /* Intel's PCI to ISA bridges: the forced gap between port cycles, and the bus's clock */
            u32 a = pci(d, f, 0x4C), g8 = a >> 3 & 7, g16 = a & 3; bridge = d << 3 | f;
            /* Intel's data sheet 290550, page 33: 3.5 bus clocks at the least, and what is set here on top */
            say("  ISA bridge, 4C = %02lX: added gap for 8 bits %lu, for 16 bits %lu clocks", a & 255, a & 0x40 ? g8 ? g8 : 8 : 0, a & 4 ? g16 ? g16 : 4 : 0);
        }
        say("\n"); if (!f && !(pci(d, 0, 12) >> 16 & 0x80)) break;
    }
}
static void bus(int try_gap) {
    static const int base[4] = { 0x300, 0x320, 0x340, 0x240 }; int i, k; double b, w, d, cyc, gap;
    for (i = 0; i < 4; i++) { for (k = 0; k < 8 && inp(base[i] + k) == 0xff; k++); if (k == 8) break; }
    if (i == 4) { say("No empty port to time\n"); return; }
    port = base[i];
    say("Port %Xh, empty, so 8-bit. Microseconds:\n", port);
    b = timed(t8, 200) / 200; w = timed(t16, 100) / 100; d = timed(t32, 50) / 50;
    say("  write 1 byte %.3f  2 bytes %.3f  4 bytes %.3f\n", b, w, d);
    say("  read  1 byte %.3f  2 bytes %.3f\n", timed(r8, 200) / 200, timed(r16, 100) / 100);
    /* The pieces of one OUT have no gap between them, so what each extra piece adds is the cycle itself. */
    cyc = (d - w) / 2; gap = b - cyc;
    say("  so one 8-bit cycle %.3f, and between two OUTs %.3f\n", cyc, gap);
    /* Only when asked: the 8-bit gap at its least for two seconds, then back as it was. */
    if (try_gap && bridge >= 0) {
        u32 at = 0x80000000u | (u32)bridge << 8 | 0x4C, was;
        w32(0xCF8, at); was = (u32)inp(0xCFC); outp(0xCFC, (int)(was & ~0x40u));
        b = timed(t8, 200) / 200; d = timed(t32, 50) / 50;
        w32(0xCF8, at); outp(0xCFC, (int)was); k = inp(0xCFC); w32(0xCF8, 0);
        say("  with the least gap: write 1 byte %.3f  4 bytes %.3f  (put back: %s)\n", b, d, (u32)k == was ? "yes" : "NO, restart the PC");
    }
}
#endif

/* ------------------------------------------------------------------ the driver */
#define MESH 40
static GrVertex *src, *hot; static u32 seed = 1; static int draw;
static float rnd(float lo, float hi) { seed = seed * 69069u + 1; return lo + (hi - lo) * (float)(seed >> 8 & 0xffff) / 65536.0f; }
static void corner(GrVertex *v, float x, float y, float w, float s, float t, float shade) {
    memset(v, 0, sizeof *v); v->x = x; v->y = y; v->r = shade; v->g = shade * 0.8f; v->b = shade * 0.5f; v->a = 255; v->ooz = 65535 / w; v->oow = 1 / w;
    v->tmuvtx[0].sow = s / w; v->tmuvtx[0].tow = t / w; v->tmuvtx[0].oow = 1 / w; v->tmuvtx[1].sow = s * 0.25f / w; v->tmuvtx[1].tow = t * 0.25f / w; v->tmuvtx[1].oow = 1 / w;
}
static GrTexInfo tex[4]; static u8 *texels; static u32 pal[4][256];
static int busy; static u32 at;                 /* a game's own work between: it reads so many KB of its data, so ours goes from the cache */
static void take(const GrVertex *s, int n) { if (busy) { readall(big + at, (u32)busy * 32); at = (at + (u32)busy * 256) & 0x3ffff; }
    readall((const u32 *)hot, ((u32)n * sizeof *s + 31) / 32); memcpy(hot, s, (u32)n * sizeof *s); }
/* take() stands for the game writing its corners, and is taken off the result. It reads the place first, so that they are in the cache with our driver and without:
 * a Pentium does not bring in what is only written, and the first tests took the wrong amount off. */
#define TRI(a, b, c) grDrawTriangle(&hot[a], &hot[b], &hot[c])

static void make_mesh(void) { int m, i; for (m = 0; m < MESH; m++) { float ox = rnd(50, 400), oy = rnd(50, 300); for (i = 0; i < 36; i++)
    corner(&src[m * 36 + i], ox + i % 6 * 17 + rnd(-3, 3), oy + i / 6 * 15 + rnd(-3, 3), rnd(20, 40), i % 6 * 40.f, i / 6 * 40.f, rnd(40, 250)); } }
static void mesh(int n) { int m, i, j; for (m = 0; m < n; m++) { take(&src[m * 36], 36); if (draw) for (j = 0; j < 5; j++) for (i = 0; i < 5; i++) { int a = j * 6 + i; TRI(a, a + 1, a + 6); TRI(a + 1, a + 7, a + 6); } } if (draw) grBufferSwap(0); }
static void make_loose(void) { int i; for (i = 0; i < 480; i += 3) { float x = rnd(50, 500), y = rnd(50, 400); int k; for (k = 0; k < 3; k++) corner(&src[i + k], x + rnd(-40, 40), y + rnd(-40, 40), rnd(5, 40), rnd(0, 255), rnd(0, 255), rnd(40, 250)); } }
static void loose(int n) { int i; for (i = 0; i < n; i++) { take(&src[i * 3], 3); if (draw) TRI(0, 1, 2); } if (draw) grBufferSwap(0); }
/* Grey corners with an alpha, as fog makes them in Carmageddon 2, 1/z as in its races, and the same in pieces whose edges have another place in the texture */
static void fogged(GrVertex *v) { v->r = v->g = v->b = (float)(int)rnd(90, 200); v->a = (float)(int)rnd(180, 250); v->ooz = 65646.54f - 3938.8f * v->oow; }
static void make_fogged(void) { int i; make_mesh(); for (i = 0; i < MESH * 36; i++) fogged(&src[i]); }
static void make_pieces(void) { int i, k; for (i = 0; i < 360; i += 4) { static GrVertex g[9]; float x = rnd(50, 500), y = rnd(50, 380), w = rnd(20, 40);
    for (k = 0; k < 9; k++) { corner(&g[k], x + k % 3 * 16 + rnd(-3, 3), y + k / 3 * 16 + rnd(-3, 3), w + k % 3 * 0.7f + k / 3, k % 3 * 40.f, k / 3 * 40.f, 0); fogged(&g[k]); }
    for (k = 0; k < 4; k++) { GrVertex *q = &src[(i + k) * 4]; int a = (k >> 1) * 3 + (k & 1); q[0] = g[a]; q[1] = g[a + 1]; q[2] = g[a + 4]; q[3] = g[a + 3];
        if (k & 1) { q[0].tmuvtx[0].sow += 90 * q[0].oow; q[3].tmuvtx[0].sow += 90 * q[3].oow; } } } }
static void pieces(int n) { int i; for (i = 0; i < n; i++) { take(&src[i * 4], 4); if (draw) { TRI(0, 1, 2); TRI(0, 2, 3); } } if (draw) grBufferSwap(0); }
/* Flat walls of five corners, each with its own texture, as in Quake */
static float far_off;                           /* a level's walls count their texture from the middle of the world */
static void make_walls(void) { static const float px[5] = { 0, 50, 70, 40, -10 }, py[5] = { 0, -5, 30, 60, 40 }; int i, k; for (i = 0; i < 160; i++) { float x = rnd(50, 500), y = rnd(50, 380), s = rnd(-900, 900) + far_off, t = rnd(-900, 900) + far_off;
    for (k = 0; k < 5; k++) corner(&src[i * 5 + k], x + px[k] + rnd(-5, 5), y + py[k] + rnd(-5, 5), rnd(5, 40), s + px[k] * 3, t + py[k] * 3, 255); } }
static void walls(int n) { int i; for (i = 0; i < n; i++) { take(&src[i * 5], 5); if (draw) { grTexSource(0, (u32)(i & 3) * 65536, 3, &tex[0]); grDrawPolygonVertexList(5, hot); } } if (draw) grBufferSwap(0); }
/* Columns one pixel wide, as Blood draws its walls; a palette for every 32 */
static void make_strips(void) { int i; for (i = 0; i < 256; i++) { float x = i * 2 + 20.5f, y = (float)(int)rnd(20, 200) + 0.5f, h = (float)(int)rnd(20, 200), s = rnd(0, 255); int k;
    for (k = 0; k < 4; k++) corner(&src[i * 4 + k], x + (k == 1 || k == 2), y + (k > 1 ? h : 0), 1, s, k > 1 ? h : 0, 255); } }
static void strips(int n) { int i; for (i = 0; i < n; i++) { take(&src[i * 4], 4); if (draw) { if (!(i & 31)) grTexDownloadTable(0, 2, pal[i >> 5 & 3]); TRI(0, 1, 2); TRI(0, 2, 3); } } if (draw) grBufferSwap(0); }
/* Blood itself draws only one triangle for a column, or for a row of a floor */
static void make_lines(int rows) { int i, k; for (i = 0; i < 320; i++) { float at = i + 40.5f, p = 30.5f + i / 9, q = 300.5f - i / 5, x = (float)(i * 2);
    for (k = 0; k < 3; k++) { float over = at + (k == 1), along = (rows ? k : k == 2) ? q : p; corner(&src[i * 3 + k], rows ? along : over, rows ? over : along, 1, k ? 200.f : 10.f, x, 255); } } }
static void columns(int n) { int i; for (i = 0; i < n; i++) { take(&src[i * 3], 3); if (draw) { if (!(i & 31)) grTexDownloadTable(0, 2, pal[i >> 5 & 3]); TRI(0, 1, 2); } } if (draw) grBufferSwap(0); }
static void away(int n) { int i; for (i = 0; i < n; i++) { take(&src[i * 3], 3); if (draw) { TRI(0, 1, 2); TRI(0, 2, 1); } } }                /* one of the two faces away */
static void same_state(int n) { while (n--) { grTexSource(0, 0, 3, &tex[0]); grTexClampMode(0, 0, 0); grTexFilterMode(0, 1, 1); grAlphaBlendFunction(4, 0, 4, 0); grDepthMask(1); grConstantColorValue(0xffffffff); grCullMode(1); TRI(0, 1, 2); } }
static void one_tri(int n) { while (n--) TRI(0, 1, 2); }
static void palette(int n) { while (n--) { grTexDownloadTable(0, 2, pal[n & 3]); TRI(0, 1, 2); } }
static void same_texture(int n) { while (n--) grTexDownloadMipMap(0, 0, 3, &tex[0]); }
static void new_texture(int n) { while (n--) grTexDownloadMipMap(0, 0, 3, &tex[n & 1]); }
static void frame(int n) { while (n--) { grBufferClear(0, 0, 65535); grBufferSwap(0); } }

/* What the processor did, for one of each: two things at a time, four runs each, with and without our driver. */
static const struct { u8 what; const char *name; } event[16] = { { 0x16, "instr" }, { 0x17, "paired" }, { 0x03, "read miss" }, { 0x04, "write miss" }, { 0x0E, "code miss" },
    { 0x0B, "misaligned" }, { 0x1A, "clk wait read" }, { 0x19, "clk wait write" }, { 0x1F, "clk addr" }, { 0x15, "flushes" },
    { 0x32, "clk float" }, { 0x30, "clk page table" }, { 0x33, "clk no instr" }, { 0x0A, "bank conflict" }, { 0x35, "wrong guess" }, { 0x1B, "clk write owned" } };      /* the last six: with MMX only */
static void counts(void (*f)(int), int n, int each) {
    int i, j, last = (cpu_kind() >> 4 & 15) == 4 ? 16 : 10; double got[2];
    if (!has_counters) return;
    say("    ");
    for (i = 0; i < last; i += 2) {
        got[0] = got[1] = 0;
        for (draw = 0; draw < 2; draw++) {
            f(n);
            wrmsr_(0x11, 0); wrmsr_(0x12, 0); wrmsr_(0x13, 0);
            wrmsr_(0x11, 0x00c000c0u | (u32)event[i + 1].what << 16 | event[i].what);            /* in every ring: 3 << 6 */
            for (j = 0; j < 4; j++) f(n);
            wrmsr_(0x11, 0);
            if (draw) { got[0] += rdmsr_(0x12); got[1] += rdmsr_(0x13); } else { got[0] -= rdmsr_(0x12); got[1] -= rdmsr_(0x13); }
        }
        say("%s %.1f, %s %.1f%s", event[i].name, got[0] / 4 / each, event[i + 1].name, got[1] / 4 / each, i + 2 == last ? "\n" : i == 4 || i == 10 ? ",\n    " : ", ");
    }
}
static void result(const char *name, void (*f)(int), int n, int each, const char *of) {
    double with, less; u32 b;
    draw = 0; less = timed(f, n);
    draw = 1; f(n); b = total; f(n); b = total - b; with = timed(f, n);
    say("  %-34s %7.0f clocks  %7.2f us  %6.1f bytes  a %s\n", name, (with - less) / each * mhz, (with - less) / each, b * 4.0 / each, of);
    counts(f, n, each);
}
static void result0(const char *name, void (*f)(int), int n, double less, const char *of) {
    double with; u32 b; f(n); b = total; f(n); b = total - b; with = timed(f, n) / n;
    say("  %-34s %7.0f clocks  %7.2f us  %6.1f bytes  a %s\n", name, (with - less) * mhz, with - less, b * 4.0 / n, of);
}

/* What a line costs that is not in the cache, by how long after reading it we write to it. An answer is for one line of 32 bytes. */
#define LINES 4096
#define FILL8 "mov [esi],eax" "mov [esi+4],eax" "mov [esi+8],eax" "mov [esi+12],eax" "mov [esi+16],eax" "mov [esi+20],eax" "mov [esi+24],eax" "mov [esi+28],eax"
#define NEXT "add esi,32" "dec ecx" "jnz again"
void l_write(u32 *p, u32 n);
#pragma aux l_write = "again:" FILL8 NEXT __parm [__esi] [__ecx] __modify [__eax __esi __ecx]
void l_read(u32 *p, u32 n);
#pragma aux l_read = "again: mov eax,[esi]" NEXT __parm [__esi] [__ecx] __modify [__eax __esi __ecx]
void l_both(u32 *p, u32 n);
#pragma aux l_both = "again: mov eax,[esi]" FILL8 NEXT __parm [__esi] [__ecx] __modify [__eax __esi __ecx]
void l_wait(u32 *p, u32 n);
#pragma aux l_wait = "again: mov eax,[esi]" "mov edx,40" "w: dec edx" "jnz w" FILL8 NEXT __parm [__esi] [__ecx] __modify [__eax __edx __esi __ecx]
void l_ahead(u32 *p, u32 n);
#pragma aux l_ahead = "again: mov eax,[esi+32]" FILL8 NEXT __parm [__esi] [__ecx] __modify [__eax __esi __ecx]
static void lab(int n) { u32 *p = big; if (!draw) return;
    switch (n) { case 0: l_write(p, LINES); break; case 1: l_read(p, LINES); break; case 2: l_both(p, LINES); break; case 3: l_wait(p, LINES); break; case 4: l_ahead(p, LINES); break; } }

int main(int argc, char **argv) {
    int i, k; double one, line; char *all = (char *)malloc((4u << 20) + 32768 + MESH * 36 * sizeof *src + 4096 + 32);
    /* at the start of a cache line, in every version of this program */
    big = (u32 *)(((u32)all + 31) & ~31u); texels = (u8 *)big + (4u << 20); hot = (GrVertex *)(texels + 32768); src = (GrVertex *)((char *)hot + 4096);
    if (!all) { printf("Needs 5 MB of memory\n"); return 1; }
    memset(big, 0, 4u << 20);
    say("\nPCSPEED 3, driver: %s\n", BUILD);
    if (!edge() || !edge()) { say("The PC's clock stands still: nothing can be timed\n"); return 1; }
    look_at_processor(); timed(nothing, 0); if (!has_tsc) mhz = 100000 / timed(spin, 100000);
    say(has_tsc ? "Processor %.1f MHz%s\n" : "Processor about %.0f MHz, if it is a Pentium%s\n", mhz, has_counters ? ", with its counters" : "");
#ifdef WITH_BUS
    say("PCI:\n"); chipset(); bus(argc > 1 && !stricmp(argv[1], "GAP"));
#endif
    say("Memory, microseconds for 32 bytes (clocks):\n");
    for (i = 8; i <= 4096; i = i == 8 ? 128 : i == 128 ? 1024 : i * 4) { one = timed(rd, i) / (i * 32); line = timed(wr, i) / (i * 32); say("  within %4d KB: read %.3f (%.0f)  write %.3f (%.0f)\n", i, one, one * mhz, line, line * mhz); }
    (void)argc; (void)argv;

    if (has_counters) {
        static const char *const what[5] = { "written only", "read only", "read, then written at once", "read, 40 clocks, then written", "the next one read first" };
        say("A line that is not in the cache:\n"); draw = 1;
        for (i = 0; i < 5; i++) { one = timed(lab, i) / LINES; say("  %-34s %7.1f clocks\n", what[i], one * mhz); counts(lab, i, LINES); }
    }
    for (i = 0; i < 32768; i++) texels[i] = (u8)rnd(0, 255);
    for (k = 0; k < 4; k++) for (i = 0; i < 256; i++) pal[k][i] = (u32)i * (k + 1) * 0x010203u & 0xffffff;
    for (i = 0; i < 4; i++) { tex[i].smallLod = 8; tex[i].largeLod = 2; tex[i].aspectRatio = 3; tex[i].format = 5; tex[i].data = texels + i * 6000; }
    grGlideInit(); grSstSelect(0);
    if (!grSstWinOpen(0, 7, 0, 0, 0, 2, 1)) { say("The driver did not start\n"); return 1; }
    guColorCombineFunction(4); grDepthBufferMode(1); grDepthMask(1); grTexDownloadTable(0, 2, pal[0]);
    for (i = 0; i < 4; i++) grTexDownloadMipMap(0, (u32)i * 65536, 3, &tex[i]);
    grTexSource(0, 0, 3, &tex[0]);
    say("Our driver, without waiting for the bus:\n");
    make_mesh();   result("joined triangles", mesh, 20, 1000, "triangle");
    make_loose();  result("loose triangles", loose, 160, 160, "triangle"); grCullMode(1); result("a pair, one facing away (culled)", away, 160, 160, "pair"); grCullMode(0);
    make_walls();  result("walls, five corners, a texture each", walls, 160, 160, "wall");
    grTexCombine(0, 3, 1, 3, 1, 0, 0); grTexCombine(1, 1, 0, 1, 0, 0, 0); grHints(0, 16); grTexSource(1, 0, 3, &tex[1]);
    result("the same with a light map", walls, 160, 160, "wall");
    busy = 8;  result("and 8 KB of the game's data between", walls, 160, 160, "wall");
    busy = 16; result("and 16 KB", walls, 160, 160, "wall"); busy = 0;
    grHints(0, 0); grTexCombine(0, 1, 0, 1, 0, 0, 0); grDepthBufferMode(0);
    make_strips(); result("one-pixel columns, 8 palettes", strips, 256, 256, "column");
    busy = 4;  result("and 4 KB of the game's data between", strips, 256, 256, "column"); busy = 0;
    make_lines(0); result("Blood's columns", columns, 320, 320, "column"); make_lines(1); result("Blood's rows of a floor", columns, 320, 320, "row");
    make_loose(); take(src, 3); grCullMode(0); one = timed(one_tri, 200) / 200;
    say("  %-34s %7.0f clocks  %7.2f us\n", "the same triangle again", one * mhz, one);
    result0("seven settings, none changed", same_state, 100, one, "set");
    result0("a palette the Pi knows already", palette, 20, one, "palette");
    result0("a 64x64 texture, the same one", same_texture, 10, 0, "texture");
    result0("a 64x64 texture, another one", new_texture, 10, 0, "texture");
    result0("clear and swap", frame, 100, 0, "frame");
    grTexCombine(0, 3, 1, 3, 1, 0, 0); grHints(0, 16); grDepthBufferMode(1); grCullMode(0); grTexClampMode(0, 0, 0); grTexClampMode(1, 0, 0);    /* 0 = repeat */
    far_off = 0; make_walls();     result("walls with a light map, repeated", walls, 160, 160, "wall");
    far_off = 20000; make_walls(); result("the same, with s and t far from 0", walls, 160, 160, "wall");
    /* the kinds of depth that games use */
    grHints(0, 0); grTexCombine(0, 1, 0, 1, 0, 0, 0); grTexSource(0, 0, 3, &tex[0]);
    for (k = 0; k < 3; k++) {
        static const char *const kind[3] = { "depth from 1/w", "z-buffer", "z-buffer and fog" }; char t[40];
        grDepthBufferMode(k ? 1 : 2); grHints(0, k == 2 ? HINT_W_DIFF_TMU0 : 0); grFogMode(k == 2 ? 2 : 0);
        guColorCombineFunction(4); guAlphaSource(0); make_fogged(); sprintf(t, "%s: mesh", kind[k]); result(t, mesh, 20, 1000, "triangle");
        guColorCombineFunction(6); guAlphaSource(1); sprintf(t, "%s: shaded", kind[k]); result(t, mesh, 20, 1000, "triangle");
        make_pieces(); sprintf(t, "%s: pieces", kind[k]); result(t, pieces, 360, 720, "triangle");
    }
    grGlideShutdown();
    say("Done\n");
    return 0;
}
