/* Video for GLQuake over minigl.c. For id's Quake source, so GPL-2.0-or-later. */
#include "quakedef.h"
#include "port.h"
viddef_t vid;
unsigned short d_8to16table[256]; unsigned d_8to24table[256]; unsigned char d_15to8table[65536];
int texture_extension_number = 1, texture_mode = GL_LINEAR; float gldepthmin, gldepthmax;
cvar_t gl_ztrick = {"gl_ztrick", "0"}, vid_interval = {"vid_interval", "0", true};
const char *gl_vendor, *gl_renderer, *gl_version, *gl_extensions;
qboolean gl_mtexable = false, isPermedia = false;
void (*vid_menudrawfn)(void); void (*vid_menukeyfn)(int key);
lpMTexFUNC qglMTexCoord2fSGIS; lpSelTexFUNC qglSelectTextureSGIS;
static unsigned long swaps;

void VID_SetPalette(unsigned char *p) {
	int i;
	for (i = 0; i < 256; i++) d_8to24table[i] = 255u << 24 | p[i * 3] | p[i * 3 + 1] << 8 | (unsigned)p[i * 3 + 2] << 16;
	/* Nearest palette entry for every 15-bit colour: Quake shrinks textures with it. */
	for (i = 0; i < 32768; i++) {
		int r = (i & 31) * 8 + 4, g = (i >> 5 & 31) * 8 + 4, b = (i >> 10) * 8 + 4, k, best = 0, dist = 1 << 30;
		for (k = 0; k < 256; k++) { int x = r - p[k * 3], y = g - p[k * 3 + 1], z = b - p[k * 3 + 2], d = x * x + y * y + z * z; if (d < dist) { dist = d; best = k; } }
		d_15to8table[i] = best;
	}
	d_8to24table[255] &= 0xffffff;
	mgl_palette(p);
}
void VID_ShiftPalette(unsigned char *p) {}
void VID_HandlePause(qboolean p) {}
qboolean VID_Is8bit(void) { return true; }              /* paletted textures: half the data over ISA */

void VID_Init(unsigned char *palette) {
	Cvar_RegisterVariable(&gl_ztrick); Cvar_RegisterVariable(&vid_interval);
	vid.width = 640; vid.height = 480;
	if (COM_CheckParm("-512")) { vid.width = 512; vid.height = 384; }
	if (!mgl_open(vid.width, vid.height)) Sys_Error("No Glide card. See GLIDEISA.LOG");
	vid.maxwarpwidth = 320; vid.maxwarpheight = 200; vid.colormap = host_colormap; vid.fullbright = 256 - LittleLong(*((int *)vid.colormap + 2048));
	vid.conwidth = vid.width; vid.conheight = vid.height; vid.numpages = 2; vid.aspect = 1; vid.recalc_refdef = 1;
	gl_vendor = (const char *)glGetString(GL_VENDOR); gl_renderer = (const char *)glGetString(GL_RENDERER); gl_version = (const char *)glGetString(GL_VERSION); gl_extensions = (const char *)glGetString(GL_EXTENSIONS);
	/* Texture and light map in one go, if the card has two texture units. */
	if (strstr(gl_extensions, "GL_SGIS_multitexture ") && !COM_CheckParm("-nomtex")) { qglMTexCoord2fSGIS = glMTexCoord2fSGIS; qglSelectTextureSGIS = glSelectTextureSGIS; gl_mtexable = true; }
	Con_Printf("%s, %s\n", gl_vendor, gl_renderer);
	glClearColor(0, 0, 0, 0); glCullFace(GL_FRONT); glEnable(GL_TEXTURE_2D); glEnable(GL_ALPHA_TEST); glAlphaFunc(GL_GREATER, 0.666f);
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA); glTexEnvf(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
	VID_SetPalette(palette);
	Cvar_SetValue("gl_max_size", 256);
}
void VID_Shutdown(void) { mgl_close(); }
void GL_BeginRendering(int *x, int *y, int *w, int *h) { *x = *y = 0; *w = vid.width; *h = vid.height; }
void GL_EndRendering(void) {
	int i, f = port_demo_frame();
	mgl_swap((int)vid_interval.value); swaps++;
	for (i = 0; i < port_nshots; i++) if (port_shots[i] == f) Sys_Printf("shot %d is swap %lu\n", f, swaps);
}
void D_BeginDirectRect(int x, int y, byte *p, int w, int h) {}
void D_EndDirectRect(int x, int y, int w, int h) {}
