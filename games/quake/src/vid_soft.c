/* Video for software Quake: 320x200 on plain VGA. For id's Quake source, so GPL-2.0-or-later. */
#include "quakedef.h"
#include "d_local.h"
#include "port.h"
#define W 320
#define H 200
viddef_t vid; unsigned short d_8to16table[256]; unsigned d_8to24table[256];
void (*vid_menudrawfn)(void); void (*vid_menukeyfn)(int key);
static byte buffer[W * H], pal[768]; static short zbuffer[W * H]; static byte *cache;
#ifdef __WATCOMC__
#include <conio.h>
#include <i86.h>
static void mode(int m) { union REGS r; memset(&r, 0, sizeof r); r.w.ax = m; int386(0x10, &r, &r); }
static void show_palette(void) { int i; outp(0x3c8, 0); for (i = 0; i < 768; i++) outp(0x3c9, pal[i] >> 2); }
static void show(void) { memcpy((void *)0xA0000, buffer, W * H); }
#else
static void mode(int m) {}
static void show_palette(void) {}
static void show(void) {}
#endif
void VID_SetPalette(unsigned char *p) { memcpy(pal, p, 768); show_palette(); }
void VID_ShiftPalette(unsigned char *p) { VID_SetPalette(p); }
void VID_HandlePause(qboolean p) {}
void VID_Init(unsigned char *p) {
	int n = D_SurfaceCacheForRes(W, H);
	vid.maxwarpwidth = vid.width = vid.conwidth = W; vid.maxwarpheight = vid.height = vid.conheight = H;
	vid.aspect = ((float)H / W) * (320.0f / 240.0f); vid.numpages = 1; vid.colormap = host_colormap; vid.fullbright = 256 - LittleLong(*((int *)vid.colormap + 2048));
	vid.buffer = vid.conbuffer = vid.direct = buffer; vid.rowbytes = vid.conrowbytes = W;
	d_pzbuffer = zbuffer; cache = malloc(n); if (!cache) Sys_Error("no memory for surfaces"); D_InitCaches(cache, n);
	mode(0x13); VID_SetPalette(p);
}
void VID_Shutdown(void) { mode(3); }
void VID_Update(vrect_t *r) {
	int i, k, f = port_demo_frame();
	show();
	for (i = 0; i < port_nshots; i++) if (port_shots[i] == f) {
		char n[20]; FILE *o; sprintf(n, "S%d.PPM", f); o = fopen(n, "wb"); if (!o) continue;
		fprintf(o, "P6\n%d %d\n255\n", W, H); for (k = 0; k < W * H; k++) fwrite(pal + buffer[k] * 3, 1, 3, o); fclose(o);
		Sys_Printf("shot %d\n", f);
	}
}
void D_BeginDirectRect(int x, int y, byte *p, int w, int h) {}
void D_EndDirectRect(int x, int y, int w, int h) {}
