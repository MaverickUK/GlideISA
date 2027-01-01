/* Texture memory. Glide games choose the addresses themselves; the Pi keeps a copy of both units' 4 MB. */
#include "drv.h"
#include "shape_api.h"

static u32 ncc[2][2][12], ncc_on_pi[2][12];                   /* first index: the texture unit */
static int ncc_dirty[2];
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
#ifdef __WATCOMC__                  /* the compiler makes four instructions of a turn */
u32 rol7(u32 v);
#pragma aux rol7 = "rol eax,7" __parm [__eax] __value [__eax]
u32 rol13(u32 v);
#pragma aux rol13 = "rol edx,13" __parm [__edx] __value [__edx]
#else
static u32 rol7(u32 v) { return v << 7 | v >> 25; }
static u32 rol13(u32 v) { return v << 13 | v >> 19; }
#endif
/* Two checksums of n dwords. No multiplication, which takes a Pentium ten clocks: b, a sum of every state a was in, sees what a alone would miss. */
static void sums(const u32 *p, u32 n, u32 *pa, u32 *pb) {
    u32 a = n, b = 0; const u32 *end = p + (n & ~3u);
#define TURN(v) a = rol7(a) ^ (v); b = rol13(b) + a;
    for (; p < end; p += 4) { TURN(p[0]) TURN(p[1]) TURN(p[2]) TURN(p[3]) }
    for (n &= 3; n; n--) { TURN(*p) p++; }
    *pa = a; *pb = b;
}
static int already_there(u32 addr, const u32 *p, u32 n) {
    u32 a, b; int i;
    sums(p, n, &a, &b);
    n <<= 2;
    for (i = 0; i < nsent; i++) if (sent[i].addr == addr) { if (sent[i].bytes == n && sent[i].a == a && sent[i].b == b) return 1; break; }
    overwritten(addr, n);
    if (nsent < SENT) i = nsent++; else { i = next_sent; next_sent = (next_sent + 1) % SENT; }
    sent[i].addr = addr; sent[i].bytes = n; sent[i].a = a; sent[i].b = b;
    return 0;
}

/* Palettes. The Pi keeps the last ones, and so do we, so that a palette it knows is recognised by comparing it, which costs a Pentium far less
 * than any checksum worth trusting. Half-Life switches between fifty of them, 65 times a frame; Blood has one for each brightness.
 * A unit's palette is either one of these or, when it is new or changed in part, its own. */
#define MASK 0xffffffu
static struct { u32 used, c[256]; } keep[GS_PALETTES];
static u8 next_like[GS_PALETTES], like[256];                  /* lists of those with the same few colours. 0 = the end, else the place + 1 */
static u32 own[2][256], nkeep, uses;
static int pal_at[2], pal_on_pi[2];                           /* a place in keep[], -1: own[], or not known */
static u32 likeness(const u32 *c) { u32 a = c[1] ^ c[37] << 3 ^ c[90] << 1 ^ c[127] << 2 ^ c[170] << 4 ^ c[222] << 5 ^ c[254]; a ^= a >> 16; return (a ^ a >> 8) & 255; }
static int same_pal(const u32 *a, const u32 *b) {
    int i;
    for (i = 0; i < 256; i += 4) if (((a[i] ^ b[i]) | (a[i + 1] ^ b[i + 1]) | (a[i + 2] ^ b[i + 2]) | (a[i + 3] ^ b[i + 3])) & MASK) return 0;
    return 1;
}
/* A whole palette from the game. */
static void take_palette(int u, const u32 *s) {
    int k, i;
    if (pal_at[u] >= 0 && same_pal(s, keep[pal_at[u]].c)) return;                       /* the one it has */
    for (k = like[likeness(s)]; k; k = next_like[k - 1]) if (same_pal(s, keep[k - 1].c)) { pal_at[u] = k - 1; return; }
    pal_at[u] = -1; pal_on_pi[u] = -1;
    for (i = 0; i < 256; i++) own[u][i] = s[i] & MASK;
}
static void own_palette(int u) { int i; if (pal_at[u] < 0) return; for (i = 0; i < 256; i++) own[u][i] = keep[pal_at[u]].c[i]; pal_at[u] = -1; }
static void send_palette(int u) {
    u32 k, old = 0, h, *p; u8 *l;
    if (pal_at[u] < 0) {                                       /* changed in part, perhaps to one that is known */
        for (k = like[likeness(own[u])]; k; k = next_like[k - 1]) if (same_pal(own[u], keep[k - 1].c)) { pal_at[u] = (int)k - 1; break; }
    }
    uses++;
    if (pal_at[u] >= 0) { k = (u32)pal_at[u]; keep[k].used = uses; settings_use(GS_SET_PALETTE + (u32)u * GS_PALETTES + k); pal_on_pi[u] = (int)k; return; }
    prim_close();
    if (nkeep < GS_PALETTES) old = nkeep++;
    else {
        for (k = 1; k < GS_PALETTES; k++) if (uses - keep[k].used > uses - keep[old].used) old = k;
        k = (u32)!u; if (pal_at[k] == (int)old) own_palette((int)k);                     /* the other unit was using the place */
        if (pal_on_pi[k] == (int)old) pal_on_pi[k] = -1;
        for (l = &like[likeness(keep[old].c)]; *l != old + 1; l = &next_like[*l - 1]) {}
        *l = next_like[old];
    }
    keep[old].used = uses;
    p = cmd_begin(GS_PALETTE, u | GS_PAL_KEEP, 257);
    *p++ = old;
    for (k = 0; k < 256; k++) p[k] = keep[old].c[k] = own[u][k];
    h = likeness(keep[old].c); next_like[old] = like[h]; like[h] = (u8)(old + 1);
    pal_at[u] = pal_on_pi[u] = (int)old;
}

void tex_multi_reset(void);
void tex_reset(void) {
    int i, u; tex_multi_reset(); nsent = 0;
    for (u = 0; u < 2; u++) { own_palette(u); pal_on_pi[u] = -1; ncc_dirty[u] = 1; for (i = 0; i < 12; i++) ncc_on_pi[u][i] = 0; }
    nkeep = 0; for (i = 0; i < 256; i++) like[i] = 0;
}

static void flush_unit(int u) {
    int f = drv.s.reg[REG(u, GS_R_TEXFORMAT)] & 15, i, diff = 0;
    if ((f == FMT_P8 || f == FMT_AP88) && (pal_at[u] < 0 || pal_at[u] != pal_on_pi[u])) {
        send_palette(u);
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

static void send_dwords(u32 addr, const u32 *data, u32 n) {
    u32 *p, i;
    if (n <= 64) {                        /* small ones wait in the staging buffer */
        overwritten(addr, n << 2);
        prim_close();
        p = cmd_begin(GS_TEXMEM, 0, n + 1); p[0] = addr;
        for (i = 0; i < n; i++) p[1 + i] = data[i];
        return;
    }
    if (already_there(addr, data, n)) return;
    cmd_bulk(GS_TEXMEM, 0, &addr, 1, n);
    out_data(data, n);
}
/* For our opengl32.dll (shape_api.h): the part of a level that changed. */
void SHAPE_CALL tex_part(int tmu, u32 start, int lod, int large, int aspect, int format, const u32 *level, u32 first, u32 n) {
    u32 addr;
    if (no_unit(tmu) || !drv.open || bad(lod, large, aspect) || (start & 3) || (first + n) << 2 > level_bytes(lod, aspect, format)) return;
    addr = start + tex_level_offset(large, lod, aspect, format) + (first << 2);
    if (addr + (n << 2) <= GS_TEXMEM_SIZE) send_dwords(tmu ? addr + GS_TEXMEM_SIZE : addr, level + first, n);
}
void GAPI grTexDownloadMipMapLevelPartial(int tmu, u32 start, int lod, int large, int aspect, int format, u32 even_odd, void *data, int first, int last) {
    u32 w, h, row, addr, n;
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
    send_dwords(addr, (const u32 *)data, n >> 2);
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
        drv.dirty |= DIRTY_TABLES;
        if (!first && last >= 255) { take_palette(tmu, s); return; }
        own_palette(tmu);
        for (i = first; i <= last && i < 256; i++) own[tmu][i] = s[i] & MASK;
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
/* For our opengl32.dll: a game goes from one texture to another hundreds of times a frame. */
void SHAPE_CALL tex_get(int tmu, u32 *o) { o[0] = src[tmu].start; o[1] = src[tmu].format; o[2] = drv.s.reg[REG(tmu, GS_R_TEXMODE)]; }
void SHAPE_CALL tex_set(int tmu, const u32 *v) {
    if (no_unit(tmu)) return;
    src[tmu].start = v[0]; src[tmu].format = v[1]; set_reg(REG(tmu, GS_R_TEXMODE), v[2]); use_source(tmu);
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
