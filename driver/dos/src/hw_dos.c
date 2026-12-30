/* DOS side: clock, files, memory. No C library: a DOS/4G DLL gets no start-up code. */
#include "drv.h"
#include "ports.h"

/* DOS calls through the extender, with flat pointers in EDX. Return -1 on error. */
int dos3(u32 ax, u32 bx, u32 cx, const void *dx);
#pragma aux dos3 = "int 21h" "jnc ok" "mov eax,-1" "ok:" __parm [__eax] [__ebx] [__ecx] [__edx] __value [__eax]
u32 dpmi_alloc(u32 bx, u32 cx);
#pragma aux dpmi_alloc = "push edi" "push esi" "mov eax,0501h" "int 31h" "jc bad" "shl ebx,16" "mov bx,cx" "mov eax,ebx" "jmp done" "bad: xor eax,eax" "done: pop esi" "pop edi" \
    __parm [__ebx] [__ecx] __value [__eax] __modify [__ebx __ecx __edx]

/* The program's name is at the end of its environment, which is another segment. A selector that is not what we think must not stop
 * the game, so the processor is asked first how far it may be read: 0 = not at all. */
u32 psp_sel(void);
#pragma aux psp_sel = "mov ah,62h" "int 21h" "movzx eax,bx" __value [__eax] __modify [__ebx]
u32 readable(u32 sel);
#pragma aux readable = "xor edx,edx" "verr ax" "jnz no" "lsl edx,eax" "no: mov eax,edx" __parm [__eax] __value [__eax] __modify [__edx]
u32 far8(u32 sel, u32 at);
#pragma aux far8 = "push fs" "mov fs,ax" "movzx eax,byte ptr fs:[edx]" "pop fs" __parm [__eax] [__edx] __value [__eax]
int hw_name(char *to, int room) {
    u32 psp = psp_sel(), env, end, i = 0; int n = 0;
    if (readable(psp) < 0x2D) return 0;
    env = far8(psp, 0x2C) | far8(psp, 0x2D) << 8; end = readable(env);
    if (end > 32767) end = 32767;
    while (i + 1 < end && (far8(env, i) || far8(env, i + 1))) i++;      /* strings, an empty one, a count, then the name */
    for (i += 4; i <= end && n < room; i++, n++) { u32 c = far8(env, i); if (!c) return n; if (c < 32 || c > 126) return 0; to[n] = (char)c; }
    return 0;
}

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

int  hw_may_use_ports(void) { return 1; }
/* Only one program runs at a time. */
int  hw_claim(void) { return 1; }
void hw_release(void) { }

/* The extender calls this when it loads the file. There is nothing to do yet. */
int __DLLstart_(void) { return 1; }
