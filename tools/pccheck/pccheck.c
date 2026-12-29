/* PCCHECK.COM: what is in this PC, and is there room for the Glide ISA card? For plain DOS on any PC. It only reads. Writes PCCHECK.TXT. */
#include <conio.h>
#include <dos.h>
#include <i86.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef unsigned long u32; typedef unsigned short u16;
static FILE *out;
static void say(const char *f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); if (out) { va_start(a, f); vfprintf(out, f, a); va_end(a); } }

/* 0: older than a 386, 3: 386, 4: 486 without CPUID, 5: has CPUID */
extern int cpu_kind(void);
#pragma aux cpu_kind = ".386" \
    "pushf" "pop ax" "mov cx,ax" "or ax,7000h" "push ax" "popf" "pushf" "pop ax" "push cx" "popf" "and ax,7000h" "jz old" \
    "pushfd" "pop eax" "mov ecx,eax" "xor eax,40000h" "push eax" "popfd" "pushfd" "pop eax" "xor eax,ecx" "push ecx" "popfd" "test eax,40000h" "mov ax,3" "jz done" \
    "pushfd" "pop eax" "mov ecx,eax" "xor eax,200000h" "push eax" "popfd" "pushfd" "pop eax" "xor eax,ecx" "test eax,200000h" "mov ax,4" "jz done" "mov ax,5" "jmp done" \
    "old: xor ax,ax" "done:" value [ax] modify [cx];
extern void cpuid(u32 leaf, u32 __near *r);
#pragma aux cpuid = ".386" "shl edx,16" "mov dx,ax" "mov eax,edx" "db 0Fh,0A2h" "mov [si],eax" "mov [si+4],ebx" "mov [si+8],edx" "mov [si+12],ecx" parm [dx ax] [si] modify [ax bx cx dx];
extern u32 tsc(void);
#pragma aux tsc = ".386" "db 0Fh,31h" "mov edx,eax" "shr edx,16" value [dx ax] modify [ax dx];
static u32 ticks(void) { return *(volatile u32 __far *)MK_FP(0x40, 0x6C); }
static void edge(void) { u32 t = ticks(); while (ticks() == t); }

static u32 memory_kb(void) {
    union REGS r; u16 a, b;
    memset(&r, 0, sizeof r); r.x.ax = 0xE801; int86(0x15, &r, &r);
    if (!r.x.cflag) { a = r.x.ax ? r.x.ax : r.x.cx; b = r.x.ax ? r.x.bx : r.x.dx; if (a) return 1024UL + a + b * 64UL; }
    outp(0x70, 0x31); a = inp(0x71); outp(0x70, 0x30); return 1024UL + (a << 8 | inp(0x71));
}
/* Does anything answer at these 32 ports? An empty address gives FF. Only the first 8 are read: some cards act on a read higher up. */
static int empty(u16 base) { int i; for (i = 0; i < 8; i++) if (inp(base + i) != 0xff) return 0; return 1; }

int main(void) {
    static const u16 base[4] = { 0x300, 0x320, 0x340, 0x240 }; static const char *jumper[4] = { "the card's first choice", "move the jumper", "move the jumper", "move the jumper" };
    u32 r[4], id[4], kb, hz = 0, n, t; int kind = cpu_kind(), i, fam = kind, mmx = 0, rd = 0; char name[13]; u16 ver; union REGS g;
    out = fopen("PCCHECK.TXT", "w"); say("PCCHECK 1, for the Glide ISA card\n\n");
    if (kind == 5) {
        cpuid(0, id); memcpy(name, id + 1, 12); name[12] = 0; cpuid(1, r); fam = (int)(r[0] >> 8 & 15); mmx = r[2] >> 23 & 1; rd = r[2] >> 4 & 1;
        if (rd) { edge(); t = tsc(); for (n = 0; n < 9; n++) edge(); hz = (tsc() - t) / 9; hz = hz / 1000 * 18207 / 1000000UL; }
        say("Processor     %s, family %d model %d step %d", name, fam, (int)(r[0] >> 4 & 15), (int)(r[0] & 15)); if (hz) say(", about %lu MHz", hz); say("\nMMX           %s\n", mmx ? "yes" : "no");
    } else say("Processor     %s\n", kind == 4 ? "a 486" : kind == 3 ? "a 386" : "older than a 386");
    kb = memory_kb(); say("Memory        about %lu MB\n", (kb + 512) / 1024);
    memset(&g, 0, sizeof g); g.x.ax = 0x3306; int86(0x21, &g, &g); ver = g.x.bx; if ((ver & 255) < 5) ver = (u16)(_osmajor | _osminor << 8); say("DOS           %d.%02d%s\n", ver & 255, ver >> 8, (ver & 255) == 7 ? (ver >> 8) < 10 ? " (Windows 95)" : " (Windows 95 OSR2 or 98)" : "");
    memset(&g, 0, sizeof g); g.x.ax = 0x1600; int86(0x2f, &g, &g); if (g.h.al && g.h.al != 0x80) say("              Windows is running. Restart in MS-DOS mode for a sure answer\n");
    say("\nAddresses the card can use:\n"); n = 0;
    for (i = 0; i < 4; i++) { int e = empty(base[i]); n += e; say("  %Xh  %s\n", base[i], e ? jumper[i] : "TAKEN: another card answers here"); if (!e) say("        first ports: %02X %02X %02X %02X\n", inp(base[i]), inp(base[i] + 1), inp(base[i] + 2), inp(base[i] + 3)); }
    if (kind >= 4) {        /* one read from an empty port is one 8-bit ISA cycle. Timed over half a second */
        u32 c = 0; for (i = 0; i < 4 && !empty(base[i]); i++); if (i == 4) i = 0;
        edge(); t = ticks(); while (ticks() - t < 9) { int k; for (k = 0; k < 100; k++) inp(base[i]); c++; }
        say("\nA read from an empty ISA port takes %lu.%02lu microseconds\n", 494250UL / c / 100, 494250UL / c % 100);
    }
    say("\n%s\n", fam < 4 || kind < 4 ? "This PC is too slow for the card." : !n ? "No free address. Take a card out or move its address." : fam == 4 ? "There is room for the card. A 486 will be slow in 3D games." : "There is room for the card.");
    if (out) { fclose(out); printf("Saved as PCCHECK.TXT\n"); }
    return 0;
}
