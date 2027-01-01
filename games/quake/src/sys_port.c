/* System parts for DOS (Open Watcom) and for a PC test build. For id's Quake source, so GPL-2.0-or-later. */
#include "quakedef.h"
#include "port.h"
#include <errno.h>
#include <time.h>

#define MAX_HANDLES 10
static FILE *files[MAX_HANDLES];
qboolean isDedicated;
int port_max_frames, port_shots[16], port_nshots;

int Sys_FileOpenRead(char *path, int *h) {
	int i, n; FILE *f;
	for (i = 1; i < MAX_HANDLES && files[i]; i++) {}
	if (i == MAX_HANDLES) Sys_Error("out of handles");
	f = fopen(path, "rb"); *h = -1; if (!f) return -1;
	fseek(f, 0, SEEK_END); n = ftell(f); fseek(f, 0, SEEK_SET); files[i] = f; *h = i; return n;
}
int Sys_FileOpenWrite(char *path) {
	int i;
	for (i = 1; i < MAX_HANDLES && files[i]; i++) {}
	if (i == MAX_HANDLES) Sys_Error("out of handles");
	files[i] = fopen(path, "wb"); if (!files[i]) Sys_Error("cannot write %s: %s", path, strerror(errno));
	return i;
}
void Sys_FileClose(int h) { fclose(files[h]); files[h] = NULL; }
void Sys_FileSeek(int h, int p) { fseek(files[h], p, SEEK_SET); }
int Sys_FileRead(int h, void *d, int n) { return fread(d, 1, n, files[h]); }
int Sys_FileWrite(int h, void *d, int n) { return fwrite(d, 1, n, files[h]); }
int Sys_FileTime(char *path) { FILE *f = fopen(path, "rb"); if (f) { fclose(f); return 1; } return -1; }
void Sys_mkdir(char *path) {}
void Sys_MakeCodeWriteable(unsigned long a, unsigned long n) {}
void Sys_DebugLog(char *file, char *fmt, ...) {}
void Sys_Sleep(void) {}
char *Sys_ConsoleInput(void) { return NULL; }
void Sys_HighFPPrecision(void) {}
void Sys_LowFPPrecision(void) {}
void Sys_SetFPCW(void) {}

static FILE *logfile;
void Sys_Printf(char *fmt, ...) { va_list a; if (!logfile) logfile = fopen("QUAKE.LOG", "w"); if (!logfile) return; va_start(a, fmt); vfprintf(logfile, fmt, a); va_end(a); fflush(logfile); }

#ifdef __WATCOMC__
#include <conio.h>
#include <dos.h>
#include <i86.h>
/* The timer chip, read directly: the BIOS clock ticks only 18 times a second. */
/* Can the extender give this much now? Asked in the way our driver gets its own memory, and given back. */
static int room(unsigned mb) {
	union REGS r; unsigned n = mb << 20, si, di;
	memset(&r, 0, sizeof r); r.w.ax = 0x501; r.w.bx = n >> 16; r.w.cx = n & 0xffff; int386(0x31, &r, &r); if (r.w.cflag & INTR_CF) return 0;
	si = r.w.si; di = r.w.di; memset(&r, 0, sizeof r); r.w.ax = 0x502; r.w.si = si; r.w.di = di; int386(0x31, &r, &r); return 1;
}
static double now(void) {
	static double base; static unsigned long last, first; unsigned long t; unsigned c;
	_disable(); t = *(volatile unsigned long *)0x46C; outp(0x43, 0); c = inp(0x40); c |= inp(0x40) << 8;
	outp(0x20, 0x0a); if ((inp(0x20) & 1) && c > 0x8000) t++;      /* a tick is waiting to be counted */
	_enable();
	if (!first) first = last = t;
	if (t < last) base += 0x1800B0; last = t;
	return (base + (t - first) + (65536 - c) / 65536.0) / 18.2065;
}
static unsigned char keyq[64]; static volatile int khead, ktail;
static void (__interrupt __far *old_kbd)(void);
static void __interrupt __far kbd(void) { keyq[khead++ & 63] = inp(0x60); outp(0x20, 0x20); }
static const unsigned char scan[128] = { 0, 27, '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', '-', '=', K_BACKSPACE, 9, 'q', 'w', 'e', 'r', 't', 'y', 'u', 'i', 'o', 'p', '[', ']', 13, K_CTRL,
	'a', 's', 'd', 'f', 'g', 'h', 'j', 'k', 'l', ';', '\'', '`', K_SHIFT, '\\', 'z', 'x', 'c', 'v', 'b', 'n', 'm', ',', '.', '/', K_SHIFT, '*', K_ALT, ' ', 0,
	K_F1, K_F2, K_F3, K_F4, K_F5, K_F6, K_F7, K_F8, K_F9, K_F10, 0, 0, K_HOME, K_UPARROW, K_PGUP, '-', K_LEFTARROW, '5', K_RIGHTARROW, '+', K_END, K_DOWNARROW, K_PGDN, K_INS, K_DEL, 0, 0, 0, K_F11, K_F12 };
void Sys_SendKeyEvents(void) { while (ktail != khead) { unsigned char c = keyq[ktail++ & 63]; int k = scan[c & 127]; if (c != 0xe0 && k) Key_Event(k, !(c & 128)); } }
static void hook(void) { outp(0x43, 0x34); outp(0x40, 0); outp(0x40, 0); old_kbd = _dos_getvect(9); _dos_setvect(9, kbd); }
static void unhook(void) { if (old_kbd) { _dos_setvect(9, old_kbd); old_kbd = 0; } }
#else
static int room(unsigned mb) { return 1; }
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }
void Sys_SendKeyEvents(void) {}
static void hook(void) {}
static void unhook(void) {}
#endif
double Sys_FloatTime(void) { static double start; if (!start) start = now() - 1; return now() - start; }

void Sys_Quit(void) { Host_Shutdown(); unhook(); exit(0); }
void Sys_Error(char *error, ...) {
	va_list a; char t[1024];
	va_start(a, error); vsprintf(t, error, a); va_end(a);
	Host_Shutdown(); unhook(); printf("Error: %s\n", t); Sys_Printf("Error: %s\n", t); exit(1);
}

/* Which frame of a timed demo, or of a level with -play, is being drawn: the same in the software and Glide versions. */
static int play, play_start;
int port_demo_frame(void) {
	if (play) { if (cls.signon != SIGNONS || !sv.active) return -1; if (!play_start) play_start = host_framecount; return host_framecount - play_start; }
	return cls.timedemo && cls.td_startframe >= 0 && cls.signon == SIGNONS ? host_framecount - cls.td_startframe : -1;
}

int main(int argc, char **argv) {
	static quakeparms_t p; double t, old; int i, was = 0, seen = 0, last = 0;
	p.memsize = 16 * 1024 * 1024; p.basedir = ".";
	COM_InitArgv(argc, argv); p.argc = com_argc; p.argv = com_argv;
	/* The textures and the shapes the Pi remembers are kept outside this memory, and so are the driver's pictures: 8 MB has to stay free for them. */
	if ((i = COM_CheckParm("-mem")) != 0) p.memsize = Q_atoi(com_argv[i + 1]) * 1024 * 1024;
	else for (i = 16; i >= 8; i--) if (p.memsize = i * 1024 * 1024, room(i + 8)) break;
	if ((i = COM_CheckParm("-frames")) != 0) port_max_frames = Q_atoi(com_argv[i + 1]);
	if ((i = COM_CheckParm("-shots")) != 0) while (++i < com_argc && com_argv[i][0] >= '0' && com_argv[i][0] <= '9' && port_nshots < 16) port_shots[port_nshots++] = Q_atoi(com_argv[i]);
	play = COM_CheckParm("-play") != 0;
	p.membase = malloc(p.memsize); Sys_Printf("Memory: %d MB\n", p.memsize >> 20); if (!p.membase) { printf("Not enough memory: Quake needs 8 MB, and 8 more for its textures\n"); return 1; }
	hook(); Host_Init(&p); old = Sys_FloatTime() - 0.1;
	for (;;) {
		t = Sys_FloatTime(); Host_Frame(t - old); old = t;
		if (cls.timedemo && port_demo_frame() > 0) was = 1;
		if (!cls.timedemo && !play && (seen || cls.signon == SIGNONS) && host_framecount != last && ++seen >= port_max_frames && port_max_frames) Sys_Quit();      /* demos one after the other, a game, or the console after either */
		last = host_framecount;
		if (port_max_frames && ((was && !cls.timedemo) || port_demo_frame() >= port_max_frames)) Sys_Quit();
	}
}
