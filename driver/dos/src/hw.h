/* The few things that differ between DOS, Windows and the test program on a PC. */
#ifndef HW_H
#define HW_H
#include "glide2x.h"
#include <stddef.h>

int   hw_find(void);                           /* reads the settings, looks for the card. 1 = found */
u32   hw_in(int reg);
void  hw_out(int reg, u32 v);
void  hw_write(const void *p, u32 dwords);     /* to the stream port, no checks */
void  hw_take(u16 *p, u32 n);                  /* 16-bit words of the picture coming back, no checks */
u32   hw_seconds(void);                        /* time of day; the BIOS tick is no use, as games speed it up */
void *hw_alloc(u32 bytes);                     /* never freed: the system does that when the game ends */
int   hw_claim(void);                          /* 0 = another program is using the card */
void  hw_release(void);
int   hw_may_use_ports(void);
int   hw_open(const char *name);               /* read only; -1 = failed */
int   hw_read(int file, void *p, u32 bytes);
void  hw_close(int file);
int   hw_name(char *to, int room);             /* the running program's file name, perhaps with its folder, no zero at the end. Its length, 0 = not known */
void  hw_log(const char *text);                /* GLIDEISA.LOG */

typedef struct { int port, rush, log, wait; float gamma; int tmus, readback; u32 look, intro, speed, shapes; } settings_t;   /* look: GS_LOOK bits. intro, speed: the values of GS_INTRO and GS_SPEED, 0 = none */
extern settings_t settings;

/* float to int, rounded to nearest. The compiler's own conversion calls a library routine. */
#ifdef __WATCOMC__
int f2i(float f);
#pragma aux f2i = "sub esp,4" "fistp dword ptr [esp]" "pop eax" __parm [__8087] __value [__eax] __modify [__8087]
#else
#include <math.h>
static inline int f2i(float f) { return (int)lrintf(f); }
#endif
#endif
