/* Texture memory. Glide games choose the addresses themselves; the Pi keeps a copy of both units' 4 MB. */
#include "drv.h"

static u32 pal[2][256], ncc[2][2][12], ncc_on_pi[2][12];      /* first index: the texture unit */
static int pal_dirty[2], ncc_dirty[2];
static int no_unit(int tmu) { return tmu < 0 || tmu >= settings.tmus; }
#define REG(tmu, r) ((tmu) ? (r) + (GS_R_TEXADDR1 - GS_R_TEXADDR) : (r))        /* for TEXADDR, TEXFORMAT, TEXMODE */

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

/* The last large pieces sent, with two checksums. Redguard's menu sends the same 256 KB every frame: reading it
 * costs a small part of sending it. Whatever is sent over a piece takes it off the list. */
#define SENT 128
static struct { u32 addr, bytes, a, b; } sent[SENT];
static int nsent, next_sent;

static void overwritten(u32 addr, u32 bytes) {
    int i = 0;
    while (i < nsent) if (sent[i].addr < addr + bytes && addr < sent[i].addr + sent[i].bytes) sent[i] = sent[--nsent]; else i++;
}
static int already_there(u32 addr, const u32 *p, u32 n) {
    u32 a = n, b = 0, k; int i;
    for (k = 0; k < n; k++) { a = (a ^ p[k]) * 0x9E3779B1u; a = a << 15 | a >> 17; b += a; }
    n <<= 2;
    for (i = 0; i < nsent; i++) if (sent[i].addr == addr) { if (sent[i].bytes == n && sent[i].a == a && sent[i].b == b) return 1; break; }
    overwritten(addr, n);
    if (nsent < SENT) i = nsent++; else { i = next_sent; next_sent = (next_sent + 1) % SENT; }
    sent[i].addr = addr; sent[i].bytes = n; sent[i].a = a; sent[i].b = b;
    return 0;
}

/* Palettes the Pi keeps, known by the same two checksums. Half-Life switches between fifty of them, 65 times a frame. */
static struct { u32 a, b, used; } keep[GS_PALETTES];
static u32 nkeep, uses;
static void send_palette(int u) {
    u32 a = 256, b = 0, k, old = 0, *p = pal[u];
    for (k = 0; k < 256; k++) { a = (a ^ p[k]) * 0x9E3779B1u; a = a << 15 | a >> 17; b += a; }
    prim_close(); uses++;
    for (k = 0; k < nkeep; k++) {
        if (keep[k].a == a && keep[k].b == b) { keep[k].used = uses; *cmd_begin(GS_PALAGAIN, u, 1) = k; return; }
        if (uses - keep[k].used > uses - keep[old].used) old = k;
    }
    if (nkeep < GS_PALETTES) old = nkeep++;
    keep[old].a = a; keep[old].b = b; keep[old].used = uses;
    p = cmd_begin(GS_PALETTE, u | GS_PAL_KEEP, 257);
    *p++ = old;
    for (k = 0; k < 256; k++) p[k] = pal[u][k];
}

void tex_multi_reset(void);
void tex_reset(void) {
    int i, u; tex_multi_reset(); nsent = 0; nkeep = 0;
    for (u = 0; u < 2; u++) { pal_dirty[u] = ncc_dirty[u] = 1; for (i = 0; i < 12; i++) ncc_on_pi[u][i] = 0; }
}

static void flush_unit(int u) {
    int f = drv.s.reg[REG(u, GS_R_TEXFORMAT)] & 15, i, diff = 0;
    if ((f == FMT_P8 || f == FMT_AP88) && pal_dirty[u]) {
        send_palette(u);
        pal_dirty[u] = 0;
    } else if ((f == FMT_YIQ || f == FMT_AYIQ) && ncc_dirty[u]) {
        const u32 *t = ncc[u][drv.s.ncc_sel[u] & 1];
        for (i = 0; i < 12; i++) if (ncc_on_pi[u][i] != t[i]) diff = 1;
        if (diff) {
            u32 *p;
            prim_close();
            p = cmd_begin(GS_NCC, u, 12);
            for (i = 0; i < 12; i++) p[i] = ncc_on_pi[u][i] = t[i];
        }
        ncc_dirty[u] = 0;
    }
}
void tex_flush(void) { flush_unit(0); if (drv.need & NEED_UNIT1) flush_unit(1); }

u32 GAPI grTexMinAddress(int tmu) { (void)tmu; return 0; }
u32 GAPI grTexMaxAddress(int tmu) { (void)tmu; return GS_TEXMEM_SIZE - 8; }
u32 GAPI grTexCalcMemRequired(int small_lod, int large, int aspect, int format) { return bad(small_lod, large, aspect) ? 0 : tex_mem(small_lod, large, aspect, format, 3); }
u32 GAPI grTexTextureMemRequired(u32 even_odd, GrTexInfo *i) { return bad(i->smallLod, i->largeLod, i->aspectRatio) ? 0 : tex_mem(i->smallLod, i->largeLod, i->aspectRatio, i->format, even_odd); }

void GAPI grTexDownloadMipMapLevelPartial(int tmu, u32 start, int lod, int large, int aspect, int format, u32 even_odd, void *data, int first, int last) {
    u32 w, h, row, addr, n, head;
    (void)even_odd;
    if (no_unit(tmu) || !drv.open || !data || bad(lod, large, aspect)) return;
    level_size(lod, aspect, &w, &h);
    if (first < 0 || last < first || (u32)last >= h) return;
    row = w << (format >= 8);
    n = row * (u32)(last - first + 1);
    addr = start + tex_level_offset(large, lod, aspect, format) + row * (u32)first;
    if (addr + n > GS_TEXMEM_SIZE || (start & 3)) return;
    if (tmu) addr += GS_TEXMEM_SIZE;
    if (n < 4) {                          /* the smallest levels: pad to a dword */
        u32 *p, v = 0, i;
        if (first) return;                /* a 1- or 2-byte row in the middle: too small to see */
        for (i = 0; i < n; i++) v |= (u32)((u8 *)data)[i] << (8 * i);
        overwritten(addr, 4);
        prim_close();
        p = cmd_begin(GS_TEXMEM, 0, 2); p[0] = addr; p[1] = v;
        return;
    }
    if (addr & 3) return;
    head = addr;
    n >>= 2;
    if (n <= 64) {                        /* small ones wait in the staging buffer */
        u32 *p, i;
        overwritten(addr, n << 2);
        prim_close();
        p = cmd_begin(GS_TEXMEM, 0, n + 1); p[0] = addr;
        for (i = 0; i < n; i++) p[1 + i] = ((u32 *)data)[i];
        return;
    }
    if (already_there(addr, (const u32 *)data, n)) return;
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
    if (no_unit(tmu) || first < 0) return;
    if (type == TAB_PALETTE) {
        const u32 *s = (const u32 *)data;
        for (i = first; i <= last && i < 256; i++) { u32 v = s[i] & 0xffffff; if (pal[tmu][i] != v) { pal[tmu][i] = v; pal_dirty[tmu] = 1; drv.dirty |= DIRTY_TABLES; } }
    } else if (type <= TAB_NCC1) {
        const u32 *s = ((const GuNccTable *)data)->packed;
        for (i = first; i <= last && i < 12; i++) ncc[tmu][type][i] = s[i];
        ncc_dirty[tmu] = 1; drv.dirty |= DIRTY_TABLES;
    }
}
void GAPI grTexDownloadTable(int tmu, u32 type, void *data) { grTexDownloadTablePartial(tmu, type, data, 0, type == TAB_PALETTE ? 255 : 11); }
void GAPI grTexNCCTable(int tmu, u32 table) { if (!no_unit(tmu)) { drv.s.ncc_sel[tmu] = (int)(table & 1); ncc_dirty[tmu] = 1; drv.dirty |= DIRTY_TABLES; } }
void tex_set_ncc(int tmu, const u32 *packed) { int i; for (i = 0; i < 12; i++) ncc[tmu][0][i] = packed[i]; drv.s.ncc_sel[tmu] = 0; ncc_dirty[tmu] = 1; drv.dirty |= DIRTY_TABLES; }

static void mode_bits(int tmu, int shift, u32 mask, u32 v) { int r = REG(tmu, GS_R_TEXMODE); if (!no_unit(tmu)) set_reg(r, (drv.s.reg[r] & ~(mask << shift)) | (v & mask) << shift); }
/* Multibase: the 256, 128, 64 and 32-and-smaller levels each have their own address. The Pi wants the levels in one piece, and they
 * nearly always are. If not, levels after the gap are left out, and the Pi makes its own by averaging. */
static struct { u32 start, format, multi[4]; int on; } src[2];
static void use_source(int u) {
    u32 start = src[u].start, f = src[u].format; const u32 *multi = src[u].multi;
    if (src[u].on) {
        int l = (int)(f >> 12 & 15), small_ = (int)(f >> 8 & 15), aspect = (int)(f >> 16 & 7), fmt = (int)(f & 15), last;
        start = multi[l > 3 ? 3 : l] + (l > 3 ? tex_level_offset(3, l, aspect, fmt) : 0);
        for (last = l; last < small_ && (last >= 3 || multi[last + 1] == multi[last] + tex_level_offset(last, last + 1, aspect, fmt)); last++) {}
        f = (f & ~0xf00u) | (u32)last << 8;
    }
    set_reg(REG(u, GS_R_TEXADDR), start + (u ? GS_TEXMEM_SIZE : 0)); set_reg(REG(u, GS_R_TEXFORMAT), f);
}
void tex_multi_reset(void) { src[0].on = src[1].on = 0; }
void GAPI grTexSource(int tmu, u32 start, u32 even_odd, GrTexInfo *i) {
    (void)even_odd;
    if (no_unit(tmu) || bad(i->smallLod, i->largeLod, i->aspectRatio)) return;
    src[tmu].start = start; if (!i->largeLod) src[tmu].multi[0] = start;
    src[tmu].format = (u32)(i->format & 15) | (u32)i->smallLod << 8 | (u32)i->largeLod << 12 | (u32)i->aspectRatio << 16;
    use_source(tmu);
    ncc_dirty[tmu] = 1; drv.dirty |= DIRTY_TABLES;
}
void GAPI grTexFilterMode(int tmu, int min, int mag) { mode_bits(tmu, 0, 3, (u32)!!min | (u32)!!mag << 1); }
void GAPI grTexClampMode(int tmu, int s, int t) { mode_bits(tmu, 2, 3, (u32)!!s | (u32)!!t << 1); }
void GAPI grTexMipMapMode(int tmu, int mode, FxBool blend) { (void)blend; mode_bits(tmu, 4, 3, (u32)mode); }
void GAPI grTexLodBiasValue(int tmu, float v) { mode_bits(tmu, 16, 0xffff, (u32)f2i(v * 4.0f)); }
void GAPI grTexDetailControl(int tmu, int bias, u8 scale, float max) { (void)tmu; (void)bias; (void)scale; (void)max; }
void GAPI _grTexDetailControl(int tmu, u32 v) { (void)tmu; (void)v; }
void GAPI grTexMultibase(int tmu, FxBool on) { if (!no_unit(tmu) && src[tmu].on != !!on) { src[tmu].on = !!on; use_source(tmu); } }
void GAPI grTexMultibaseAddress(int tmu, u32 range, u32 start, u32 even_odd, GrTexInfo *i) {
    (void)even_odd; (void)i;
    if (no_unit(tmu) || range > 3) return;
    src[tmu].multi[range] = start;
    /* The chip has one register for this and for grTexSource, so it stays when multibase goes off again. */
    if (!range) { u32 f = src[tmu].format; src[tmu].start = start + tex_level_offset(0, (int)(f >> 12 & 15), (int)(f >> 16 & 7), (int)(f & 15)); }
    use_source(tmu);
}
void GAPI _grTexDownloadNccTable(int tmu, u32 table, const GuNccTable *t, int first, int last) { grTexDownloadTablePartial(tmu, table & 1, (void *)t, first, last); }
void GAPI _grTexDownloadPalette(int tmu, const u32 *p, int first, int last) { grTexDownloadTablePartial(tmu, TAB_PALETTE, (void *)p, first, last); }
