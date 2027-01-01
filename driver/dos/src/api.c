/* Finding the card, opening and closing the display, frames, and the calls that only answer questions. */
#include "drv.h"

extern void GAPI grClipWindow(u32, u32, u32, u32);
extern void GAPI grColorCombine(int, int, int, int, FxBool);
extern void GAPI grAlphaCombine(int, int, int, int, FxBool);
extern void GAPI grTexCombine(int, int, int, int, int, FxBool, FxBool);
extern void GAPI grGammaCorrectionValue(float);

static GrErrorCallbackFnc_t error_cb;
static int inited;
static struct { u32 frames, bytes, t0; } stat;

/* ------------------------------------------------------------------ the card */
void GAPI grGlideInit(void) { if (!inited) { inited = 1; drv.found = hw_find(); if (!drv.found) hw_log("No Glide ISA card found."); } }
static void board(GrHwConfiguration *c) {
    int i; u32 *p = (u32 *)c;
    for (i = 0; i < (int)(sizeof *c / 4); i++) p[i] = 0;
    if (!drv.found) return;
    c->num_sst = 1;
    if (settings.rush) { c->sst[0].type = 1; c->sst[0].u.rush.fbRam = 4; c->sst[0].u.rush.nTexelfx = 1; c->sst[0].u.rush.tmu.tmuRev = 1; c->sst[0].u.rush.tmu.tmuRam = 4; }
    else { GrVoodooConfig_t *v = &c->sst[0].u.voodoo; v->fbRam = 2; v->fbiRev = 2; v->nTexelfx = settings.tmus; for (i = 0; i < settings.tmus; i++) { v->tmu[i].tmuRev = 1; v->tmu[i].tmuRam = 4; } }
}
FxBool GAPI grSstQueryBoards(GrHwConfiguration *c) { int n; grGlideInit(); board(c); n = c->num_sst; { int i; u32 *p = (u32 *)c; for (i = 0; i < (int)(sizeof *c / 4); i++) p[i] = 0; } c->num_sst = n; return n > 0; }
FxBool GAPI grSstQueryHardware(GrHwConfiguration *c) { grGlideInit(); board(c); return drv.found; }
void GAPI grSstSelect(int n) { (void)n; }
/* Only the number, as the original has it: Heretic II reads it as one, and wants 2.53 or later; Half-Life asks for 2.54. Every function of
 * 3dfx's last 2.x source is there. The DOS games were happy with the older number. */
#ifdef __NT__
#define GLIDE_LEVEL "2.56"
#else
#define GLIDE_LEVEL "2.43"
#endif
void GAPI grGlideGetVersion(char *v) { static const char s[] = GLIDE_LEVEL; int i; for (i = 0; i < (int)sizeof s; i++) v[i] = s[i]; }
void GAPI grErrorSetCallback(GrErrorCallbackFnc_t f) { error_cb = f; }

/* ------------------------------------------------------------------ open and close */
static const short sizes[16][2] = { { 320, 200 }, { 320, 240 }, { 400, 256 }, { 512, 384 }, { 640, 200 }, { 640, 350 }, { 640, 400 }, { 640, 480 },
    { 800, 600 }, { 960, 720 }, { 856, 480 }, { 512, 256 }, { 1024, 768 }, { 0, 0 }, { 0, 0 }, { 400, 300 } };

/* For the Pi's web page. Only the file's name: where it is on the disk is nobody's business. */
static void send_name(void) {
    static char t[260]; int n = hw_name(t, sizeof t), from = 0, i; u32 *p;
    for (i = 0; i < n; i++) if (t[i] == '\\' || t[i] == '/' || t[i] == ':') from = i + 1;
    n -= from;
    if (n <= 0) return;
    if (n > GS_NAME_MAX) n = GS_NAME_MAX;
    p = cmd_begin(GS_NAME, 0, (u32)(n + 3) / 4);
    for (i = 0; i < (n + 3) / 4; i++) p[i] = 0;
    for (i = 0; i < n; i++) p[i / 4] |= (u32)(u8)t[from + i] << i % 4 * 8;
}
void GAPI grSstWinClose(void);
void GAPI grRenderBuffer(int);
FxBool GAPI grSstWinOpen(u32 hwnd, u32 res, u32 refresh, int color_format, int origin, int ncol, int naux) {
    u32 *p; int i;
    (void)hwnd; (void)refresh; (void)ncol; (void)naux;
    grGlideInit();
    if (!drv.found || res > 15 || !sizes[res][0]) return 0;
    if (drv.open) grSstWinClose();
    if (!hw_claim()) { hw_log("Another program is using the card."); return 0; }
    stream_start();
    if (stream_dead()) { hw_release(); return 0; }
    drv.w = sizes[res][0]; drv.h = sizes[res][1]; drv.open = 1; drv.frames = 0; drv.to_front = 0; looks_again();
    p = cmd_begin(GS_HELLO, 0, 3);
    p[0] = GS_MAGIC; p[1] = GS_VERSION; p[2] = (u32)drv.w | (u32)drv.h << 16;
    if (settings.look) *cmd_begin(GS_LOOK, 0, 1) = settings.look;
    if (settings.speed) *cmd_begin(GS_SPEED, 0, 1) = settings.speed;
    if (settings.intro) *cmd_begin(GS_INTRO, 0, 1) = settings.intro;
    send_name();

    { u32 *q = (u32 *)&drv.s; for (i = 0; i < (int)(sizeof drv.s / 4); i++) q[i] = 0; }
    drv.s.color_format = color_format;
    drv.s.reg[GS_R_BLEND] = 0x0404; drv.s.reg[GS_R_ALPHATEST] = CMP_ALWAYS; drv.s.reg[GS_R_DEPTH] = 1 << 4;
    drv.s.reg[GS_R_CONSTCOLOR] = ~0u; drv.s.reg[GS_R_MISC] = 1 << 4 | (origin == 1) << 6;
    drv.s.reg[GS_R_TEXFORMAT] = drv.s.reg[GS_R_TEXFORMAT1] = 0xa | 8 << 8 | 8 << 12 | 3 << 16; drv.s.reg[GS_R_TEXMODE] = drv.s.reg[GS_R_TEXMODE1] = 3 << 2;
    drv.s.reg[GS_R_TEXADDR1] = GS_TEXMEM_SIZE; drv.s.reg[GS_R_LFB] = 255u << 16;
    grColorCombine(FN_SCALE, FAC_ONE, ITERATED, OTHER_ITERATED, 0);
    grAlphaCombine(FN_SCALE, FAC_ONE, CONSTANT, OTHER_CONSTANT, 0);
    grTexCombine(0, FN_LOCAL, 0, FN_LOCAL, 0, 0, 0); grTexCombine(1, FN_ZERO, 0, FN_ZERO, 0, 0, 0);
    grClipWindow(0, 0, (u32)drv.w, (u32)drv.h);
    sent_all(); tex_reset(); lfb_reset(); gutex_reset();
    grGammaCorrectionValue(1.3f);
    out_flush();
    stat.frames = 0; stat.bytes = stream_sent(); stat.t0 = hw_seconds(); back_stat.reads = back_stat.pixels = 0;
    return 1;
}
static char *put(char *d, const char *s) { while (*s) *d++ = *s++; *d = 0; return d; }
static char *num(char *d, u32 v) { char b[12]; int i = 0; do b[i++] = (char)('0' + v % 10); while ((v /= 10) != 0); while (i) *d++ = b[--i]; *d = 0; return d; }

void GAPI grBufferClear(u32, u8, u16);
void GAPI grSstWinClose(void) {
    if (!drv.open) return;
    lfb_push(); grRenderBuffer(BUF_BACK);
    if (settings.log) {
        char t[160], *d = t; u32 secs = elapsed(stat.t0);
        d = num(d, (u32)drv.w); d = put(d, "x"); d = num(d, (u32)drv.h); d = put(d, ", frames "); d = num(d, stat.frames);
        if (secs && stat.frames) {
            d = put(d, ", frames a second "); d = num(d, (stat.frames + secs / 2) / secs);
            d = put(d, ", bytes a frame "); d = num(d, (stream_sent() - stat.bytes) / stat.frames * 4);
            d = put(d, ", triangles drawn "); d = num(d, drv.tris_out); d = put(d, " of "); d = num(d, drv.tris_in);
        }
        if (back_stat.reads) { d = put(d, ", read back "); d = num(d, back_stat.reads); d = put(d, " times, KB "); d = num(d, back_stat.pixels / 512); }
        hw_log(t);
    }
    /* Leave a black screen, not the last frame. */
    drv.s.reg[GS_R_MISC] |= 1 << 4; grClipWindow(0, 0, (u32)drv.w, (u32)drv.h); state_changed();
    grBufferClear(0, 0, 0);
    *cmd_begin(GS_SWAP, 0, 1) = 0;
    swap_sent();
    wait_idle();
    drv.open = 0;
    hw_release();
}
void GAPI grGlideShutdown(void) { grSstWinClose(); }

/* ------------------------------------------------------------------ frames */
void GAPI grBufferSwap(int interval) {
    if (!drv.open) return;
    lfb_push();
    prim_close();
    *cmd_begin(GS_SWAP, 0, 1) = interval < 0 ? 0 : interval > 8 ? 8 : (u32)interval;
    swap_sent();
    drv.frames++; stat.frames++; looks_again();
}
int  GAPI grBufferNumPending(void) { return drv.open ? (int)swaps_waiting() : 0; }
/* Loading screens are often drawn straight to the front buffer. */
void GAPI grRenderBuffer(int b) {
    if (!drv.open || (b != BUF_FRONT && b != BUF_BACK) || drv.to_front == (b == BUF_FRONT)) return;
    lfb_push(); prim_close();
    drv.to_front = b == BUF_FRONT;
    *cmd_begin(GS_TARGET, 0, 1) = (u32)drv.to_front;
    if (!drv.to_front) out_flush();
}
void GAPI grSstIdle(void) { if (drv.open) wait_idle(); }
FxBool GAPI grSstIsBusy(void) { return drv.open && stream_busy(); }

/* ------------------------------------------------------------------ answers */
u32 GAPI grSstScreenWidth(void) { return (u32)drv.w; }
u32 GAPI grSstScreenHeight(void) { return (u32)drv.h; }
/* No retrace signal reaches the PC. Games only wait for it to change, so it changes on every look. */
static int retrace;
FxBool GAPI grSstVRetraceOn(void) { retrace ^= 1; return retrace; }
u32 GAPI grSstVideoLine(void) { static u32 line; line = (line + 16) % 525; return line; }
u32 GAPI grSstStatus(void) {                                  /* the Voodoo's own status bits */
    u32 v = 0x0ffff03fu, n = drv.open ? swaps_waiting() : 0;
    retrace ^= 1;
    if (retrace) v |= 0x40;
    if (drv.open && stream_busy()) v |= 0x380;
    return v | (n > 7 ? 7 : n) << 28;
}
FxBool GAPI grSstControl(u32 code) { (void)code; return 1; }
void GAPI grSstVidMode(u32 sst, void *t) { (void)sst; (void)t; }
void GAPI grSstConfigPipeline(int chip, u32 reg, u32 v) { (void)chip; (void)reg; (void)v; }
void GAPI grSstPerfStats(GrSstPerfStats_t *s) { s->pixelsIn = s->chromaFail = s->zFuncFail = s->aFuncFail = s->pixelsOut = 0; }
void GAPI grSstResetPerfStats(void) { }
void GAPI grCheckForRoom(int n) { (void)n; }
void GAPI grGlideShamelessPlug(FxBool on) { (void)on; }
void GAPI grSplash(float x, float y, float w, float h, u32 frame) { (void)x; (void)y; (void)w; (void)h; (void)frame; }

/* ------------------------------------------------------------------ exported by the original, unused by games */
void GAPI guMovieStart(void) { }
void GAPI guMovieStop(void) { }
void GAPI guMovieSetName(const char *n) { (void)n; }
void GAPI guMPInit(void) { }
void GAPI guMPTexCombineFunction(u32 f) { (void)f; }
void GAPI _guMPTexCombineFunction(u32 f) { (void)f; }
extern void GAPI guTexSource(u32);
void GAPI guMPTexSource(int tmu, u32 id) { (void)tmu; guTexSource(id); }
extern void GAPI grDrawTriangle(const GrVertex *, const GrVertex *, const GrVertex *);
void GAPI guMPDrawTriangle(const GrVertex *a, const GrVertex *b, const GrVertex *c) { grDrawTriangle(a, b, c); }
FxBool GAPI _trisetup(const GrVertex *a, const GrVertex *b, const GrVertex *c) { grDrawTriangle(a, b, c); return 1; }
FxBool GAPI _trisetup_nogradients(const GrVertex *a, const GrVertex *b, const GrVertex *c) { grDrawTriangle(a, b, c); return 1; }
void GAPI _grUpdateParamIndex(void) { }
void GAPI _grRebuildDataList(void) { }
void GAPI ConvertAndDownloadRle(int tmu, u32 start, int lod, int large, int aspect, int format, u32 even_odd, u8 *data, long h, u32 u0, u32 v0, u32 w, u32 height, u32 dw, u32 dh, u16 *tlut) {
    (void)tmu; (void)start; (void)lod; (void)large; (void)aspect; (void)format; (void)even_odd; (void)data; (void)h; (void)u0; (void)v0; (void)w; (void)height; (void)dw; (void)dh; (void)tlut; }
FxBool GAPI pciOpen(void) { return 0; }
FxBool GAPI pciClose(void) { return 0; }
FxBool GAPI pciDeviceExists(u32 d) { (void)d; return 0; }
FxBool GAPI pciGetConfigData(u32 a, u32 b, u32 c, u32 d, u32 *e) { (void)a; (void)b; (void)c; (void)d; (void)e; return 0; }
FxBool GAPI pciSetConfigData(u32 a, u32 b, u32 c, u32 d, u32 *e) { (void)a; (void)b; (void)c; (void)d; (void)e; return 0; }
FxBool GAPI pciFindCard(u32 v, u32 d, u32 *n) { (void)v; (void)d; (void)n; return 0; }
FxBool GAPI pciFindCardMulti(u32 v, u32 d, u32 *n, u32 c) { (void)v; (void)d; (void)n; (void)c; return 0; }
u32 *GAPI pciMapCard(u32 v, u32 d, int l, u32 *n, u32 a) { (void)v; (void)d; (void)l; (void)n; (void)a; return 0; }
u32 *GAPI pciMapCardMulti(u32 v, u32 d, int l, u32 *n, u32 c, u32 a) { (void)v; (void)d; (void)l; (void)n; (void)c; (void)a; return 0; }
FxBool GAPI pciMapPhysicalToLinear(u32 *l, u32 p, u32 *n) { (void)l; (void)p; (void)n; return 0; }
void GAPI pciUnmapPhysical(u32 l, u32 n) { (void)l; (void)n; }
