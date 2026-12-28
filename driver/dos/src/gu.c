/* Helpers Glide offers on top of itself: the simple texture manager, .3DF files, fog tables. */
#include "drv.h"

extern void GAPI grTexDownloadMipMapLevel(int, u32, int, int, int, int, u32, void *);
extern void GAPI grTexSource(int, u32, u32, GrTexInfo *);
extern void GAPI grTexFilterMode(int, int, int);
extern void GAPI grTexClampMode(int, int, int);
extern void GAPI grTexMipMapMode(int, int, FxBool);
extern void GAPI grTexLodBiasValue(int, float);
extern void GAPI grTexCombine(int, int, int, int, int, FxBool, FxBool);

/* ------------------------------------------------------------------ guTex */
#define MAX_MM 1024
static GrMipMapInfo mm[MAX_MM];
static float mm_bias[MAX_MM];
static u32 mm_next, mm_used[2];                /* bytes taken, for each texture unit */

void gutex_reset(void) { mm_next = mm_used[0] = mm_used[1] = 0; drv.s.mm_current[0] = drv.s.mm_current[1] = -1; }
static int ok(u32 id) { return id < mm_next; }
/* tmu_base_address is where a 256-texel level would start, as in 3dfx's own driver. */
static u32 above(const GrMipMapInfo *m) { return m->lod_max ? tex_mem(m->lod_max - 1, 0, m->aspect_ratio, m->format, 3) : 0; }

u32 GAPI guTexAllocateMemory(int tmu, u8 mask, int w, int h, int format, int mip, int small_lod, int large_lod, int aspect,
                             int sclamp, int tclamp, int minf, int magf, float bias, FxBool trilinear) {
    GrMipMapInfo *m; u32 n;
    if (tmu < 0 || tmu >= settings.tmus || mm_next >= MAX_MM || small_lod < 0 || small_lod > 8 || large_lod < 0 || large_lod > small_lod || aspect < 0 || aspect > 6) return NULL_MIPMAP;
    n = tex_mem(small_lod, large_lod, aspect, format, 3);
    if (mm_used[tmu] < 0x200000u && mm_used[tmu] + n > 0x200000u) mm_used[tmu] = 0x200000u;       /* a rule of the real chip some games count on */
    if (mm_used[tmu] + n > GS_TEXMEM_SIZE) return NULL_MIPMAP;
    m = &mm[mm_next];
    m->sst = 0; m->valid = 1; m->width = w; m->height = h; m->aspect_ratio = aspect; m->data = 0; m->format = format;
    m->mipmap_mode = mip; m->magfilter_mode = magf; m->minfilter_mode = minf; m->s_clamp_mode = sclamp; m->t_clamp_mode = tclamp;
    m->lod_min = small_lod; m->lod_max = large_lod; m->tmu = tmu; m->odd_even_mask = mask; m->trilinear = trilinear;
    m->lod_bias = (u32)f2i(bias * 4.0f) & 63; mm_bias[mm_next] = bias;
    m->tmu_base_address = mm_used[tmu] - above(m);
    mm_used[tmu] += n;
    return mm_next++;
}
FxBool GAPI guTexChangeAttributes(u32 id, int w, int h, int format, int mip, int small_lod, int large_lod, int aspect, int sclamp, int tclamp, int minf, int magf) {
    GrMipMapInfo *m; u32 start;
    if (!ok(id)) return 0;
    m = &mm[id]; start = m->tmu_base_address + above(m);
    if (w != -1) m->width = w;
    if (h != -1) m->height = h;
    if (format != -1) m->format = format;
    if (mip != -1) m->mipmap_mode = mip;
    if (small_lod != -1) m->lod_min = small_lod;
    if (large_lod != -1) m->lod_max = large_lod;
    if (aspect != -1) m->aspect_ratio = aspect;
    if (sclamp != -1) m->s_clamp_mode = sclamp;
    if (tclamp != -1) m->t_clamp_mode = tclamp;
    if (minf != -1) m->minfilter_mode = minf;
    if (magf != -1) m->magfilter_mode = magf;
    m->tmu_base_address = start - above(m);
    return 1;
}
static u32 level_bytes(const GrMipMapInfo *m, int lod) {
    u32 w = 256u >> lod, h = w;
    if (m->aspect_ratio < 3) h >>= 3 - m->aspect_ratio;
    if (m->aspect_ratio > 3) w >>= m->aspect_ratio - 3;
    return (w ? w : 1) * (h ? h : 1) << (m->format >= 8);
}
void GAPI guTexDownloadMipMapLevel(u32 id, int lod, const void **src) {
    GrMipMapInfo *m;
    if (!ok(id) || lod < 0 || lod > 8) return;
    m = &mm[id];
    grTexDownloadMipMapLevel(m->tmu, m->tmu_base_address + above(m), lod, m->lod_max, m->aspect_ratio, m->format, 3, (void *)*src);
    *src = (const u8 *)*src + level_bytes(m, lod);
}
void GAPI guTexDownloadMipMap(u32 id, const void *src, const GuNccTable *t) {
    GrMipMapInfo *m; int lod;
    if (!ok(id)) return;
    m = &mm[id]; m->data = (void *)src;
    if (t && (m->format == FMT_YIQ || m->format == FMT_AYIQ)) m->ncc_table = *t;
    for (lod = m->lod_max; lod <= m->lod_min; lod++) guTexDownloadMipMapLevel(id, lod, &src);
}
void GAPI guTexSource(u32 id) {
    GrMipMapInfo *m; GrTexInfo i;
    if (!ok(id)) return;
    m = &mm[id]; drv.s.mm_current[m->tmu] = (int)id;
    i.smallLod = m->lod_min; i.largeLod = m->lod_max; i.aspectRatio = m->aspect_ratio; i.format = m->format; i.data = 0;
    if (m->format == FMT_YIQ || m->format == FMT_AYIQ) tex_set_ncc(m->tmu, m->ncc_table.packed);
    grTexSource(m->tmu, m->tmu_base_address + above(m), 3, &i);
    grTexFilterMode(m->tmu, m->minfilter_mode, m->magfilter_mode);
    grTexClampMode(m->tmu, m->s_clamp_mode, m->t_clamp_mode);
    grTexMipMapMode(m->tmu, m->mipmap_mode, 0);
    grTexLodBiasValue(m->tmu, mm_bias[id]);
}
u32 GAPI guTexGetCurrentMipMap(int tmu) { return tmu < 0 || tmu >= settings.tmus ? NULL_MIPMAP : (u32)drv.s.mm_current[tmu]; }
GrMipMapInfo *GAPI guTexGetMipMapInfo(u32 id) { return id < MAX_MM ? &mm[id] : 0; }
u32 GAPI guTexMemQueryAvail(int tmu) { return tmu < 0 || tmu >= settings.tmus ? 0 : GS_TEXMEM_SIZE - mm_used[tmu]; }
void GAPI guTexMemReset(void) { gutex_reset(); }

void GAPI guTexCombineFunction(int tmu, int fn) {
    static const u8 t[11][3] = { { FN_ZERO, 0, 0 }, { FN_LOCAL, 0, 0 }, { FN_SCALE, FAC_ONE, 0 }, { FN_SCALE_ADD, FAC_ONE, 0 }, { FN_SCALE, FAC_LOCAL, 0 },
        { FN_SCALE_SUB, FAC_ONE, 0 }, { FN_BLEND, 12, 0 }, { FN_BLEND, 4, 0 }, { FN_BLEND, 13, 0 }, { FN_BLEND, 5, 0 }, { FN_ZERO, 0, 1 } };
    if (fn >= 0 && fn < 11) grTexCombine(tmu, t[fn][0], t[fn][1], t[fn][0], t[fn][1], t[fn][2], t[fn][2]);
}
void GAPI grTexCombineFunction(int tmu, int fn) { guTexCombineFunction(tmu, fn); }

/* ------------------------------------------------------------------ .3DF files */
static u8 fbuf[2048]; static int ffile, fpos, flen;
static int getb(void) { if (fpos == flen) { flen = hw_read(ffile, fbuf, sizeof fbuf); fpos = 0; if (flen <= 0) { flen = 0; return -1; } } return fbuf[fpos++]; }
static u32 get16(void) { u32 a = (u32)getb() & 255; return a << 8 | ((u32)getb() & 255); }
static u32 get32(void) { u32 a = get16(); return a << 16 | get16(); }

static int word(char *o, int n) {
    int c, i = 0;
    do c = getb(); while (c == ' ' || c == '\t' || c == '\r' || c == '\n');
    while (c > ' ') { if (i < n - 1) o[i++] = (char)(c >= 'a' && c <= 'z' ? c - 32 : c); c = getb(); }
    o[i] = 0;
    while (c == '\r') c = getb();
    return c;                       /* what ended the word */
}
static int number(int *end) { char b[12]; int i, v = 0; *end = word(b, sizeof b); for (i = 0; b[i] >= '0' && b[i] <= '9'; i++) v = v * 10 + b[i] - '0'; return v; }
static int equal(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return *a == *b; }
static int lod_of(int size) { int l; for (l = 0; l < 9; l++) if (256 >> l == size) return l; return -1; }

static int header(const char *name, Gu3dfInfo *o) {
    static const struct { char name[10]; u8 fmt; } f[] = { { "RGB332", 0 }, { "YIQ", 1 }, { "A8", 2 }, { "I8", 3 }, { "AI44", 4 }, { "P8", 5 },
        { "ARGB8332", 8 }, { "AYIQ8422", 9 }, { "RGB565", 10 }, { "ARGB1555", 11 }, { "ARGB4444", 12 }, { "AI88", 13 }, { "AP88", 14 } };
    char w[12]; int i, e, small_, large_, aw, ah, fmt = -1;
    ffile = hw_open(name); fpos = flen = 0;
    if (ffile < 0) return 0;
    word(w, sizeof w); if (!equal(w, "3DF")) return 0;
    word(w, sizeof w);                                            /* v1.0 */
    word(w, sizeof w); for (i = 0; i < 13; i++) if (equal(w, f[i].name)) fmt = f[i].fmt;
    word(w, sizeof w); word(w, sizeof w); small_ = number(&e); large_ = number(&e);
    word(w, sizeof w); word(w, sizeof w); aw = number(&e); ah = number(&e);
    if (fmt < 0 || e != '\n' || lod_of(small_) < 0 || lod_of(large_) < 0 || aw < 1 || ah < 1) return 0;
    for (i = 0; i < 4; i++) { if (aw == ah << i) { o->aspect_ratio = 3 - i; break; } if (ah == aw << i) { o->aspect_ratio = 3 + i; break; } }
    if (i == 4) return 0;
    o->format = fmt; o->small_lod = lod_of(small_); o->large_lod = lod_of(large_);
    o->width = (u32)(aw >= ah ? large_ : large_ >> i); o->height = (u32)(ah >= aw ? large_ : large_ >> i);
    return 1;
}
static u32 host_bytes(const Gu3dfInfo *o) {
    GrMipMapInfo m; u32 n = 0; int l;
    m.aspect_ratio = o->aspect_ratio; m.format = o->format;
    for (l = o->large_lod; l <= o->small_lod; l++) n += level_bytes(&m, l);
    return n;
}
FxBool GAPI gu3dfGetInfo(const char *name, Gu3dfInfo *o) {
    int r = header(name, o);
    if (ffile >= 0) hw_close(ffile);
    if (r) o->mem_required = host_bytes(o);
    return r;
}
FxBool GAPI gu3dfLoad(const char *name, Gu3dfInfo *o) {
    int r = header(name, o), i, k; u32 n;
    if (r) {
        if (o->format == FMT_YIQ || o->format == FMT_AYIQ) {
            GuNccTable *t = &o->table.ncc;
            for (i = 0; i < 16; i++) t->y[i] = (u8)get16();
            for (i = 0; i < 4; i++) for (k = 0; k < 3; k++) t->i[i][k] = (s16)(get16() & 0x1ff);
            for (i = 0; i < 4; i++) for (k = 0; k < 3; k++) t->q[i][k] = (s16)(get16() & 0x1ff);
            for (i = 0; i < 4; i++) {
                t->packed[i] = t->y[i * 4] | (u32)t->y[i * 4 + 1] << 8 | (u32)t->y[i * 4 + 2] << 16 | (u32)t->y[i * 4 + 3] << 24;
                t->packed[4 + i] = (u32)t->i[i][0] << 18 | (u32)t->i[i][1] << 9 | (u32)t->i[i][2];
                t->packed[8 + i] = (u32)t->q[i][0] << 18 | (u32)t->q[i][1] << 9 | (u32)t->q[i][2];
            }
        } else if (o->format == FMT_P8 || o->format == FMT_AP88) for (i = 0; i < 256; i++) o->table.palette[i] = get32();
        n = host_bytes(o);
        if (o->format < 8) { u8 *d = (u8 *)o->data; while (n--) { k = getb(); if (k < 0) { r = 0; break; } *d++ = (u8)k; } }
        else { u16 *d = (u16 *)o->data; for (n >>= 1; n; n--) { k = getb(); if (k < 0) { r = 0; break; } *d++ = (u16)(k << 8 | (getb() & 255)); } }
    }
    if (ffile >= 0) hw_close(ffile);
    return r;
}

/* ------------------------------------------------------------------ fog */
float GAPI guFogTableIndexToW(int i) { return (float)(8u << (i >> 2)) / (float)(8 - (i & 3)); }
/* e to the power -x, without the C library. */
static float exp_neg(float x) {
    int n = 0; float t, r;
    if (!(x > 0)) return 1.0f;
    if (x > 80.0f) return 0.0f;
    while (x > 0.25f) { x *= 0.5f; n++; }
    t = -x; r = 1.0f + t * (1.0f + t * (0.5f + t * (1.0f / 6 + t * (1.0f / 24 + t * (1.0f / 120)))));
    while (n--) r *= r;
    return r;
}
static u8 fog_byte(float f) { int v = f2i(f * 255.0f - 0.5f); return (u8)(v < 0 ? 0 : v > 255 ? 255 : v); }
static void fog_exp(u8 *t, float density, int squared) {
    int i; float d = density * guFogTableIndexToW(63), scale = 1.0f / (1.0f - exp_neg(squared ? d * d : d));
    for (i = 0; i < 64; i++) { d = density * guFogTableIndexToW(i); t[i] = fog_byte((1.0f - exp_neg(squared ? d * d : d)) * scale); }
}
void GAPI guFogGenerateExp(u8 *t, float density) { fog_exp(t, density, 0); }
void GAPI guFogGenerateExp2(u8 *t, float density) { fog_exp(t, density, 1); }
void GAPI guFogGenerateLinear(u8 *t, float n, float f) {
    int i;
    for (i = 0; i < 64; i++) { float w = guFogTableIndexToW(i), v; if (w > 65535.0f) w = 65535.0f; v = (w - n) / (f - n); t[i] = fog_byte(v < 0 ? 0 : v > 1 ? 1 : v); }
}

/* ------------------------------------------------------------------ odds and ends */
u32 GAPI guEndianSwapWords(u32 v) { return v >> 16 | v << 16; }
u16 GAPI guEndianSwapBytes(u16 v) { return (u16)(v >> 8 | v << 8); }
u16 *GAPI guTexCreateColorMipMap(void) {
    static const u16 c[9] = { 0xF800, 0x07E0, 0x001F, 0xFFFF, 0, 0xF800, 0x07E0, 0x001F, 0xFFFF };
    u16 *d = (u16 *)hw_alloc(87381 * 2 + 2), *p = d; int l, n;
    if (d) for (l = 0; l < 9; l++) for (n = (256 >> l) * (256 >> l); n; n--) *p++ = c[l];
    return d;
}
int GAPI guEncodeRLE16(void *dst, void *src, u32 w, u32 h) {
    const u16 *s = (const u16 *)src; u32 *d = (u32 *)dst, n = w * h; int bytes = 0;
    while (n) { u32 k = 1; while (k < n && k < 32767 && s[k] == s[0]) k++; if (d) *d++ = k << 16 | s[0]; bytes += 4; s += k; n -= k; }
    return bytes;
}
