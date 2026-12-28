/* Texture memory. Glide games choose the addresses themselves; the Pi keeps a copy of the 4 MB. */
#include "drv.h"

static u32 pal[256], ncc[2][12], ncc_on_pi[12];
static int pal_dirty, ncc_dirty;

static void level_size(int lod, int aspect, u32 *w, u32 *h) {
    *w = *h = 256u >> lod;
    if (aspect < 3) *h >>= 3 - aspect;
    if (aspect > 3) *w >>= aspect - 3;
    if (!*w) *w = 1;
    if (!*h) *h = 1;
}
static u32 level_bytes(int lod, int aspect, int format) { u32 w, h; level_size(lod, aspect, &w, &h); return w * h << (format >= 8); }

/* Where the Pi expects a level: largest first, each padded to 4 bytes. */
u32 tex_level_offset(int large, int lod, int aspect, int format) {
    u32 n = 0;
    for (; large < lod; large++) n += (level_bytes(large, aspect, format) + 3) & ~3u;
    return n;
}
/* What Glide says a texture needs: at least 4 texels a level, so never less than the Pi uses. */
u32 tex_mem(int small_lod, int large, int aspect, int format, u32 even_odd) {
    u32 n = 0, w, h;
    for (; large <= small_lod; large++) {
        if (even_odd == 1 && (large & 1)) continue;
        if (even_odd == 2 && !(large & 1)) continue;
        level_size(large, aspect, &w, &h);
        /* The chip stores levels one texel high as if they were two high. */
        n += w * h < 4 ? 4 : (w == 1 || h == 1) && w * h > 1 ? w * h * 2 : w * h;
    }
    if (format >= 8) n <<= 1;
    return (n + 7) & ~7u;
}
static int bad(int small_lod, int large, int aspect) { return small_lod < 0 || small_lod > 8 || large < 0 || large > small_lod || aspect < 0 || aspect > 6; }

void tex_multi_reset(void);
void tex_reset(void) { int i; tex_multi_reset(); pal_dirty = ncc_dirty = 1; for (i = 0; i < 12; i++) ncc_on_pi[i] = 0; }

void tex_flush(void) {
    int f = drv.s.reg[GS_R_TEXFORMAT] & 15, i, diff = 0;
    if ((f == FMT_P8 || f == FMT_AP88) && pal_dirty) {
        u32 *p;
        prim_close();
        p = cmd_begin(GS_PALETTE, 0, 256);
        for (i = 0; i < 256; i++) p[i] = pal[i];
        pal_dirty = 0;
    } else if ((f == FMT_YIQ || f == FMT_AYIQ) && ncc_dirty) {
        const u32 *t = ncc[drv.s.ncc_sel & 1];
        for (i = 0; i < 12; i++) if (ncc_on_pi[i] != t[i]) diff = 1;
        if (diff) {
            u32 *p;
            prim_close();
            p = cmd_begin(GS_NCC, 0, 12);
            for (i = 0; i < 12; i++) p[i] = ncc_on_pi[i] = t[i];
        }
        ncc_dirty = 0;
    }
}

u32 GAPI grTexMinAddress(int tmu) { (void)tmu; return 0; }
u32 GAPI grTexMaxAddress(int tmu) { (void)tmu; return GS_TEXMEM_SIZE - 8; }
u32 GAPI grTexCalcMemRequired(int small_lod, int large, int aspect, int format) { return bad(small_lod, large, aspect) ? 0 : tex_mem(small_lod, large, aspect, format, 3); }
u32 GAPI grTexTextureMemRequired(u32 even_odd, GrTexInfo *i) { return bad(i->smallLod, i->largeLod, i->aspectRatio) ? 0 : tex_mem(i->smallLod, i->largeLod, i->aspectRatio, i->format, even_odd); }

void GAPI grTexDownloadMipMapLevelPartial(int tmu, u32 start, int lod, int large, int aspect, int format, u32 even_odd, void *data, int first, int last) {
    u32 w, h, row, addr, n, head;
    (void)even_odd;
    if (tmu || !drv.open || !data || bad(lod, large, aspect)) return;
    level_size(lod, aspect, &w, &h);
    if (first < 0 || last < first || (u32)last >= h) return;
    row = w << (format >= 8);
    n = row * (u32)(last - first + 1);
    addr = start + tex_level_offset(large, lod, aspect, format) + row * (u32)first;
    if (addr + n > GS_TEXMEM_SIZE || (start & 3)) return;
    if (n < 4) {                          /* the smallest levels: pad to a dword */
        u32 *p, v = 0, i;
        if (first) return;                /* a 1- or 2-byte row in the middle: too small to see */
        for (i = 0; i < n; i++) v |= (u32)((u8 *)data)[i] << (8 * i);
        prim_close();
        p = cmd_begin(GS_TEXMEM, 0, 2); p[0] = addr; p[1] = v;
        return;
    }
    if (addr & 3) return;
    head = addr;
    n >>= 2;
    if (n <= 64) {                        /* small ones wait in the staging buffer */
        u32 *p, i;
        prim_close();
        p = cmd_begin(GS_TEXMEM, 0, n + 1); p[0] = addr;
        for (i = 0; i < n; i++) p[1 + i] = ((u32 *)data)[i];
        return;
    }
    cmd_bulk(GS_TEXMEM, 0, &head, 1, n);
    out_data(data, n);
}
void GAPI grTexDownloadMipMapLevel(int tmu, u32 start, int lod, int large, int aspect, int format, u32 even_odd, void *data) {
    u32 w, h;
    if (bad(lod, large, aspect)) return;
    level_size(lod, aspect, &w, &h);
    grTexDownloadMipMapLevelPartial(tmu, start, lod, large, aspect, format, even_odd, data, 0, (int)h - 1);
}
void GAPI grTexDownloadMipMap(int tmu, u32 start, u32 even_odd, GrTexInfo *i) {
    u8 *p = (u8 *)i->data; int lod;
    if (bad(i->smallLod, i->largeLod, i->aspectRatio)) return;
    for (lod = i->largeLod; lod <= i->smallLod; lod++) {
        grTexDownloadMipMapLevel(tmu, start, lod, i->largeLod, i->aspectRatio, i->format, even_odd, p);
        p += level_bytes(lod, i->aspectRatio, i->format);
    }
}

void GAPI grTexDownloadTablePartial(int tmu, u32 type, void *data, int first, int last) {
    int i;
    if (tmu || first < 0) return;
    if (type == TAB_PALETTE) {
        const u32 *s = (const u32 *)data;
        for (i = first; i <= last && i < 256; i++) { u32 v = s[i] & 0xffffff; if (pal[i] != v) { pal[i] = v; pal_dirty = 1; } }
    } else if (type <= TAB_NCC1) {
        const u32 *s = ((const GuNccTable *)data)->packed;
        for (i = first; i <= last && i < 12; i++) ncc[type][i] = s[i];
        ncc_dirty = 1;
    }
}
void GAPI grTexDownloadTable(int tmu, u32 type, void *data) { grTexDownloadTablePartial(tmu, type, data, 0, type == TAB_PALETTE ? 255 : 11); }
void GAPI grTexNCCTable(int tmu, u32 table) { if (!tmu) { drv.s.ncc_sel = (int)(table & 1); ncc_dirty = 1; } }
void tex_set_ncc(const u32 *packed) { int i; for (i = 0; i < 12; i++) ncc[0][i] = packed[i]; drv.s.ncc_sel = 0; ncc_dirty = 1; }

static void mode_bits(int shift, u32 mask, u32 v) { set_reg(GS_R_TEXMODE, (drv.s.reg[GS_R_TEXMODE] & ~(mask << shift)) | (v & mask) << shift); }
/* Multibase: the 256, 128, 64 and 32-and-smaller levels each have their own address. The Pi wants the levels in one piece, and they
 * nearly always are. If not, levels after the gap are left out, and the Pi makes its own by averaging. */
static u32 src_start, src_format, multi[4]; static int multi_on;
static void use_source(void) {
    u32 start = src_start, f = src_format;
    if (multi_on) {
        int l = (int)(f >> 12 & 15), small_ = (int)(f >> 8 & 15), aspect = (int)(f >> 16 & 7), fmt = (int)(f & 15), last;
        start = multi[l > 3 ? 3 : l] + (l > 3 ? tex_level_offset(3, l, aspect, fmt) : 0);
        for (last = l; last < small_ && (last >= 3 || multi[last + 1] == multi[last] + tex_level_offset(last, last + 1, aspect, fmt)); last++) {}
        f = (f & ~0xf00u) | (u32)last << 8;
    }
    set_reg(GS_R_TEXADDR, start); set_reg(GS_R_TEXFORMAT, f);
}
void tex_multi_reset(void) { multi_on = 0; }
void GAPI grTexSource(int tmu, u32 start, u32 even_odd, GrTexInfo *i) {
    (void)even_odd;
    if (tmu || bad(i->smallLod, i->largeLod, i->aspectRatio)) return;
    src_start = start; if (!i->largeLod) multi[0] = start;
    src_format = (u32)(i->format & 15) | (u32)i->smallLod << 8 | (u32)i->largeLod << 12 | (u32)i->aspectRatio << 16;
    use_source();
    ncc_dirty = 1;
}
void GAPI grTexFilterMode(int tmu, int min, int mag) { if (!tmu) mode_bits(0, 3, (u32)!!min | (u32)!!mag << 1); }
void GAPI grTexClampMode(int tmu, int s, int t) { if (!tmu) mode_bits(2, 3, (u32)!!s | (u32)!!t << 1); }
void GAPI grTexMipMapMode(int tmu, int mode, FxBool blend) { (void)blend; if (!tmu) mode_bits(4, 3, (u32)mode); }
void GAPI grTexLodBiasValue(int tmu, float v) { if (!tmu) mode_bits(16, 0xffff, (u32)f2i(v * 4.0f)); }
void GAPI grTexDetailControl(int tmu, int bias, u8 scale, float max) { (void)tmu; (void)bias; (void)scale; (void)max; }
void GAPI _grTexDetailControl(int tmu, u32 v) { (void)tmu; (void)v; }
void GAPI grTexMultibase(int tmu, FxBool on) { if (!tmu && multi_on != !!on) { multi_on = !!on; use_source(); } }
void GAPI grTexMultibaseAddress(int tmu, u32 range, u32 start, u32 even_odd, GrTexInfo *i) {
    (void)even_odd; (void)i;
    if (tmu || range > 3) return;
    multi[range] = start;
    /* The chip has one register for this and for grTexSource, so it stays when multibase goes off again. */
    if (!range) src_start = start + tex_level_offset(0, (int)(src_format >> 12 & 15), (int)(src_format >> 16 & 7), (int)(src_format & 15));
    use_source();
}
void GAPI _grTexDownloadNccTable(int tmu, u32 table, const GuNccTable *t, int first, int last) { grTexDownloadTablePartial(tmu, table & 1, (void *)t, first, last); }
void GAPI _grTexDownloadPalette(int tmu, const u32 *p, int first, int last) { grTexDownloadTablePartial(tmu, TAB_PALETTE, (void *)p, first, last); }
