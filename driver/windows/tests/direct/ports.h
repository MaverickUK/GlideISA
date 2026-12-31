/* Instead of driver/dos/src/ports.h, for "make direct": calls the virtual card (card.c) as a function. No real port is touched, so it also works where
   Wine cannot catch port instructions, such as in a PC emulated on a Mac. Never for a real card. */
#ifndef PORTS_H
#define PORTS_H
#ifndef _INC_WINDOWS                   /* hw_win.c has them from there */
__declspec(dllimport) void *__stdcall LoadLibraryA(const char *name);
__declspec(dllimport) void *__stdcall GetProcAddress(void *dll, const char *name);
#endif
typedef u32 (__stdcall *card_in_t)(u32 port, int size);
typedef void (__stdcall *card_out_t)(u32 port, const void *from, u32 n, int size);
static card_in_t card_in; static card_out_t card_out;
static void card_find(void) { void *d = (void *)LoadLibraryA("card.dll"); card_in = (card_in_t)GetProcAddress(d, "_card_in@8"); card_out = (card_out_t)GetProcAddress(d, "_card_out@16"); }
static u32  inw_(int port) { if (!card_in) card_find(); return card_in((u32)port, 2); }
static u32  inb_(int port) { if (!card_in) card_find(); return card_in((u32)port, 1); }
static void outb_(int port, u32 v) { if (!card_out) card_find(); card_out((u32)port, &v, 1, 1); }
static void outw_(int port, u32 v) { if (!card_out) card_find(); card_out((u32)port, &v, 1, 2); }
static void outsd_(int port, const void *p, u32 n) { if (!card_out) card_find(); card_out((u32)port, p, n, 4); }
static void insw_(int port, void *p, u32 n) { u16 *q = (u16 *)p; while (n--) *q++ = (u16)inw_(port); }
#endif
