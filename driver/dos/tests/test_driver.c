// Calls the driver the way a game does and checks what the Pi's renderer makes of it.
#include <math.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include "drv.h"
#include "../build/protos.h"
#include "hw_host.h"
#include "output.h"
#include "render.h"

static uint8_t px[1024 * 1024 * 4], px2[1024 * 1024 * 4];
static int pw, ph, checks, fails; static const char *what = "";
static void ok(bool c, const char *m) { checks++; if (!c && fails++ < 40) printf("FAIL %s: %s\n", what, m); }
// Shows the picture and fetches it. It must really arrive: after a damaged command an old one could pass for it.
static void grab(void) {
    unsigned before = rstats.swaps; grBufferSwap(1); grSstIdle(); checks++;
    if (rstats.swaps == before && fails++ < 40) printf("FAIL %s: the picture never arrived\n", what);
    render_read_front(px, &pw, &ph);
}
static void want(int x, int y, uint32_t rgb, int tol) {
    const uint8_t *p = px + (y * pw + x) * 4; checks++;
    if ((abs(p[0] - (int)(rgb >> 16 & 255)) > tol || abs(p[1] - (int)(rgb >> 8 & 255)) > tol || abs(p[2] - (int)(rgb & 255)) > tol) && fails++ < 40)
        printf("FAIL %s at %d,%d: got %02x%02x%02x want %06x\n", what, x, y, p[0], p[1], p[2], rgb);
}
static void open_(const char *n, int res, int origin) { what = n; ok(grSstWinOpen(0, res, 0, 0, origin, 2, 1), "grSstWinOpen"); }
static GrVertex V(float x, float y, float r, float g, float b, float a) { GrVertex v; memset(&v, 0, sizeof v); v.x = x; v.y = y; v.r = r; v.g = g; v.b = b; v.a = a; v.oow = 1; v.tmuvtx[0].oow = 1; return v; }
static GrVertex T(float x, float y, float w, float s, float t) { GrVertex v = V(x, y, 255, 255, 255, 255); v.oow = v.tmuvtx[0].oow = 1 / w; v.tmuvtx[0].sow = s / w; v.tmuvtx[0].tow = t / w; v.ooz = 65535 / w; return v; }
static void rect(float x0, float y0, float x1, float y1, uint32_t c) {
    GrVertex q[4]; float r = c >> 16 & 255, g = c >> 8 & 255, b = c & 255, a = c >> 24;
    q[0] = V(x0, y0, r, g, b, a); q[1] = V(x1, y0, r, g, b, a); q[2] = V(x1, y1, r, g, b, a); q[3] = V(x0, y1, r, g, b, a);
    grDrawPolygonVertexList(4, q);
}

// Values typed in from 3dfx's published table (texels per level), largest first, for 1:1 2:1 4:1 8:1.
static void t_memory(void) {
    static const int size[4][9] = { { 65536, 16384, 4096, 1024, 256, 64, 16, 4, 4 }, { 32768, 8192, 2048, 512, 128, 32, 8, 4, 4 },
        { 16384, 4096, 1024, 256, 64, 16, 8, 4, 4 }, { 8192, 2048, 512, 128, 32, 16, 8, 4, 4 } };
    what = "texture memory sizes";
    for (int as = 0; as < 7; as++) for (int fmt = 0; fmt < 16; fmt += 5) for (int l = 0; l < 9; l++) for (int s = l; s < 9; s++) for (int m = 1; m < 4; m++) {
        int n = 0, row = as > 3 ? as - 3 : 3 - as; GrTexInfo i = { s, l, as, fmt, NULL };
        for (int k = l; k <= s; k++) if (m == 3 || (m == 1) == !(k & 1)) n += size[row][k];
        n = ((n << (fmt >= 8)) + 7) & ~7;
        ok((int)grTexTextureMemRequired(m, &i) == n, "grTexTextureMemRequired");
        if (m == 3) { ok((int)grTexCalcMemRequired(s, l, as, fmt) == n, "grTexCalcMemRequired");
            ok((int)(tex_level_offset(l, s, as, fmt)) + (((256 >> s) > 0 ? 1 : 1) << (fmt >= 8)) <= n, "the Pi's layout fits in it"); }
    }
}

static void t_basic(void) {
    open_("flat colour", 7, 0); grColorCombine(1, 0, 0, 2, 0);
    grBufferClear(0x102030, 0, 0); rect(100, 50, 200, 90, 0xffff8020); grab();
    for (int y = 0; y < ph; y += 7) for (int x = 0; x < pw; x += 9) want(x, y, x >= 100 && x < 200 && y >= 50 && y < 90 ? 0xff8020 : 0x102030, 1);
    open_("lower-left origin", 7, 1); grColorCombine(1, 0, 0, 2, 0);
    grBufferClear(0, 0, 0); rect(100, 50, 200, 90, 0xffff8020); grab();
    want(150, 479 - 60, 0xff8020, 1); want(150, 60, 0, 0);
    what = "snapped vertices"; grSstOrigin(0); grBufferClear(0, 0, 0); { GrVertex q[4]; float o = 786432.0f;
        q[0] = V(o + 10, o + 10, 0, 255, 0, 0); q[1] = V(o + 30, o + 10, 0, 255, 0, 0); q[2] = V(o + 30, o + 30, 0, 255, 0, 0); q[3] = V(o + 10, o + 30, 0, 255, 0, 0);
        for (int i = 0; i < 4; i++) { q[i].x -= 0; } grDrawPolygonVertexList(4, q); } grab(); want(20, 20, 0x00ff00, 1); want(40, 20, 0, 0);
    what = "colour order"; { static const struct { int f; u32 c; } k[4] = { { 0, 0x00112233 }, { 1, 0x00332211 }, { 2, 0x11223300 }, { 3, 0x33221100 } };
        for (int i = 0; i < 4; i++) { grSstWinOpen(0, 7, 0, k[i].f, 0, 2, 1); grBufferClear(k[i].c, 0, 0); grab(); want(5, 5, 0x112233, 0);
            grConstantColorValue(k[i].c); guColorCombineFunction(1); rect(0, 0, 640, 480, 0); grab(); want(5, 5, 0x112233, 1); } }
}

static void t_cull(void) {
    open_("culling", 1, 0); grColorCombine(1, 0, 0, 2, 0);
    GrVertex a = V(10, 10, 255, 0, 0, 0), b = V(60, 10, 255, 0, 0, 0), c = V(10, 60, 255, 0, 0, 0);   // positive area with y down
    for (int m = 0; m < 3; m++) for (int f = 0; f < 2; f++) {
        grCullMode(m); grBufferClear(0, 0, 0); if (f) grDrawTriangle(&a, &c, &b); else grDrawTriangle(&a, &b, &c); grab();
        want(20, 20, m == 0 || (m == 1) == !f ? 0xff0000 : 0, 0); }
    what = "off-screen triangles are not sent"; grCullMode(0); grBufferClear(0, 0, 0); grSstIdle(); uint64_t n = host.dwords;
    for (int i = 0; i < 100; i++) rect(-50, -50, -1, -1, ~0u);
    grSstIdle(); ok(host.dwords == n, "nothing sent");
    what = "clip helpers"; grClipWindow(40, 40, 100, 100); grBufferClear(0, 0, 0); { GrVertex p = V(-900, -900, 0, 0, 255, 0), q = V(3000, 50, 0, 0, 255, 0), r = V(50, 3000, 0, 0, 255, 0); guDrawTriangleWithClip(&p, &q, &r); }
    grab(); want(41, 41, 0x0000ff, 1); want(39, 50, 0, 0); want(98, 45, 0x0000ff, 1); want(101, 50, 0, 0);
}

static u16 tex[87400]; static u8 tex8[65536];
static void t_texture(void) {
    open_("textures", 7, 0); GrTexInfo i = { 0, 0, 3, 10, tex };
    for (int y = 0; y < 256; y++) for (int x = 0; x < 256; x++) tex[y * 256 + x] = (u16)((x >> 3) << 11 | (y >> 2) << 5 | 7);
    grTexDownloadMipMap(0, 1024, 3, &i); grTexSource(0, 1024, 3, &i); guColorCombineFunction(4); grBufferClear(0, 0, 0);
    GrVertex q[4] = { T(100, 100, 1, 0, 0), T(356, 100, 1, 256, 0), T(356, 356, 1, 256, 256), T(100, 356, 1, 0, 256) };
    grDrawPolygonVertexList(4, q); grab();
    for (int y = 0; y < 256; y += 13) for (int x = 0; x < 256; x += 11) { int r = x >> 3, g = y >> 2; want(100 + x, 100 + y, (uint32_t)((r << 3 | r >> 2) << 16 | (g << 2 | g >> 4) << 8 | 57), 1); }
    what = "perspective"; for (int k = 0; k < 4; k++) { float w = k == 1 || k == 2 ? 8 : 1; q[k] = T(k == 0 || k == 3 ? 0 : 512, k < 2 ? 0 : 400, w, k == 0 || k == 3 ? 0 : 256, k < 2 ? 0 : 256); }
    grBufferClear(0, 0, 0); grDrawTriangle(&q[0], &q[1], &q[2]); grDrawTriangle(&q[0], &q[2], &q[3]); grab();
    for (int x = 8; x < 512; x += 24) { float f = (x + 0.5f) / 512, oow = 1 + f * (1 / 8.0f - 1), s = f * 256 / 8 / oow; int r = (int)s >> 3; int got = px[(200 * pw + x) * 4]; ok(abs(got - (r << 3 | r >> 2)) <= 9, "s follows 1/w"); }
    what = "s and t too large for 12.4"; for (int k = 0; k < 4; k++) q[k] = T(k == 0 || k == 3 ? 100 : 356, k < 2 ? 100 : 356, 1, 25600 + (k == 0 || k == 3 ? 0 : 256), 25600 + (k < 2 ? 0 : 256));
    grTexClampMode(0, 0, 0); grBufferClear(0, 0, 0); grDrawPolygonVertexList(4, q); grab(); want(100 + 200, 100 + 40, (uint32_t)(206 << 16 | 40 << 8 | 57), 1);
    what = "palette"; u32 pal[256]; for (int k = 0; k < 256; k++) pal[k] = (u32)(k << 16 | (255 - k) << 8 | 0x10);
    for (int k = 0; k < 65536; k++) tex8[k] = (u8)(k % 256);
    GrTexInfo p = { 0, 0, 3, 5, tex8 }; grTexDownloadMipMap(0, 200000, 3, &p); grTexDownloadTable(0, 2, pal); grTexSource(0, 200000, 3, &p); grBufferClear(0, 0, 0);
    for (int k = 0; k < 4; k++) q[k] = T(k == 0 || k == 3 ? 100 : 356, k < 2 ? 100 : 356, 1, k == 0 || k == 3 ? 0 : 256, k < 2 ? 0 : 256);
    grDrawPolygonVertexList(4, q); pal[50] = 0xffffff; grTexDownloadTablePartial(0, 2, pal, 50, 50); for (int k = 0; k < 4; k++) q[k].y += 260; q[2].y = q[3].y = 470; grDrawPolygonVertexList(4, q); grab();
    want(150, 200, pal[51 - 1 + 0] == 0xffffff ? 0x32cd10 : 0, 1); want(150, 400, 0xffffff, 1); want(151, 400, 0x33cc10, 1);
    what = "multibase"; static u16 lv[65536]; for (int k = 0; k < 65536; k++) lv[k] = 0xf800;
    grTexDownloadMipMapLevel(0, 600000, 0, 0, 3, 10, 3, lv); for (int k = 0; k < 65536; k++) lv[k] = 0x07e0; grTexDownloadMipMapLevel(0, 900000, 1, 1, 3, 10, 3, lv);
    GrTexInfo mb = { 1, 0, 3, 10, 0 }; grTexSource(0, 900000, 3, &mb); grTexMultibase(0, 1); grTexMultibaseAddress(0, 0, 600000, 3, &mb); grTexMultibaseAddress(0, 1, 900000, 3, &mb);
    for (int k = 0; k < 4; k++) q[k] = T(k == 0 || k == 3 ? 100 : 356, k < 2 ? 100 : 356, 1, k == 0 || k == 3 ? 0 : 256, k < 2 ? 0 : 256);
    grBufferClear(0, 0, 0); grDrawPolygonVertexList(4, q); mb.largeLod = 1; grTexSource(0, 900000, 3, &mb); for (int k = 0; k < 4; k++) q[k].x += 260; grDrawPolygonVertexList(4, q); grab(); want(200, 200, 0xff0000, 0); want(460, 200, 0x00ff00, 0); grTexMultibase(0, 0);
    what = "small levels and aspect ratios"; grTexFilterMode(0, 0, 0);
    for (int as = 0; as < 7; as++) for (int l = 0; l < 9; l++) for (int f = 2; f < 13; f += 10) {
        static u8 d[180000]; memset(d, 0x77, sizeof d); if (f == 12) for (int k = 0; k < 90000; k++) ((u16 *)d)[k] = (u16)(0xf000 | l << 8 | as << 4 | 5);
        GrTexInfo s = { 8, l, as, f, d }; u32 at = 300000 + (u32)(as * 9 + l) * 8; grTexDownloadMipMap(0, at & ~7u, 3, &s); grTexSource(0, at & ~7u, 3, &s);
        grBufferClear(0, 0, 0); for (int k = 0; k < 4; k++) q[k] = T(k == 0 || k == 3 ? 10 : 20, k < 2 ? 10 : 20, 1, k == 0 || k == 3 ? 0 : 200, k < 2 ? 0 : 200); grDrawPolygonVertexList(4, q); grab();
        want(15, 15, f == 2 ? 0x777777 : (uint32_t)(l * 17 << 16 | as * 17 << 8 | 85), 1); }
    ok(!rstats.bad && !rstats.unknown, "the Pi understood everything");
}

static void t_gutex(void) {
    open_("guTex", 7, 0); static u16 a[64 * 64 + 32 * 32], b[64 * 32]; const void *s = a;
    for (int k = 0; k < 4096 + 1024; k++) a[k] = 0xf800;
    for (int k = 0; k < 2048; k++) b[k] = 0x07e0;
    u32 m1 = guTexAllocateMemory(0, 3, 64, 64, 10, 0, 3, 2, 3, 0, 0, 0, 0, 0, 0), m2 = guTexAllocateMemory(0, 3, 64, 32, 10, 0, 2, 2, 2, 1, 1, 1, 1, 0, 0);
    ok(m1 == 0 && m2 == 1, "handles"); ok(guTexMemQueryAvail(0) == 4194304 - 10240 - 4096, "memory left");
    guTexDownloadMipMap(m1, s, NULL); guTexDownloadMipMap(m2, b, NULL); guColorCombineFunction(4);
    grBufferClear(0, 0, 0); GrVertex q[4];
    for (int n = 0; n < 2; n++) { guTexSource(n ? m2 : m1); for (int k = 0; k < 4; k++) q[k] = T(k == 0 || k == 3 ? 100 * n : 100 * n + 50, k < 2 ? 0 : 50, 1, k == 0 || k == 3 ? 0 : 256, k < 2 ? 0 : 128); grDrawPolygonVertexList(4, q); }
    grab(); want(25, 25, 0xff0000, 0); want(125, 25, 0x00ff00, 0); ok(guTexGetCurrentMipMap(0) == m2, "current"); ok(guTexGetMipMapInfo(m1)->width == 64, "info");
    guTexMemReset(); int n = 0; while (guTexAllocateMemory(0, 3, 256, 256, 10, 0, 0, 0, 3, 0, 0, 0, 0, 0, 0) != NULL_MIPMAP) n++; ok(n == 32, "32 large textures fit in 4 MB");
}

static void t_3df(void) {
    what = ".3DF files"; FILE *f = fopen("build/t.3df", "wb"); fputs("3df v1.0\nargb4444\nlod range: 16 32\naspect ratio: 2 1\n", f); for (int k = 0; k < 32 * 16 + 16 * 8; k++) { fputc(k >> 8, f); fputc(k & 255, f); } fclose(f);
    Gu3dfInfo i; memset(&i, 0, sizeof i); ok(gu3dfGetInfo("build/t.3df", &i), "read"); ok(i.width == 32 && i.height == 16 && i.small_lod == 4 && i.large_lod == 3 && i.aspect_ratio == 2 && i.format == 12 && i.mem_required == 1280, "header");
    i.data = malloc(i.mem_required); ok(gu3dfLoad("build/t.3df", &i) && ((u16 *)i.data)[639] == 639 && ((u16 *)i.data)[258] == 258, "data"); free(i.data);
    f = fopen("build/t.3df", "wb"); fputs("3df v1.1\np8\r\nlod range: 1 1\r\naspect ratio: 1 1\r\n", f); for (int k = 0; k < 256; k++) { fputc(0, f); fputc(k, f); fputc(1, f); fputc(2, f); } fputc(9, f); fclose(f);
    u8 d[4]; i.data = d; ok(gu3dfLoad("build/t.3df", &i) && i.table.palette[7] == 0x070102 && d[0] == 9, "palette, DOS line ends"); ok(!gu3dfGetInfo("nothing.3df", &i), "missing file");
}

static void t_fog(void) {
    what = "fog tables"; u8 t[64], u[64]; float w63 = (float)(pow(2, 3 + 15) / 5);
    for (int n = 0; n < 40; n++) { float d = 0.00001f * powf(1.35f, (float)n);
        guFogGenerateExp(t, d); guFogGenerateExp2(u, d);
        for (int i = 0; i < 64; i++) { double w = pow(2, 3 + (i >> 2)) / (8 - (i & 3)), a = (1 - exp(-d * w)) / (1 - exp(-d * w63)) * 255, b = (1 - exp(-d * w * d * w)) / (1 - exp(-(double)d * w63 * d * w63)) * 255; if (a > 255) a = 255; if (b > 255) b = 255;
            ok(fabs(t[i] - floor(a)) <= 1, "exp"); ok(fabs(u[i] - floor(b)) <= 1, "exp2"); } }
    open_("fog", 7, 0); grColorCombine(1, 0, 0, 2, 0); guFogGenerateLinear(t, 1, 100); grFogTable(t); grFogColorValue(0x0000ff); grFogMode(2); grBufferClear(0, 0, 0);
    GrVertex q[4] = { V(0, 0, 255, 0, 0, 0), V(100, 0, 255, 0, 0, 0), V(100, 100, 255, 0, 0, 0), V(0, 100, 255, 0, 0, 0) }; for (int k = 0; k < 4; k++) q[k].oow = 1 / 50.0f; grDrawPolygonVertexList(4, q); grab(); want(50, 50, 0x80007f, 3);
}

static void t_depth(void) {
    for (int m = 1; m < 3; m++) { open_(m == 1 ? "z buffer" : "w buffer", 7, 0); grColorCombine(1, 0, 0, 2, 0); grDepthBufferMode(m); grDepthBufferFunction(m == 1 ? 4 : 1); grDepthMask(1); grBufferClear(0, 0, m == 1 ? 0 : 65535);
        GrVertex a[4], b[4]; float x[4] = { 0, 200, 200, 0 }, y[4] = { 0, 0, 200, 200 };
        for (int k = 0; k < 4; k++) { float w1 = x[k] ? 40 : 4, w2 = 10; a[k] = V(x[k], y[k], 255, 0, 0, 0); a[k].oow = 1 / w1; a[k].ooz = 65535 / w1; b[k] = V(x[k], y[k], 0, 255, 0, 0); b[k].oow = 1 / w2; b[k].ooz = 65535 / w2; }
        grDrawPolygonVertexList(4, a); grDrawPolygonVertexList(4, b); grab();
        float cross = (1 / 10.0f - 1 / 4.0f) / (1 / 40.0f - 1 / 4.0f) * 200; want((int)cross - 5, 100, 0xff0000, 0); want((int)cross + 5, 100, 0x00ff00, 0); }
}

// Depth written by the game itself, by pointer and as a region, either way up: a cockpit's outline that nothing may cover.
static void t_depth_writes(void) {
    for (int way = 0; way < 2; way++) for (int org = 0; org < 2; org++) for (int odd = 0; odd < 2; odd++) {
        open_("depth written directly", 7, 0); grColorCombine(1, 0, 0, 2, 0); grDepthBufferMode(4); grDepthBufferFunction(5); grDepthMask(1); grBufferClear(0x000080, 0, 65535);
        int x0 = 40 + odd, x1 = 301 + odd * 2, y0 = 101, y1 = 163; static u16 z[62 * 400]; memset(z, 0, sizeof z);
        if (way) { if (org) continue; ok(grLfbWriteRegion(2, (u32)x0, (u32)y0, 15, (u32)(x1 - x0), (u32)(y1 - y0), 800, z), "region"); }
        else { GrLfbInfo_t i = { .size = sizeof i }; ok(grLfbLock(1, 2, 0xff, org, 0, &i) && i.writeMode == 15, "lock");
            for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) ((u16 *)((u8 *)i.lfbPtr + (org ? 479 - y : y) * (int)i.strideInBytes))[x] = 0; ok(grLfbUnlock(1, 2), "unlock"); }
        for (int f = 0; f < 3; f++) { grDepthMask(f == 0); grBufferClear(0, 0, 65535); if (f == 0) grLfbWriteRegion(2, (u32)x0, (u32)y0, 15, (u32)(x1 - x0), (u32)(y1 - y0), 800, z);
            GrVertex a[4]; float x[4] = { 0, 640, 640, 0 }, y[4] = { 0, 0, 480, 480 }; for (int k = 0; k < 4; k++) { a[k] = V(x[k], y[k], 255, 0, 0, 0); a[k].oow = 0.01f; }
            grDrawPolygonVertexList(4, a); grab(); u32 in = 0, out = 0xff0000;
            want(x0, y0, in, 0); want(x1 - 1, y1 - 1, in, 0); want(x0 - 1, y0, out, 0); want(x1, y0, out, 0); want(x0, y0 - 1, out, 0); want(x0, y1, out, 0); want(170, 130, in, 0); }
    }
    open_("depth written directly", 7, 0); GrLfbInfo_t i = { .size = sizeof i }; ok(!grLfbLock(1, 2, 0, 0, 0, &i), "colours do not go in the depth buffer");
}

// Games wait in a loop until the card is no longer busy, with commands still unsent.
static void t_busy(void) {
    open_("waiting until not busy", 7, 0); grColorCombine(1, 0, 0, 2, 0); grBufferClear(0, 0, 0); rect(0, 0, 640, 480, 0xff204060); int n = 0; while (grSstIsBusy() && n < 1000) n++; ok(n < 1000, "ends"); ok(!grSstIsBusy(), "stays so");
    grab(); want(300, 200, 0x204060, 0);
}

// Direct writes through the pixel pipeline: blended by the constant or their own alpha, behind what is nearer, inside the clip window.
static void t_lfb_pipe(void) {
    static u16 white[64 * 40], half[64 * 40]; for (int k = 0; k < 64 * 40; k++) { white[k] = 0xffff; half[k] = k & 1 ? 0xffff : 0x7fff; }
    for (int way = 0; way < 2; way++) {
        open_("direct writes through the pipeline", 7, 0); grColorCombine(1, 0, 0, 2, 0); grDepthBufferMode(2); grDepthBufferFunction(1); grDepthMask(1); grBufferClear(0x000000, 0, 65535);
        GrVertex q[4]; float X[4] = { 100, 120, 120, 100 }, Y[4] = { 100, 100, 140, 140 }; for (int k = 0; k < 4; k++) { q[k] = V(X[k], Y[k], 255, 0, 0, 0); q[k].oow = 1 / 4.0f; } grDrawPolygonVertexList(4, q);
        grLfbConstantAlpha(0x80); grLfbConstantDepth(5 << 12); grAlphaBlendFunction(1, 5, 4, 0); grClipWindow(0, 0, 150, 480);        // at distance 32
        GrLfbInfo_t i = { .size = sizeof i }; ok(grLfbLock(1, 1, way ? 2 : 0, 0, 1, &i), "lock");
        for (int y = 0; y < 40; y++) for (int x = 0; x < 64; x++) ((u16 *)i.lfbPtr)[(100 + y) * 1024 + 96 + x] = way ? half[y * 64 + x] : white[y * 64 + x];
        grLfbUnlock(1, 1); grab();
        want(110, 120, 0xff0000, 0); want(96, 120, way ? 0x000000 : 0x808080, 3); want(97, 120, way ? 0xffffff : 0x808080, 3); want(149, 120, way ? 0xffffff : 0x808080, 3); want(151, 120, 0x000000, 0);
        grDepthBufferFunction(7); grClipWindow(0, 0, 640, 480); ok(grLfbLock(1, 1, 0, 0, 0, &i), "lock"); for (int x = 200; x < 264; x++) ((u16 *)i.lfbPtr)[100 * 1024 + x] = 0xffff; grLfbUnlock(1, 1); grab(); want(230, 100, 0xffffff, 0);   // not through it
    }
}

// The old calls in glide.dll: a pointer asked for once and used again, settings that change half-way, and texture memory that outlives an opening.
FxBool grSstOpen(u32, u32, int, int, int, int); void grLfbBegin(void); void grLfbEnd(void); void *grLfbGetWritePtr(int); const u32 *grLfbGetReadPtr(int); void grLfbWriteMode(int); void grLfbBypassMode(int); void grLfbOrigin(int); void grSstPassthruMode(int);
// Many textures with a palette each, more palettes than the Pi keeps, on both units.
static void t_palettes(void) {
    static u8 one[64]; static u32 p[200][256]; memset(one, 9, sizeof one); GrTexInfo t = { 5, 5, 3, 5, one }; srand(4);
    for (int k = 0; k < 200; k++) for (int c = 0; c < 256; c++) p[k][c] = (u32)rand() & 0xffffff;
    open_("palettes", 7, 0); guColorCombineFunction(4); grTexDownloadMipMap(0, 0, 3, &t); grTexSource(0, 0, 3, &t); grTexCombine(0, 1, 0, 1, 0, 0, 0);
    for (int f = 0; f < 24; f++) {
        int k[16], n = f < 12 ? 40 : 200; uint64_t d; grBufferClear(0, 0, 0); grSstIdle(); d = host.dwords;
        for (int c = 0; c < 16; c++) { k[c] = f < 12 ? c * 2 : rand() % n; grTexDownloadTable(0, 2, p[k[c]]);
            GrVertex q[4]; for (int e = 0; e < 4; e++) { q[e] = T((float)(c * 40 + (e == 1 || e == 2 ? 40 : 0)), e > 1 ? 40 : 0, 1, 0, 0); q[e].tmuvtx[0].oow = 1; } grDrawPolygonVertexList(4, q); }
        grSstIdle(); d = host.dwords - d; if (f && f < 12) ok(d < 16 * 30, "known palettes are only named");
        grab(); for (int c = 0; c < 16; c++) want(c * 40 + 20, 20, p[k[c]][9], 1);
    }
    open_("palettes after a new start", 7, 0); guColorCombineFunction(4); grTexDownloadMipMap(0, 0, 3, &t); grTexSource(0, 0, 3, &t); grTexCombine(0, 1, 0, 1, 0, 0, 0); grTexDownloadTable(0, 2, p[3]); grBufferClear(0, 0, 0); { GrVertex q[4]; for (int e = 0; e < 4; e++) { q[e] = T(e == 1 || e == 2 ? 40 : 0, e > 1 ? 40 : 0, 1, 0, 0); q[e].tmuvtx[0].oow = 1; } grDrawPolygonVertexList(4, q); } grab(); want(20, 20, p[3][9], 1);
}

// Reading the picture back.
static void t_read(void) {
    static u16 d[640 * 480 + 1]; GrLfbInfo_t i; i.size = sizeof i;
    open_("reading back", 7, 0); grColorCombine(1, 0, 0, 2, 0);
    static const struct { int x, y; u32 c; } box[4] = { { 0, 0, 0xffff0000 }, { 620, 0, 0xff00ff00 }, { 0, 460, 0xff0000ff }, { 300, 200, 0xffffffff } };
    static const u16 c565[4] = { 0xf800, 0x07e0, 0x001f, 0xffff };
    #define SCENE grBufferClear(0x080808, 0, 0); for (int k = 0; k < 4; k++) rect(box[k].x, box[k].y, box[k].x + 20, box[k].y + 20, box[k].c)
    #define EXPECT(X, Y) ({ u16 e = 0x0841; for (int k = 0; k < 4; k++) if ((X) >= box[k].x && (X) < box[k].x + 20 && (Y) >= box[k].y && (Y) < box[k].y + 20) e = c565[k]; e; })
    SCENE;
    ok(grLfbLock(0, 1, 0, 0, 0, &i), "lock"); ok(i.writeMode == 0 && i.origin == 0, "said to be 565");
    int bad = 0; for (int y = 0; y < 480; y++) for (int x = 0; x < 640; x++) bad += ((u16 *)((u8 *)i.lfbPtr + y * i.strideInBytes))[x] != EXPECT(x, y);
    ok(!bad, "the back buffer, every pixel"); ok(!grLfbLock(0, 1, 0, 0, 0, &i), "only once"); grLfbUnlock(0, 1);
    int n = host.answers; ok(grLfbLock(0, 1, 0, 0, 0, &i), "again"); grLfbUnlock(0, 1); ok(host.answers == n, "not fetched again when nothing has been drawn");
    { static u16 art[64]; GrTexInfo t = { 5, 5, 3, 10, art }; for (int k = 0; k < 64; k++) art[k] = (u16)(k * 77); grTexDownloadMipMap(0, 0, 3, &t); grTexSource(0, 0, 3, &t); ok(grLfbLock(0, 1, 0, 0, 0, &i), "again"); grLfbUnlock(0, 1); ok(host.answers == n, "nor when only a texture was sent"); }
    ok(grLfbLock(0, 1, 0, 1, 0, &i), "from the bottom"); ok(host.answers == n && *(u16 *)i.lfbPtr == 0x001f && ((u16 *)((u8 *)i.lfbPtr + 479 * i.strideInBytes))[0] == 0xf800, "upside down"); grLfbUnlock(0, 1);
    grBufferSwap(1); grBufferClear(0, 0, 0);
    ok(grLfbLock(0, 0, 0, 0, 0, &i) && *(u16 *)i.lfbPtr == 0xf800, "the front buffer"); grLfbUnlock(0, 0);
    ok(grLfbLock(0, 1, 0, 0, 0, &i) && *(u16 *)i.lfbPtr == 0, "the back buffer is another"); grLfbUnlock(0, 1);
    what = "reading what was drawn directly"; ok(grLfbLock(1, 1, 0, 0, 0, &i), "write lock"); ((u16 *)i.lfbPtr)[7] = 0x1234; u16 *w = i.lfbPtr;
    ok(grLfbLock(0, 1, 0, 0, 0, &i) && ((u16 *)i.lfbPtr)[7] == 0x1234 && ((u16 *)i.lfbPtr)[8] == 0, "seen at once"); ok(i.lfbPtr == w, "in the same memory"); w[9] = 0x4321; grLfbUnlock(0, 1); grLfbUnlock(1, 1);
    ok(grLfbReadRegion(1, 7, 0, 3, 1, 640, d) && d[0] == 0x1234 && d[1] == 0 && d[2] == 0x4321, "the write lock went on working");
    what = "changing what is there"; { // Outlaws' menu: every pixel read and written darker through one pointer, twice a frame
        for (int o = 0; o < 2; o++) for (int first = 0; first < 2; first++) { SCENE; grBufferSwap(1); SCENE; n = host.answers; GrLfbInfo_t j; j.size = sizeof j;
            for (int f = 0; f < 5; f++) {
                ok(grLfbLock(first, 1, 0, o, 0, &i) && grLfbLock(!first, 1, 0, o, 0, &j), "both locks"); u16 *a = first ? i.lfbPtr : j.lfbPtr; u32 st = i.strideInBytes / 2;
                bad = 0; for (int y = 0; y < 480; y++) for (int x = 0; x < 640; x++) { u16 e = EXPECT(x, o ? 479 - y : y); for (int g = 0; g < f / 2; g++) e = e >> 1 & 0x7bef; if (a[y * st + x] != e) bad++; a[y * st + x] = e >> 1 & 0x7bef; }
                ok(!bad, "reads what is there"); grLfbUnlock(0, 1); grLfbUnlock(1, 1); grBufferSwap(1); }
            ok(host.answers == n + 2, "each buffer fetched only once"); grSstIdle(); render_read_front(px, &pw, &ph); want(10, 10, 0x210000, 9); want(310, 210, 0x1c1c1c, 9); want(100, 100, 0x000000, 9);
            grLfbLock(1, 1, 0, o, 0, &i); grLfbLock(0, 1, 0, o, 0, &j); uint64_t q = host.dwords; grLfbUnlock(0, 1); grLfbUnlock(1, 1); grSstIdle(); ok(host.dwords == q, "nothing sent when nothing changed"); }
        grBufferClear(0, 0, 0); ok(grLfbReadRegion(1, 0, 0, 1, 1, 2, d) && !d[0], "a clear makes it unknown again"); }
    what = "reading pieces"; SCENE;
    for (int t = 0; t < 60; t++) {
        int x = rand() % 640, y = rand() % 480, ww = 1 + rand() % 300, hh = 1 + rand() % 200, cw = ww > 640 - x ? 640 - x : ww, ch = hh > 480 - y ? 480 - y : hh; bad = 0;
        if (rand() % 2) { SCENE; }                   // sometimes a new picture, sometimes the same one again
        host.speed = 1 + (uint32_t)rand() % 3000; memset(d, 0xee, sizeof d);
        ok(grLfbReadRegion(1, x, y, ww, hh, ww * 2, d), "region");
        for (int q = 0; q < hh; q++) for (int p = 0; p < ww; p++) bad += d[q * ww + p] != (p < cw && q < ch ? EXPECT(x + p, y + q) : 0);
        ok(!bad, "the right pixels"); ok(d[ww * hh] == 0xeeee, "and no more");
    }
    host.speed = 0;
    what = "row by row"; SCENE; n = host.answers; bad = 0; for (int y = 0; y < 300; y++) { grLfbReadRegion(1, 290, y, 40, 1, 80, d); for (int x = 0; x < 40; x++) bad += d[x] != EXPECT(290 + x, y); } ok(!bad, "right"); ok(host.answers == n + 3, "the whole picture after the second");
    what = "a box darkened row by row"; SCENE; n = host.answers; bad = 0;
    for (int pass = 0; pass < 2; pass++) for (int y = 190; y < 230; y++) { grLfbReadRegion(1, 290, y, 40, 1, 80, d); for (int x = 0; x < 40; x++) { u16 e = EXPECT(290 + x, y); if (pass) e = e >> 1 & 0x7bef; bad += d[x] != e; d[x] = d[x] >> 1 & 0x7bef; } grLfbWriteRegion(1, 290, y, 0, 40, 1, 80, d); }
    ok(!bad, "reads what it wrote"); ok(host.answers == n + 3, "one whole picture"); grab(); want(310, 210, 0x393c39, 9); want(280, 210, 0x080808, 1);
    what = "a Pi that does not answer"; SCENE; host.no_answer = 1; host.log[0] = 0; d[0] = 5; ok(grLfbReadRegion(1, 0, 0, 1, 1, 2, d) && !d[0], "black"); ok(strstr(host.log, "did not come back"), "and says so");
    n = host.answers; ok(grLfbLock(0, 1, 0, 0, 0, &i) && !*(u16 *)i.lfbPtr, "black from then on"); ok(host.answers == n, "without asking"); grLfbUnlock(0, 1); host.no_answer = 0;
    what = "an old card"; host.old_card = 1; open_("an old card", 7, 0); SCENE; ok(grLfbLock(0, 1, 0, 0, 0, &i) && !*(u16 *)i.lfbPtr, "black"); grLfbUnlock(0, 1); host.old_card = 0;
    what = "switched off"; settings.readback = 0; open_("switched off", 7, 0); SCENE; ok(grLfbReadRegion(1, 0, 0, 1, 1, 2, d) && !d[0], "black"); ok(host.answers == n, "without asking"); settings.readback = 1;
    open_("works again", 7, 0); SCENE; ok(grLfbReadRegion(1, 0, 0, 1, 1, 2, d) && d[0] == 0xf800, "red");
}

static void t_glide21(void) {
    static u16 art[64]; for (int k = 0; k < 64; k++) art[k] = 0x07e0; GrTexInfo t = { 5, 5, 3, 10, art };
    open_("Glide 2.1", 7, 0); grTexDownloadMipMap(0, 8192, 3, &t); ok(grSstOpen(7, 0, 0, 0, 1, 2), "grSstOpen"); grSstPassthruMode(1);
    grTexSource(0, 8192, 3, &t); guColorCombineFunction(4); grTexCombine(0, 1, 0, 1, 0, 0, 0); grBufferClear(0x000080, 0, 0);
    GrVertex q[4]; for (int c = 0; c < 4; c++) { q[c] = T(400 + (c == 1 || c == 2 ? 100 : 0), 300 + (c > 1 ? 100 : 0), 1, 0, 0); q[c].tmuvtx[0].oow = 1; } grDrawPolygonVertexList(4, q);
    grLfbBegin(); u16 *p = grLfbGetWritePtr(1); ok(p != NULL, "a pointer"); for (int x = 10; x < 60; x++) p[1024 * 20 + x] = 0xf800;
    grLfbOrigin(1); u16 *r = grLfbGetWritePtr(1); for (int x = 10; x < 60; x++) r[1024 * 20 + x] = 0xffff;          // from the bottom
    grLfbOrigin(0); grLfbWriteMode(2); grAlphaTestFunction(4); grAlphaTestReferenceValue(128); r = grLfbGetWritePtr(1); for (int x = 100; x < 160; x++) r[1024 * 20 + x] = (u16)(x & 1 ? 0xfc00 : 0x7c00);      // every other one see-through
    grLfbBypassMode(1); r = grLfbGetWritePtr(1); for (int x = 200; x < 260; x++) r[1024 * 20 + x] = 0x7c00; grLfbEnd(); grab();                                                 // all of them, whatever the alpha
    want(450, 350, 0x00ff00, 0); want(30, 20, 0xff0000, 0); want(30, 459, 0xffffff, 0); want(30, 40, 0x000080, 0); want(101, 20, 0xff0000, 0); want(102, 20, 0x000080, 0); want(201, 20, 0xff0000, 0); want(202, 20, 0xff0000, 0);
    grBufferClear(0x000080, 0, 0); grLfbWriteMode(0); grLfbBegin(); for (int x = 10; x < 60; x++) p[1024 * 30 + x] = 0xf800; grLfbEnd(); grab(); want(30, 30, 0xff0000, 0); want(30, 20, 0x000080, 0);   // the first pointer again
    const u32 *b = grLfbGetReadPtr(0); ok(b && b[512 * 30 + 10] == 0xf800f800u && b[512 * 20 + 10] == 0x00100010u, "reads"); grGlideShutdown(); ok(!grLfbGetWritePtr(1), "no pointer when closed");
}

static void t_lfb(void) {
    static const int modes[] = { 0, 1, 2, 4, 5, 12 };
    for (int m = 0; m < 6; m++) for (int org = 0; org < 2; org++) {
        open_("frame buffer writes", 7, 0); grColorCombine(1, 0, 0, 2, 0); grBufferClear(0x000080, 0, 0); rect(0, 0, 640, 480, 0xff204060);
        GrLfbInfo_t i = { .size = sizeof i }; ok(grLfbLock(1, 1, modes[m], org, 0, &i), "lock"); ok(!grLfbLock(1, 1, modes[m], org, 0, &i), "no second lock");
        for (int y = 101; y < 140; y++) for (int x = 33; x < 300; x += 1 + (y & 1)) { int yy = org ? 479 - y : y; u8 *r = (u8 *)i.lfbPtr + yy * i.strideInBytes;
            if (m == 0) ((u16 *)r)[x] = 0xffe0; else if (m < 3) ((u16 *)r)[x] = 0xffe0; else if (m < 5) ((u32 *)r)[x] = 0xffffff00; else ((u32 *)r)[x] = 0x1234ffe0; }
        uint64_t n = host.dwords; ok(grLfbUnlock(1, 1), "unlock"); grab(); ok(host.dwords - n < 16000, "only what changed is sent");
        uint32_t c = m == 1 || m == 2 ? 0xffff00 : 0xffff00;
        for (int y = 95; y < 150; y++) for (int x = 20; x < 320; x++) { bool in = y >= 101 && y < 140 && x >= 33 && x < 300 && (!(y & 1) || (x - 33) % 2 == 0); want(x, y, in ? c : 0x204060, 1); }
    }
    open_("full picture and front buffer", 3, 0); GrLfbInfo_t i = { .size = sizeof i };
    for (int f = 0; f < 3; f++) { ok(grLfbLock(1, 0, 0, 0, 0, &i), "lock"); for (int y = 0; y < 384; y++) for (int x = 0; x < 512; x++) ((u16 *)((u8 *)i.lfbPtr + y * i.strideInBytes))[x] = (u16)(x * 7 + y * 3 + f);
        uint64_t n = host.dwords; grLfbUnlock(1, 0); grSstIdle(); ok(host.dwords - n < 512 * 384 / 2 + 400, "sent once"); render_read_front(px, &pw, &ph);
        for (int y = 0; y < 384; y += 5) for (int x = 0; x < 512; x += 3) { int v = (u16)(x * 7 + y * 3 + f); want(x, y, (uint32_t)((v >> 11) * 255 / 31 << 16 | (v >> 5 & 63) * 255 / 63 << 8 | (v & 31) * 255 / 31), 2); } }
    what = "render to the front buffer"; grBufferClear(0x0000ff, 0, 0); grBufferSwap(0); grBufferClear(0x00ff00, 0, 0); grRenderBuffer(0); grConstantColorValue(0xffffff); grColorCombine(1, 0, 1, 2, 0); rect(100, 100, 150, 150, 0); grRenderBuffer(1); grSstIdle(); render_read_front(px, &pw, &ph); want(120, 120, 0xffffff, 0); want(50, 50, 0x0000ff, 0); grab(); want(120, 120, 0x00ff00, 0);
    what = "write region"; static u16 s[37 * 21]; for (int k = 0; k < 37 * 21; k++) s[k] = 0x07ff; grBufferClear(0, 0, 0); ok(grLfbWriteRegion(1, 500, 370, 0, 37, 21, 74, s), "call"); grab(); want(505, 380, 0x00ffff, 1); want(499, 380, 0, 0);
    what = "pipeline with chroma key"; grChromakeyMode(1); grChromakeyValue(0x00ffff); grBufferClear(0xff0000, 0, 0); grLfbLock(1, 1, 0, 0, 1, &i); for (int x = 0; x < 64; x++) ((u16 *)i.lfbPtr)[x] = x & 1 ? 0x07ff : 0xffff; grLfbUnlock(1, 1); grab(); want(10, 0, 0xffffff, 0); want(11, 0, 0xff0000, 0);
    what = "reading the depth buffer"; ok(grLfbLock(0, 2, 0, 0, 0, &i) && *(u16 *)i.lfbPtr == 0, "black"); grLfbUnlock(0, 2);
    what = "write after read"; grChromakeyMode(0); grBufferClear(0x00ff00, 0, 0); grLfbLock(1, 1, 0, 0, 0, &i); ((u16 *)i.lfbPtr)[5] = 0xffff; grLfbUnlock(1, 1); grab(); want(5, 0, 0xffffff, 0); want(6, 0, 0x00ff00, 0); want(200, 200, 0x00ff00, 0);
}

// The same random scene twice: through the driver, and written plainly, one full vertex at a time.
static float rnd(float a, float b) { return a + (b - a) * (float)(rand() % 10000) / 10000; }
static uint32_t fb(float f) { uint32_t v; memcpy(&v, &f, 4); return v; }
static void t_same(void) {
    static uint32_t plain[400000]; uint64_t sent_driver = 0, sent_plain = 0;
    for (int n = 0; n < 40; n++) {
        srand((unsigned)n + 1); static char nm[60]; snprintf(nm, sizeof nm, "scene %d against a plain stream", n); open_(nm, 7, n & 1);
        GrTexInfo i = { 0, 0, 3, 10, tex }; grTexDownloadMipMap(0, 0, 3, &i); grTexSource(0, 0, 3, &i); grTexFilterMode(0, 1, 1); grTexClampMode(0, 0, 0);
        int mode = n % 4, cull = n / 4 % 3, depth = n / 3 % 3;
        guColorCombineFunction(mode == 0 ? 2 : mode == 1 ? 4 : 6); if (mode == 3) { guAlphaSource(1); grAlphaBlendFunction(1, 5, 1, 5); }
        grCullMode(cull); grDepthBufferMode(depth); grDepthBufferFunction(depth == 1 ? 4 : 1); grDepthMask(1); grClipWindow(20, 30, 600, 440);
        grSstIdle(); uint64_t d0 = host.dwords; grBufferClear(0x203040, 0, depth == 1 ? 0 : 65535);
        uint32_t *p = plain; *p++ = GS_HDR(GS_CLEAR, 0, 2); *p++ = 0x203040; *p++ = depth == 1 ? 0 : 65535; int plain_tris = 0;
        for (int s = 0; s < 60; s++) {              // meshes, as separate triangles, plus polygons
            enum { G = 5 }; GrVertex g[G][G]; float ox = rnd(-100, 600), oy = rnd(-100, 450), dx = rnd(5, 40), dy = rnd(5, 40), w = rnd(1.5f, 200), r = rnd(0, 255); int uv = rand() % 8 == 0;
            for (int y = 0; y < G; y++) for (int x = 0; x < G; x++) { GrVertex *v = &g[y][x]; float vx = floorf((ox + x * dx + y * 3) * 16) / 16, vy = floorf((oy + y * dy + x * 2) * 16) / 16, vw = w * (1 + 0.1f * x + 0.05f * y);
                *v = T(vx, vy, vw, floorf(x * 60.0f + (uv ? 9000 : 0)), floorf(y * 50.0f)); v->r = r; v->g = (float)(x * 60); v->b = (float)(y * 60); v->a = 40 + (float)x * 40; }
            GrVertex *q[400]; int c = 0;
            if (s % 5 == 4) { for (int k = 0; k < 3; k++) { GrVertex *l[4] = { &g[k][0], &g[k][4], &g[k + 1][4], &g[k + 1][0] }, f[4]; for (int e = 0; e < 4; e++) f[e] = *l[e]; grDrawPolygonVertexList(4, f); GrVertex *t6[6] = { l[0], l[1], l[2], l[0], l[2], l[3] }; memcpy(q + c, t6, sizeof t6); c += 6; } }
            else { for (int y = 0; y + 1 < G; y++) for (int x = 0; x + 1 < G; x++) { GrVertex *a = &g[y][x], *b = &g[y][x + 1], *d = &g[y + 1][x + 1], *e = &g[y + 1][x]; GrVertex *t6[6] = { a, b, d, a, d, e }; if (rand() % 3 == 0) { t6[3] = d; t6[4] = e; t6[5] = a; } if (rand() % 4 == 0) { GrVertex *z = t6[1]; t6[1] = t6[2]; t6[2] = z; } memcpy(q + c, t6, sizeof t6); c += 6; }
                for (int k = 0; k < c; k += 3) grDrawTriangle(q[k], q[k + 1], q[k + 2]); }
            *p++ = GS_HDR(GS_TRIS, GS_V_COLOR | GS_V_OOW | GS_V_OOZ | GS_V_STF, c * 6);
            for (int k = 0; k < c; k++) { GrVertex *v = q[k]; *p++ = (uint32_t)GS_XY(v->x, v->y); *p++ = (uint32_t)v->a << 24 | (uint32_t)lrintf(v->r) << 16 | (uint32_t)v->g << 8 | (uint32_t)v->b; *p++ = fb(v->oow); *p++ = fb(v->ooz); *p++ = fb(v->tmuvtx[0].sow); *p++ = fb(v->tmuvtx[0].tow); }
            plain_tris += c / 3;
        }
        grab(); memcpy(px2, px, sizeof px); sent_driver += host.dwords - d0; sent_plain += (uint64_t)(p - plain);
        if (cull) { uint32_t st[2] = { GS_HDR(GS_STATE, GS_R_MISC, 1), 1 << 4 | (n & 1) << 6 | (uint32_t)cull }; render_feed(st, 2); }  // here the Pi culls instead
        uint32_t sw[2] = { GS_HDR(GS_SWAP, 0, 1), 0 }; render_feed(plain, (size_t)(p - plain)); render_feed(sw, 2); render_read_front(px, &pw, &ph);
        int bad = 0; for (int k = 0; k < pw * ph; k++) for (int e = 0; e < 3; e++) if (abs(px[k * 4 + e] - px2[k * 4 + e]) > 12) { bad++; break; }
        ok(bad < pw * ph / 2000, "same picture"); if (bad >= pw * ph / 2000) printf("  %d pixels differ\n", bad);
    }
    printf("  driver sends %.0f%% of a plain stream\n", 100.0 * sent_driver / sent_plain);
}

// The Pi keeps screen writes. Random panels that stay, move, change a little or go away, always against a plain picture of what should be there.
static void t_kept(void) {
    static uint32_t plan[480][640]; static u16 art[40][4096]; struct { int x, y, w, h, on, a; } p[40]; srand(5); uint64_t moving = 0, still = 0;
    for (int m = 0; m < 2; m++) {
        open_("kept screen writes", 7, m);
        for (int k = 0; k < 40; k++) { p[k].w = 1 + rand() % 200; p[k].h = 1 + rand() % 60; p[k].x = rand() % (640 - p[k].w); p[k].y = rand() % (480 - p[k].h); p[k].on = rand() % 3 > 0; p[k].a = k; for (int e = 0; e < 4096; e++) art[k][e] = (u16)(rand() % 7 ? k * 1237 + e % 13 * 33 : rand()) ; }
        for (int f = 0; f < 60; f++) {
            static char nm[50]; snprintf(nm, sizeof nm, "kept screen writes, frame %d", f); what = nm; bool rest = f % 6 > 3;
            for (int k = 0; !rest && k < 40; k++) switch (rand() % 12) {
                case 0: p[k].x = rand() % (640 - p[k].w); break; case 1: p[k].on ^= 1; break; case 2: art[k][rand() % 4096] ^= 0x1234; break;
                case 3: p[k].w = 1 + rand() % 200; p[k].x = rand() % (640 - p[k].w); break; case 4: p[k].a = rand() % 40; break; }
            uint64_t sent = host.dwords; grBufferClear(0x102030, 0, 0); for (int y = 0; y < 480; y++) for (int x = 0; x < 640; x++) plan[y][x] = 0x102030;
            for (int pass = 0; pass < 2; pass++) {                      // half through a pointer, half as regions
                GrLfbInfo_t i; i.size = sizeof i; if (!pass) ok(grLfbLock(1, 1, 0, 0, 0, &i), "lock");
                for (int k = pass * 20; k < 20 + pass * 20; k++) if (p[k].on) {
                    static u16 b[60 * 200]; for (int y = 0; y < p[k].h; y++) for (int x = 0; x < p[k].w; x++) { u16 c = art[p[k].a][(y * p[k].w + x) % 4096]; if (c == 0xf81e) c = 0; int X = p[k].x + x, Y = p[k].y + y;
                        b[y * p[k].w + x] = c; if (!pass) ((u16 *)i.lfbPtr)[Y * (int)(i.strideInBytes / 2) + X] = c; plan[Y][X] = (uint32_t)((c >> 11) * 255 / 31) << 16 | (uint32_t)((c >> 5 & 63) * 255 / 63) << 8 | (uint32_t)((c & 31) * 255 / 31); }
                    if (pass) grLfbWriteRegion(1, (u32)p[k].x, (u32)p[k].y, 0, (u32)p[k].w, (u32)p[k].h, p[k].w * 2, b);
                }
                if (!pass) grLfbUnlock(1, 1);
            }
            grab(); *(rest && f % 6 == 5 ? &still : &moving) += host.dwords - sent; int bad = 0;
            for (int y = 0; y < 480; y++) for (int x = 0; x < 640; x++) for (int e = 0; e < 3; e++) if (abs(px[(y * 640 + x) * 4 + e] - (int)(plan[y][x] >> (16 - 8 * e) & 255)) > 2) { bad++; break; }
            ok(!bad, "picture"); if (bad) printf("  %d pixels wrong\n", bad);
        }
    }
    printf("  a frame that repeats costs %.1f%% of one that changes\n", 100.0 * (double)still / 20 / ((double)moving / 100));
    ok(still * 5 * 5 < moving, "repeats are cheap");
    /* Four full screens in one frame, more than the Pi keeps: some of it must still be reused, and the last one shown. */
    static u16 full[4][480][640]; for (int k = 0; k < 4; k++) for (int y = 0; y < 480; y++) for (int x = 0; x < 640; x++) full[k][y][x] = (u16)(k * 9000 + x * 3 + y * 7);
    uint64_t cost[12]; open_("more than the Pi keeps", 7, 0);
    for (int f = 0; f < 12; f++) { uint64_t d = host.dwords; for (int k = 0; k < 4; k++) grLfbWriteRegion(1, (u32)k * 2, 0, 0, 640 - (u32)k * 2, 480, 1280, full[k]); grab(); cost[f] = host.dwords - d; }
    ok(cost[11] < cost[0] * 4 / 5 && cost[10] == cost[11], "some of it is reused, every frame"); u16 c = full[3][200][300 - 6]; want(300, 200, (uint32_t)((c >> 11) * 255 / 31) << 16 | (uint32_t)((c >> 5 & 63) * 255 / 63) << 8 | (uint32_t)((c & 31) * 255 / 31), 2);
}

// Textures sent again: nothing goes to the card if it already has them, and it always shows the last one.
static void t_same_texture(void) {
    static u16 art[6][256 * 256]; srand(9); GrVertex q[4]; int at[4] = { -1, -1, -1, -1 }, lod[4] = { 0 }, big[4] = { 0 }, bigl[4]; uint64_t skipped = 0, sent = 0;
    for (int k = 0; k < 6; k++) for (int y = 0; y < 256 * 256; y++) art[k][y] = (u16)(0x0841 * (k * 5 + 1));
    open_("textures sent again", 7, 0); guColorCombineFunction(4); grTexCombine(0, 1, 0, 1, 0, 0, 0);
    for (int f = 0; f < 400; f++) {                              // four places that overlap: 128 KB pieces, 64 KB apart, in sizes from 128 KB to 32 bytes
        int s = rand() % 4, k = rand() % 6, l = rand() % 3 ? 0 : rand() % 7; if (big[s] && rand() % 2) { k = big[s] - 1; l = bigl[s]; } if (l < 5) { big[s] = k + 1; bigl[s] = l; } u16 keep = 0; int e = -1; bool same = at[s] == k && lod[s] == l;
        if (rand() % 4 == 0) { e = rand() % ((256 >> l) * (256 >> l)); keep = art[k][e]; art[k][e] ^= 0x8000; same = false; }       // one pixel, one bit
        GrTexInfo i = { l, l, 3, 10, art[k] }; uint64_t d = host.dwords; grTexDownloadMipMap(0, (u32)s << 16, 3, &i); grSstIdle(); d = host.dwords - d;
        u32 bytes = (u32)(2 * (256 >> l) * (256 >> l));
        if (same && l < 5) { ok(d < 64, "not sent twice"); skipped++; } else { ok(d >= bytes / 4, "sent"); sent++; }
        for (int o = 0; o < 4; o++) if (o != s && at[o] >= 0 && (u32)o * 65536 < (u32)s * 65536 + bytes && (u32)s * 65536 < (u32)o * 65536 + (u32)(2 * (256 >> lod[o]) * (256 >> lod[o]))) at[o] = -1;
        at[s] = e < 0 ? k : -1; lod[s] = l;
        for (int o = 0; o < 4; o++) if (at[o] >= 0 && f % 8 == 0) {
            i.smallLod = i.largeLod = lod[o]; grTexSource(0, (u32)o << 16, 3, &i); grBufferClear(0, 0, 0);
            for (int c = 0; c < 4; c++) { q[c] = T(100 + (c == 1 || c == 2 ? 200 : 0), 100 + (c > 1 ? 200 : 0), 1, 0, 0); q[c].tmuvtx[0].oow = 1; q[c].tmuvtx[0].sow = c == 1 || c == 2 ? 255 : 0; q[c].tmuvtx[0].tow = c > 1 ? 255 : 0; }
            grDrawPolygonVertexList(4, q); grab(); int g = (at[o] * 5 + 1) * 255 / 31, g2 = (at[o] * 5 + 1) * 2 * 255 / 63;
            want(120, 120, (uint32_t)g << 16 | (uint32_t)g2 << 8 | (uint32_t)g, 5); want(280, 250, (uint32_t)g << 16 | (uint32_t)g2 << 8 | (uint32_t)g, 5); what = "textures sent again";
        }
        if (e >= 0) art[k][e] = keep;
    }
    GrTexInfo i = { 0, 0, 3, 10, art[2] }; grTexDownloadMipMap(0, 0, 3, &i); open_("textures after a new start", 7, 0); uint64_t d = host.dwords; grTexDownloadMipMap(0, 0, 3, &i); grSstIdle(); ok(host.dwords - d > 32768, "sent again");
    ok(skipped > 10 && sent > 100, "both happened"); printf("  %d textures sent, %d skipped\n", (int)sent, (int)skipped);
}

// The texture's 1/w and the one for fog and depth can differ (Turok).
static void t_two_ws(void) {
    open_("two 1/w", 7, 0); static u16 t[64]; for (int k = 0; k < 64; k++) t[k] = 0xf800; GrTexInfo i = { 5, 5, 3, 10, t }; grTexDownloadMipMap(0, 0, 3, &i); grTexSource(0, 0, 3, &i); guColorCombineFunction(4);
    u8 table[64]; for (int k = 0; k < 64; k++) table[k] = k < 20 ? 0 : 255; grFogTable(table); grFogColorValue(0x0000ff); GrVertex q[4];      // full fog from w = 256, none below 100
    for (int hint = 0; hint < 2; hint++) for (int zbuf = 0; zbuf < 2; zbuf++) for (int unit1 = 0; unit1 < 2; unit1++) {
        static char nm[80]; snprintf(nm, sizeof nm, "two 1/w, hint %d, depth %s, unit 1 %s", hint, zbuf ? "on" : "off", unit1 ? "on" : "off"); what = nm;
        grHints(0, hint * HINT_W_DIFF_TMU0 | unit1 * HINT_ST_DIFF_TMU1); grTexCombine(0, 1, 0, 1, 0, 0, 0); if (unit1) { grTexDownloadMipMap(1, 0, 3, &i); grTexSource(1, 0, 3, &i); grTexCombine(1, 1, 0, 1, 0, 0, 0); grTexCombine(0, 3, 1, 3, 1, 0, 0); }
        grDepthBufferMode(zbuf ? 2 : 0); grDepthBufferFunction(1); grDepthMask(1); grBufferClear(0, 0, 65535);
        for (int part = 0; part < 3; part++) {                    // near with a far texture, far with a near texture, and nearer than the first in the same place
            float w = part == 0 ? 20 : part == 1 ? 1000 : 40, tw = part == 1 ? 2 : 900, x = part == 1 ? 300 : 50;
            for (int e = 0; e < 4; e++) { q[e] = T(x + (e == 1 || e == 2 ? 200 : 0), 50 + (e > 1 ? 200 : 0), w, 0, 0); q[e].tmuvtx[0].oow = 1 / tw; q[e].tmuvtx[0].sow = q[e].tmuvtx[0].tow = 60 / (hint ? tw : w); q[e].tmuvtx[1] = q[e].tmuvtx[0]; }
            if (part == 2) { grFogMode(0); guColorCombineFunction(2); for (int e = 0; e < 4; e++) { q[e].r = 0; q[e].g = 255; q[e].b = 0; } } else { grFogMode(2); guColorCombineFunction(4); }
            grDrawPolygonVertexList(4, q);
        }
        grab(); want(150, 150, zbuf ? 0xff0000 : 0x00ff00, 2); want(400, 150, 0x0000ff, 2);
    }
}

// 1/z and fog's 1/w sent as following from 1/w (GS_K_FROMW): the same calls with and without it must give the same picture, in fewer bytes.
extern int line_off; static uint8_t from_w_px[3][640 * 480 * 4];
static void t_from_w(void) {
    uint64_t sent[2] = { 0, 0 }; uint32_t bad0 = rstats.bad + rstats.unknown;
    for (int n = 0; n < 48; n++) {
        static char nm[80]; snprintf(nm, sizeof nm, "1/z from 1/w, scene %d", n); int fogw = n & 1, unit1 = n >> 1 & 1, zbuf = n % 3 != 2, colour = n / 4 % 3, off = n / 12;
        for (int with = 0; with < 2; with++) {
            line_off = with ? 0 : 2; open_(nm, 7, n >> 2 & 1); srand((unsigned)n + 1); uint64_t d0 = 0;
            GrTexInfo i = { 0, 0, 3, 10, tex }; grTexDownloadMipMap(0, 0, 3, &i); grTexSource(0, 0, 3, &i); grTexFilterMode(0, 1, 1); grTexClampMode(0, 0, 0); grTexDownloadMipMap(1, 0, 3, &i); grTexSource(1, 0, 3, &i); grTexFilterMode(1, 1, 1); grTexClampMode(1, 0, 0);
            grTexCombine(0, 1, 0, 1, 0, 0, 0); if (unit1) { grTexCombine(1, 1, 0, 1, 0, 0, 0); grTexCombine(0, 3, 1, 3, 1, 0, 0); }
            grHints(0, (fogw ? HINT_W_DIFF_TMU0 | HINT_W_DIFF_TMU1 : 0) | (unit1 ? HINT_ST_DIFF_TMU1 : 0)); guColorCombineFunction(colour ? 6 : 4); if (colour == 2) { guAlphaSource(1); grAlphaBlendFunction(1, 5, 1, 5); }
            u8 table[64]; for (int k = 0; k < 64; k++) table[k] = (u8)(k * 4); grFogTable(table); grFogColorValue(0x406080); grFogMode(fogw ? 2 : 0);
            grDepthBufferMode(zbuf ? 1 : 2); grDepthBufferFunction(zbuf ? 3 : 1); grDepthMask(1);
            for (int frame = 0; frame < 3; frame++) {
                float a = frame == 2 && n % 5 == 0 ? 60000 : 65646.5f, b = frame == 2 && n % 5 == 0 ? -9000 : -3938.8f;       // another view half way, sometimes
                if (frame == 1) { grSstIdle(); d0 = host.dwords; }                // the line is known by now
                grBufferClear(0x203040, 0, 65535);
                for (int s = 0; s < 40; s++) {
                    enum { G = 5 }; GrVertex g[G][G]; float ox = rnd(-100, 600), oy = rnd(-100, 450), dx = rnd(5, 40), dy = rnd(5, 40), w = s % 4 ? rnd(1.5f, 200) : rnd(0.07f, 1), c = floorf(rnd(0, 255)); int odd = off && rand() % 6 < off, own = off > 1 && rand() % 4 == 0;
                    for (int y = 0; y < G; y++) for (int x = 0; x < G; x++) { GrVertex *v = &g[y][x]; float vw = w * (1 + 0.1f * x + 0.05f * y);
                        *v = T(floorf((ox + x * dx + y * 3) * 16) / 16, floorf((oy + y * dy + x * 2) * 16) / 16, vw, floorf(x * 60.0f), floorf(y * 50.0f));        // some right in front of the camera, whose near plane is at 0.06 v->tmuvtx[1] = v->tmuvtx[0]; if (rand() % 2) v->tmuvtx[1].sow = v->tmuvtx[1].tow = 30 / vw;
                        v->r = v->g = v->b = floorf(c * (1 - 0.1f * x)); if (s % 7 == 0) v->g = (float)(x * 60); v->a = s % 3 ? 255 : 40 + (float)x * 40; if (own) v->oow = 1 / (vw * 1.5f);
                        v->ooz = a + b * v->oow; if (odd) v->ooz = s % 2 ? 1000 : v->ooz * 0.9f; }
                    for (int y = 0; y + 1 < G; y++) for (int x = 0; x + 1 < G; x++) {            // sometimes with another texture place or shade for the same corner, as a game's edges have
                        GrVertex q[4] = { g[y][x], g[y][x + 1], g[y + 1][x + 1], g[y + 1][x] }; if (rand() % 3 == 0) for (int e = 0; e < 4; e++) { q[e].tmuvtx[0].sow += 16 * q[e].tmuvtx[0].oow; if (e & 1) q[e].r = q[e].g = q[e].b = 90; if (e == 2) q[e].a = 128; }
                        if (rand() % 3) { grDrawTriangle(&q[0], &q[1], &q[2]); grDrawTriangle(&q[0], &q[2], &q[3]); } else grDrawPolygonVertexList(4, q); }
                }
                grab(); if (!with) memcpy(from_w_px[frame], px, (size_t)(pw * ph * 4));
                else { int bad = 0; for (int k = 0; k < pw * ph; k++) for (int e = 0; e < 3; e++) if (abs(px[k * 4 + e] - from_w_px[frame][k * 4 + e]) > 12) { bad++; break; }
                    ok(bad < pw * ph / 2000, "same picture"); if (bad >= pw * ph / 2000) printf("  frame %d: %d pixels differ\n", frame, bad); }
            }
            grSstIdle(); if (!off && zbuf) sent[with] += host.dwords - d0; grHints(0, 0); grFogMode(0); grAlphaBlendFunction(4, 0, 4, 0); grSstWinClose();
        }
    }
    line_off = 0; ok(sent[1] * 100 < sent[0] * 88, "fewer bytes"); ok(rstats.bad + rstats.unknown == bad0, "no damaged commands"); printf("  1/z from 1/w: %.0f%% of the bytes, where every corner is on the line\n", 100.0 * sent[1] / sent[0]);
}

// Columns and rows one pixel wide, as Blood draws everything. When each ends the command it is in, none can follow from the last, and the picture must be the same.
static void t_lines(void) {
    uint64_t sent[2] = { 0, 0 }; uint32_t bad0 = rstats.bad + rstats.unknown; static uint8_t other[1024 * 1024 * 4];
    for (int n = 0; n < 40; n++) {
        static char nm[80]; snprintf(nm, sizeof nm, "lines one pixel wide, scene %d", n); int odd = n % 4, clamp = n >> 2 & 3;
        for (int with = 0; with < 2; with++) {
            open_(nm, 7, n >> 3 & 1); srand((unsigned)n + 1); GrTexInfo i = { 0, 0, 3, 10, tex }, j = { 1, 1, 3, 10, tex };
            for (int k = 0; k < 256 * 256; k++) ((u16 *)tex)[k] = (u16)((k & 255) / 8 | (k >> 8) / 4 << 5 | (k >> 3 & 31) << 11);
            grTexDownloadMipMap(0, 0, 3, &i); grTexDownloadMipMap(0, 262144, 3, &j); grTexSource(0, 0, 3, &i); grTexClampMode(0, clamp & 1, clamp >> 1); grTexCombine(0, 1, 0, 1, 0, 0, 0); guColorCombineFunction(4); grDepthBufferMode(0);
            if (n % 5 == 4) grClipWindow(100, 80, 500, 400); grSstIdle(); uint64_t d0 = host.dwords; grBufferClear(0x203040, 0, 0);
            for (int run = 0; run < 14; run++) {
                int row = rand() & 1, m = 5 + rand() % 300; float w = rand() % 3 ? 1.0f : rnd(1, 50), at = (float)(rand() % 400) + (run % 5 ? 0.5f : 0.0625f), p = (float)(rand() % 300) + 0.5f, q = p + (float)(5 + rand() % 200);
                float s = rnd(-300, 300), t = rnd(-300, 300), s1 = s + (row ? 200 : 0), t1 = t + (row ? 0 : 200), ds = rnd(-3, 3), dt = rnd(-3, 3), ds1 = ds, dt1 = dt; if (run % 3 == 0) ds = ds1 = 0, dt = dt1 = 2;
                for (int k = 0; k < m; k++) {
                    GrVertex a, b, c; if (row) { a = T(p, at, w, s, t); b = T(q, at + 1, w, s1, t1); c = T(q, at, w, s1, t1); } else { a = T(at, p, w, s, t); b = T(at + 1, p, w, s1, t1); c = T(at, q, w, s1, t1); }
                    grDrawTriangle(&a, &b, &c); if (!with) grSstIsBusy();
                    at += 1; s += ds; t += dt; s1 += ds1; t1 += dt1;
                    switch (rand() % 12) { case 0: p += 1; break; case 1: q -= 1; break; case 2: q += 1; s1 += 1; break; case 3: p -= 1; break; case 4: if (!odd) break; q += (float)(rand() % 60 - 30); t1 += rnd(-9, 9); break;
                    case 5: if (odd == 2) { p += 1.0f / 16 * (float)(rand() % 20); ds = rnd(-9, 9); } break; case 6: if (odd == 3) { s += rnd(-400, 400); t1 -= 512; } break; case 7: if (rand() % 9 == 0) at += 1; break;
                    case 8: if (odd && rand() % 4 == 0) { if (rand() & 1) grTexSource(0, 0, 3, &i); else grTexSource(0, 262144, 3, &j); } break; case 9: if (odd == 1 && rand() % 9 == 0) w *= 1.5f; break;
                    case 10: if (rand() % 9 == 0) { GrVertex x = T(rnd(0, 600), rnd(0, 400), w, 0, 0), y = T(x.x + 40, x.y + 9, w, 90, 9), z = T(x.x + 20, x.y + 30, w, 50, 80); grDrawTriangle(&x, &y, &z); if (rand() & 1) grDrawTriangle(&y, &x, &c); } break; }
                }
            }
            grab(); grSstIdle(); sent[with] += host.dwords - d0; if (!with) memcpy(other, px, (size_t)(pw * ph * 4));
            else { int bad = 0, drawn = 0; for (int k = 0; k < pw * ph; k++) { drawn += px[k * 4] != 0x20; for (int e = 0; e < 3; e++) if (abs(px[k * 4 + e] - other[k * 4 + e]) > 9) { bad++; break; } }
                ok(drawn > pw * ph / 20, "a picture"); ok(bad <= 20, "same picture"); if (bad > 20) printf("  %d pixels differ of %d\n", bad, drawn); }
            grClipWindow(0, 0, 640, 480); grSstWinClose();
        }
    }
    ok(sent[1] * 100 < sent[0] * 50, "fewer bytes"); ok(rstats.bad + rstats.unknown == bad0, "no damaged commands"); printf("  lines one pixel wide: %.0f%% of the bytes\n", 100.0 * sent[1] / sent[0]);
}

// Polygons with many corners, so that packets fill up in the middle of one. Each is a rough disc: its middle and rim must be right, and nothing may be damaged.
static void t_big_polygons(void) {
    open_("big polygons", 7, 0); what = "polygons that fill a packet"; unsigned bad = rstats.bad + rstats.unknown;
    for (int round = 0; round < 6; round++) {
        grBufferClear(0, 0, 0); guColorCombineFunction(round & 1 ? 2 : 1); static GrVertex v[130]; int shown = 0;
        for (int k = 0; k < 60; k++) {
            int nv = 5 + (k * 37 + round * 11) % 124; float cx = 40.0f + (float)(k % 10) * 62, cy = 40.0f + (float)(k / 10) * 78; u32 col = 0x304050u + (u32)(k + round) * 0x020103u; grConstantColorValue(round == 3 ? 0xffffff : round & 1 ? 0 : col);
            for (int e = 0; e < nv; e++) { float a = 6.2831853f * (float)e / (float)nv; v[e] = T(cx + 28 * cosf(a), cy + 28 * sinf(a), 2, 0, 0); v[e].r = (float)(col >> 16 & 255); v[e].g = (float)(col >> 8 & 255); v[e].b = (float)(col & 255); }
            grDrawPolygonVertexList(nv, v); shown++;
        }
        grab();
        for (int k = 0; k < shown; k++) { int x = 40 + k % 10 * 62, y = 40 + k / 10 * 78; u32 col = 0x304050u + (u32)(k + round) * 0x020103u; want(x, y, col, 2); want(x + 18, y, col, 2); want(x, y - 18, col, 2); want(x - 13, y + 13, col, 2); want(x + 30, y + 30, 0, 0); }
    }
    ok(rstats.bad + rstats.unknown == bad, "no damaged commands");
}

// Two texture units: every way unit 0 can use unit 1's result, worked out here by hand.
static void t_two_units(void) {
    open_("two texture units", 7, 0); static u16 ta[4], tb[4]; u32 hue[2][4] = { { 0xf800, 0x07e0, 0x001f, 0x8410 }, { 0x4208, 0xffff, 0xc618, 0xfd20 } };
    for (int k = 0; k < 4; k++) { ta[k] = (u16)hue[0][k]; tb[k] = (u16)hue[1][k]; }
    GrTexInfo a = { 7, 7, 3, 10, ta }, b = { 7, 7, 3, 10, tb }; grTexDownloadMipMap(0, 4096, 3, &a); grTexSource(0, 4096, 3, &a); grTexDownloadMipMap(1, 4096, 3, &b); grTexSource(1, 4096, 3, &b);
    grTexClampMode(0, 0, 0); grTexClampMode(1, 0, 0); grTexCombine(1, 1, 0, 1, 0, 0, 0); guColorCombineFunction(4); GrVertex q[4];
    static const struct { int fn, fac; } c[] = { { 1, 0 }, { 3, 8 }, { 3, 1 }, { 3, 9 }, { 4, 8 }, { 6, 8 }, { 7, 1 }, { 7, 9 }, { 3, 2 } };
    for (int diff = 0; diff < 2; diff++) for (int k = 0; k < 9; k++) {
        static char nm[60]; snprintf(nm, sizeof nm, "unit 0 function %d factor %d, %s s and t", c[k].fn, c[k].fac, diff ? "two" : "one"); what = nm;
        grHints(0, diff ? HINT_ST_DIFF_TMU1 : 0); grTexCombine(0, c[k].fn, c[k].fac, c[k].fn, c[k].fac, 0, 0); grBufferClear(0x123456, 0, 0);
        for (int e = 0; e < 4; e++) { float s = e == 1 || e == 2 ? 256.0f : 0, t = e > 1 ? 256.0f : 0; q[e] = T(100 + s, 100 + t, 2 + e, s, t); q[e].tmuvtx[1].sow = (256 - s) / (2 + e); q[e].tmuvtx[1].tow = t / (2 + e); }
        for (int e = 0; e < 4; e++) { float w = q[e].oow; q[e].oow = 0.5f; q[e].tmuvtx[0].sow *= 0.5f / w; q[e].tmuvtx[0].tow *= 0.5f / w; q[e].tmuvtx[1].sow *= 0.5f / w; q[e].tmuvtx[1].tow *= 0.5f / w; }
        grDrawPolygonVertexList(4, q); grab();
        for (int e = 0; e < 4; e++) {
            int xx = e & 1, yy = e >> 1; u32 l = hue[0][yy * 2 + xx], o = hue[1][yy * 2 + (diff ? 1 - xx : xx)], out = 0;
            for (int ch = 0; ch < 3; ch++) {
                static const int sh[3] = { 11, 5, 0 }, mx[3] = { 31, 63, 31 }; float L = (float)(l >> sh[ch] & mx[ch]) / mx[ch], O = (float)(o >> sh[ch] & mx[ch]) / mx[ch];
                int fc = c[k].fac & 7; float F = fc == 1 ? L : fc == 2 ? 1 : 0; if (c[k].fac & 8) F = 1 - F;
                float v = c[k].fn == 1 ? L : c[k].fn == 3 ? F * O : c[k].fn == 4 ? F * O + L : c[k].fn == 6 ? F * (O - L) : F * (O - L) + L;
                out = out << 8 | (u32)lrintf((v < 0 ? 0 : v > 1 ? 1 : v) * 255);
            }
            want(164 + xx * 128, 164 + yy * 128, out, 3);
        }
    }
    what = "each unit's own palette"; static u8 one[16384]; memset(one, 7, sizeof one); u32 p0[256] = { 0 }, p1[256] = { 0 }; p0[7] = 0x0000ff; p1[7] = 0xff0000;
    GrTexInfo pi = { 7, 7, 3, 5, one }; for (int u = 0; u < 2; u++) { grTexDownloadMipMap(u, 8192, 3, &pi); grTexSource(u, 8192, 3, &pi); grTexDownloadTable(u, 2, u ? p1 : p0); }
    grTexCombine(0, 4, 8, 4, 8, 0, 0); grBufferClear(0, 0, 0); grDrawPolygonVertexList(4, q); grab(); want(200, 200, 0xff00ff, 0);
    what = "a board with one unit"; settings.tmus = 1; open_(what, 7, 0); GrHwConfiguration h; grSstQueryHardware(&h); ok(h.sst[0].u.voodoo.nTexelfx == 1, "says so"); ok(guTexMemQueryAvail(1) == 0, "no memory"); settings.tmus = 2;
}

static void t_state(void) {
    open_("state save and restore", 7, 0); GrState s; grColorCombine(1, 0, 1, 2, 0); grConstantColorValue(0x00ff00); grGlideGetState(&s);
    grConstantColorValue(0xff0000); grCullMode(1); grBufferClear(0, 0, 0); rect(0, 0, 50, 50, 0); grGlideSetState(&s); rect(100, 0, 150, 50, 0); grab(); want(20, 20, 0xff0000, 0); want(120, 20, 0x00ff00, 0);
    ok(sizeof(state_t) <= sizeof(GrState), "fits GrState");
    what = "state changes with no effect cost nothing"; rect(0, 0, 9, 9, 0); grSstIdle(); uint64_t n = host.dwords; for (int k = 0; k < 50; k++) { grCullMode(2); grAlphaBlendFunction(1, 5, 1, 5); grCullMode(0); grAlphaBlendFunction(4, 0, 4, 0); rect(0, 0, 9, 9, 0); } grSstIdle(); ok(host.dwords - n <= 50 * 6, "bytes");
}

static void t_look(void) {
    what = "picture settings reach the Pi"; settings.look = GS_LOOK_PUT(1, GS_LOOK_16BIT) | GS_LOOK_PUT(3, GS_LOOK_AA); ok(grSstWinOpen(0, 7, 0, 0, 0, 2, 1), "opens");
    grBufferClear(0x505050, 0, 0); grab(); want(9, 9, 0x525152, 1); settings.look = 0; grSstWinClose();
    what = "and are gone without them"; ok(grSstWinOpen(0, 7, 0, 0, 0, 2, 1), "opens"); grBufferClear(0x505050, 0, 0); grab(); want(9, 9, 0x505050, 0); grSstWinClose();
}
static int seen[8], nseen; static void intro(int w) { if (nseen < 8) seen[nseen++] = w; }
static void t_intro(void) {
    what = "the start-up animation is asked for"; render_intro = intro; settings.look = GS_LOOK_PUT(1, GS_LOOK_AA); settings.intro = 2; nseen = 0; ok(grSstWinOpen(0, 7, 0, 0, 0, 2, 1), "opens"); grSstIdle(); ok(nseen == 2 && seen[0] == -1 && seen[1] == 2, "once, after the opening");
    grBufferClear(0x505050, 0, 0); ok(nseen == 2, "a drawing does not end it"); grBufferSwap(1); grSstIdle(); ok(nseen == 3 && seen[2] == 0, "the first picture does"); grSstWinClose();
    what = "switched off"; settings.look = 0; settings.intro = 0; nseen = 0; ok(grSstWinOpen(0, 7, 0, 0, 0, 2, 1), "opens"); grSstIdle(); ok(nseen == 1 && seen[0] == -1, "not asked for"); grSstWinClose(); settings.intro = 1; render_intro = NULL;
}
static void t_name(void) {
    static const char *in[] = { "C:\\QUAKE\\QGLIDE.EXE", "DEMOFX.EXE", "D:game.exe", "C:\\A\\1234567890123456789012345678901234567890.exe", "C:\\A\\\"<b>.exe", "C:\\DIR\\", 0 }, *out[] = { "QGLIDE.EXE", "DEMOFX.EXE", "game.exe", "12345678901234567890123456789012", "__b_.exe", "", "" };
    what = "the program's name"; uint32_t bad = rstats.bad, unknown = rstats.unknown;
    for (int i = 0; i < 7; i++) { host.name = in[i]; ok(grSstWinOpen(0, 7, 0, 0, 0, 2, 1), "opens"); grSstIdle(); ok(!strcmp(render_name(), out[i]), "the wrong name"); grSstWinClose(); }
    ok(rstats.bad == bad && rstats.unknown == unknown, "refused"); host.name = NULL;
}
static void t_speed(void) {
    what = "the Pi's speed is asked for"; render_speed = intro; settings.look = GS_LOOK_PUT(1, GS_LOOK_AA); settings.speed = GS_SPEED_PUT(1150, 325); nseen = 0; ok(grSstWinOpen(0, 7, 0, 0, 0, 2, 1), "opens"); grSstIdle(); ok(nseen == 2 && seen[0] == -1 && seen[1] == (int)GS_SPEED_PUT(1150, 325), "once, after the opening"); grSstWinClose();
    what = "normal"; settings.look = 0; settings.speed = 0; nseen = 0; ok(grSstWinOpen(0, 7, 0, 0, 0, 2, 1), "opens"); grSstIdle(); ok(nseen == 1 && seen[0] == -1, "not asked for"); grSstWinClose(); render_speed = NULL;
}
static void t_flow(void) {
    host.speed = 40; open_("a slow Pi", 7, 0); GrTexInfo i = { 0, 0, 3, 10, tex };
    for (int k = 0; k < 24; k++) grTexDownloadMipMap(0, (u32)k * 131072, 3, &i);       // 3 MB through a 256 KB buffer
    for (int k = 0; k < 20; k++) { grBufferSwap(1); ok(grBufferNumPending() <= 2, "at most two frames ahead"); }
    host.speed = 0; grSstWinClose(); ok(!drv.open, "closed");
    what = "the Pi is missing"; host.no_pi = 1; settings.wait = 1; ok(!grSstWinOpen(0, 7, 0, 0, 0, 2, 1), "open fails"); ok(strstr(host.log, "Pi is not ready"), "says why"); host.no_pi = 0;
    what = "the Pi stops"; ok(grSstWinOpen(0, 7, 0, 0, 0, 2, 1), "opens again"); host.stuck = 1; for (int k = 0; k < 8; k++) { rect(0, 0, 9, 9, 0); grBufferSwap(1); } ok(strstr(host.log, "stopped"), "gives up and says so"); grGlideShutdown(); host.stuck = 0;
    what = "a clock that has stopped"; host.log[0] = 0; ok(grSstWinOpen(0, 7, 0, 0, 0, 2, 1), "opens"); host.clock = 4000000000u; host.stuck = 1; for (int k = 0; k < 4; k++) { rect(0, 0, 9, 9, 0); grBufferSwap(1); } ok(strstr(host.log, "stopped"), "gives up all the same"); grGlideShutdown(); host.stuck = 0;
    // The Pi may take seconds over a game's first picture, and a quick bus gives 3 million looks in each of them
    what = "a quick bus and a late Pi"; host.log[0] = 0; host.clock = 3000000; ok(grSstWinOpen(0, 7, 0, 0, 0, 2, 1), "opens"); host.late = 8; for (int k = 0; k < 4; k++) { grBufferClear(0x112233, 0, 0); grBufferSwap(1); } ok(!stream_dead(), "waits for it");
    grBufferClear(0x335577, 0, 0); host.late = 8; grab(); want(1, 1, 0x335577, 0); ok(!stream_dead(), "and when idle"); grGlideShutdown(); host.clock = 0;
    ok(grSstWinOpen(0, 7, 0, 0, 0, 2, 1), "recovers"); grBufferClear(0x445566, 0, 0); grab(); want(1, 1, 0x445566, 0); grGlideShutdown();
}

static void t_copy(void) {
    static const u32 to_front[7] = { 0, 0, 0, 100, 50, 200, 100 }, back[7] = { 1, 200, 100, 100, 50, 0, 0 }, wrong[7] = { 0, 600, 0, 100, 50, 0, 0 };
    what = "copy between the pictures"; grSstWinOpen(0, 7, 0, 0, 0, 2, 1); grBufferClear(0, 0, 0xffff); grBufferSwap(1); grBufferClear(0x00ff00, 0, 0xffff);
    lfb_copy(to_front); lfb_copy(wrong); grBufferClear(0x0000ff, 0, 0xffff); lfb_copy(back); grab(); want(50, 20, 0x00ff00, 0); want(150, 20, 0x0000ff, 0); want(620, 20, 0x0000ff, 0); grSstWinClose();
}
/* A whole texture on every surface, as in Need for Speed II SE: its corners take no bytes. The same picture must come out when they are sent whole. */
extern int corners_off;
static void t_texture_corners(void) {
    for (int n = 0; n < 24; n++) {
        static char nm[80]; static uint8_t other[1024 * 1024 * 4]; uint64_t sent[2]; uint32_t bad0 = rstats.bad + rstats.unknown; snprintf(nm, sizeof nm, "corners of the texture, scene %d", n);
        for (int with = 0; with < 2; with++) {
            corners_off = !with; open_(nm, 7, n & 1); srand((unsigned)n + 1); GrTexInfo i = { 2, 2, 3, 10, tex }; for (int k = 0; k < 64 * 64; k++) ((u16 *)tex)[k] = (u16)((k & 63) / 2 | (k >> 6) << 5 | (k >> 1 & 31) << 11);
            grTexDownloadMipMap(0, 0, 3, &i); grTexSource(0, 0, 3, &i); grTexClampMode(0, 0, 0); grTexCombine(0, 1, 0, 1, 0, 0, 0); guColorCombineFunction(n & 2 ? 4 : 6); grDepthBufferMode(n & 4 ? 1 : 0); grSstIdle(); uint64_t d0 = host.dwords; grBufferClear(0x203040, 0, 65535);
            for (int k = 0; k < 120; k++) {
                GrVertex v[4]; float x = rnd(-20, 560), y = rnd(-20, 420); int turn = rand() & 3; static const float near_[6] = { 254.9375f, 15.9375f, 16, 1, 254, 128 };
                for (int j = 0; j < 4; j++) { int c = (j ^ j >> 1) ^ turn, r = rand() % 24; float s = r < 6 ? near_[r] : c & 1 ? 255 : 0, t = r >= 6 && r < 12 ? near_[r - 6] : c >> 1 ? 255 : 0; v[j] = T(x + (j == 1 || j == 2) * 60.0f, y + (j > 1) * 50.0f, n & 8 ? rnd(1, 20) : 1, s, t); v[j].r = v[j].g = v[j].b = (float)(60 + k); v[j].a = 255; }
                grDrawTriangle(&v[0], &v[1], &v[2]); grDrawTriangle(&v[0], &v[2], &v[3]);
            }
            grSstIdle(); sent[with] = host.dwords - d0; grab(); if (!with) memcpy(other, px, sizeof other); else { int off = 0; for (size_t k = 0; k < sizeof other; k++) off += px[k] != other[k]; ok(!off, "the same picture"); } grGlideShutdown(); corners_off = 0;
        }
        ok(rstats.bad + rstats.unknown == bad0, "understood"); if (!(n & 6)) ok(sent[1] * 100 < sent[0] * 90, "fewer bytes"); if (!n) printf("  a texture's corners: %d%% of the bytes\n", (int)(sent[1] * 100 / sent[0]));
    }
}
/* Triangles between the middles of the pixels are left out. The check works out for itself, in whole 16ths, which middles lie in or on each of them. */
static int touches(const int *x, const int *y) {
    for (int py = 8; py < 16 * 40; py += 16) for (int px_ = 8; px_ < 16 * 40; px_ += 16) {
        int plus = 0, minus = 0;
        for (int k = 0; k < 3; k++) { int n = (k + 1) % 3, e = (x[n] - x[k]) * (py - y[k]) - (y[n] - y[k]) * (px_ - x[k]); plus |= e > 0; minus |= e < 0; }
        if (!(plus && minus)) return 1;
    }
    return 0;
}
#include "shape_api.h"
static void t_small(void) {
    static mesh_api_t m; int left = 0, none = 0, wrong = 0, mesh_left = 0, mesh_wrong = 0; open_("triangles between the pixels", 7, 0); srand(5);
    GrTexInfo i = { 2, 2, 3, 10, tex }; grTexDownloadMipMap(0, 0, 3, &i); grTexSource(0, 0, 3, &i); grTexCombine(0, 1, 0, 1, 0, 0, 0); guColorCombineFunction(4);      // what a mesh can do
    if ((size_t)&m == (u32)(size_t)&m) grHints(HINT_MESH, (u32)(size_t)&m); else printf("  not low in memory: the meshes' own test is left out\n");
    for (int n = 0; n < 20000; n++) {
        int x[3], y[3], x0 = 64 + rand() % 400, y0 = 64 + rand() % 400, size = 2 + rand() % 40; u32 was; GrVertex v[3]; mesh_corner_t c[3]; memset(c, 0, sizeof c);
        for (int k = 0; k < 3; k++) { x[k] = x0 + rand() % size; y[k] = y0 + rand() % size; v[k] = V((float)x[k] / 16 + rnd(-.03f, .03f), (float)y[k] / 16 + rnd(-.03f, .03f), 255, 0, 0, 255); c[k].x = x[k]; c[k].y = y[k]; c[k].w = GS_STEP(0x3f800000u); c[k].c = 0xffff0000; }
        if (!((x[1] - x[0]) * (y[2] - y[0]) - (y[1] - y[0]) * (x[2] - x[0]))) continue;
        int in = touches(x, y); none += !in;
        looks_again(); was = drv.tris_out; if (n & 1) grDrawTriangle(&v[0], &v[1], &v[2]); else grDrawPolygonVertexList(3, v);
        if (drv.tris_out == was) { left++; wrong += in; }
        if (m.start) { int sent; ok(m.start(), "meshes"); was = drv.tris_out; if (n % 3 == 0) m.tri(&c[0], &c[1], &c[2]); else if (n % 3 == 1) m.strip(c, 3); else m.fan(c, 3, n % 3 - 1); sent = drv.tris_out != was; mesh_left += !sent; mesh_wrong += !sent && in; }
    }
    ok(!wrong && !mesh_wrong, "one that shows was left out"); ok(left * 10 > none * 5 && left < none * 11 / 10, "about as many as can be"); ok(!m.start || mesh_left == left, "a mesh leaves out the same ones");
    printf("  triangles between the pixels: %d of %d left out, %d in a mesh\n", left, none, mesh_left);
    GrVertex a = V(100.6f, 100.1f, 0, 0, 0, 0), b = V(101.4f, 100.2f, 0, 0, 0, 0), c = V(101, 103, 0, 0, 0, 0), q[4] = { a, b, c, V(100.7f, 102.5f, 0, 0, 0, 0) }; u32 was;
    what = "a polygon between them"; looks_again(); was = drv.tris_out; grDrawPolygonVertexList(4, q); ok(drv.tris_out == was, "left out"); q[3].x = 100.3f; grDrawPolygonVertexList(4, q); ok(drv.tris_out == was + 2, "sent whole if one part shows");
    what = "a game that gains nothing"; looks_again(); for (int k = 0; k < 64; k++) { GrVertex d = V(101, 100, 0, 0, 0, 0), e = V(103, 100, 0, 0, 0, 0), f = V(101, 103, 0, 0, 0, 0); grDrawTriangle(&d, &e, &f); }
    was = drv.tris_out; grDrawTriangle(&a, &b, &c); ok(drv.tris_out == was + 1, "stops looking"); grab(); was = drv.tris_out; grDrawTriangle(&a, &b, &c); ok(drv.tris_out == was, "until the next frame");
    for (int k = 0; k < 4; k++) {
        what = "when the Pi draws finer"; settings.look = k == 0 ? GS_LOOK_PUT(4, GS_LOOK_AA) : k == 1 ? GS_LOOK_PUT(1, GS_LOOK_SIZE) : k == 2 ? GS_LOOK_PUT(1, GS_LOOK_DOUBLE) : GS_LOOK_PUT(1, GS_LOOK_16BIT); ok(grSstWinOpen(0, 7, 0, 0, 0, 2, 1), "opens");
        was = drv.tris_out; grDrawTriangle(&a, &b, &c); ok(drv.tris_out == was + (k < 3), "every triangle is sent, and only then"); grSstWinClose(); settings.look = 0;
    }
}
int main(int argc, char **argv) {
    unsigned fbo; GrHwConfiguration c;
    if (argc > 1) host.record = fopen(argv[1], "wb");
    if (!offscreen_open(640, 480, &fbo) || !render_init(640, 480, fbo, NULL)) return 1;
    what = "hardware query"; ok(grSstQueryHardware(&c) && c.num_sst == 1 && c.sst[0].type == 0 && c.sst[0].u.voodoo.tmu[0].tmuRam == 4, "one Voodoo");
    ok(sizeof(GrVertex) == 60 && sizeof(GuNccTable) == 112, "structure sizes");
    t_name(); t_memory(); t_basic(); t_cull(); t_texture(); t_gutex(); t_3df(); t_fog(); t_depth(); t_depth_writes(); t_busy(); t_lfb_pipe(); t_read(); t_glide21(); t_lfb(); t_kept(); t_same_texture(); t_palettes(); t_two_ws(); t_from_w(); t_lines(); t_texture_corners(); t_big_polygons(); t_two_units(); t_state(); t_small(); t_same(); t_copy(); t_look(); t_intro(); t_speed(); t_flow();
    ok(!rstats.bad && !rstats.unknown, "no damaged commands at all");
    printf("driver: %s, %d checks, %d failed\n", fails ? "FAILED" : "ok", checks, fails);
    return fails != 0;
}
