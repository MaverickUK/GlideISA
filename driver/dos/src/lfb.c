/* Direct drawing. Games get a pointer to memory in the PC, filled with a colour nobody uses. On unlock,
 * whatever is no longer that colour was drawn by the game, and only those parts go to the card. The depth buffer the same.
 * Reads fetch the picture back from the Pi, which is slow (see fetch, below). The depth buffer cannot be read: it is black. */
#include "drv.h"

#define STRIDE16 2048u              /* as on the real board */
#define KEY16 0xF81Eu
#define KEY32 0xF81EF81Eu
#define TILE_W 16
#define TILE_H 8
#define KEYED 4                     /* GS_LFB flag */

static u8 *mem; static u32 mem_size;
static u8 *rmem; static u32 rmem_size;      /* for reads, apart, as a game may hold both locks at once */
back_stat_t back_stat;
static int clean;                   /* bytes per pixel the memory is ready for, 0 = refill */
static struct { int on, buffer, mode, origin, pipeline, shared; } wr, rd;
/* What the driver knows of the two pictures in the Pi: 565, top row first, drv.w pixels a row. A drawn triangle makes one unknown;
 * what a game writes directly is known, so a menu that only does that is fetched once. [0] is the front buffer now, [1] the back one. */
static struct pic { u16 *p; int valid, parts; } pic[2]; static u32 pic_size;

static void fill(u32 *p, u32 n, u32 v) { while (n--) *p++ = v; }
static int bpp(int mode) { return mode < LFB_888 || mode == LFB_ZA16 ? 2 : 4; }
static u32 stride_of(int mode) { return bpp(mode) == 2 ? STRIDE16 : STRIDE16 * 2; }
static u32 swap_rb(u32 c) { return (c & 0xff00ff00u) | (c >> 16 & 0xff) | (c & 0xff) << 16; }

static int need(u32 bytes) {
    if (mem_size >= bytes) return 1;
    mem = (u8 *)hw_alloc(bytes); mem_size = mem ? bytes : 0; clean = 0;
    return mem != NULL;
}
static void forget(void);
void lfb_changed(int b) { pic[b].valid = pic[b].parts = 0; }
void lfb_swapped(void) { struct pic p = pic[0]; pic[0] = pic[1]; pic[1] = p; }
void lfb_reset(void) { wr.on = wr.shared = rd.on = 0; clean = 0; pic[0].valid = pic[1].valid = 0; forget(); }

/* A pixel the pixel pipeline would throw away. */
static int dropped(u32 c565, int opaque) {
    const u32 *r = drv.s.reg;
    u32 fn = r[GS_R_ALPHATEST] & 7;
    if (!opaque && (r[GS_R_BLEND] & 0xff) == 0x51) return 1;            /* blended in by its own alpha of 0 */
    if (!opaque && (fn == 4 || fn == 5 || fn == 6)) return 1;
    if (r[GS_R_CHROMA] >> 24) { u32 k = r[GS_R_CHROMA]; if (c565 == ((k >> 8 & 0xf800) | (k >> 5 & 0x7e0) | (k >> 3 & 0x1f))) return 1; }
    return 0;
}

/* Writes through the pipeline also blend, are clipped and look at the depth. Usually none of that is on. */
static int pipe_matters(void) {
    const u32 *r = drv.s.reg; u32 z = r[GS_R_DEPTH];
    return (r[GS_R_BLEND] & 0xff) != 0x04 || ((z & 15) && ((z >> 4 & 7) != CMP_ALWAYS || (z >> 8 & 1))) || !(r[GS_R_MISC] >> 4 & 1)
        || r[GS_R_CLIPMIN] || r[GS_R_CLIPMAX] != ((u32)drv.w | (u32)drv.h << 16);
}

/* One row to 16-bit pixels in the format the card will be told about. */
static void convert(u16 *d, const u8 *s, int n, int mode, int pipeline) {
    int i, bgr = drv.s.lfb_format == 1 || drv.s.lfb_format == 3;
    for (i = 0; i < n; i++) {
        u32 v, c; int opaque = 1;
        if (bpp(mode) == 2) v = ((const u16 *)s)[i]; else v = ((const u32 *)s)[i];
        if (mode == LFB_ZA16) { d[i] = (u16)v; continue; }
        if (bpp(mode) == 2 ? v == KEY16 : v == KEY32) { d[i] = KEY16; continue; }
        if (mode == LFB_888 || mode == LFB_8888) {
            if (bgr) v = swap_rb(v);
            c = (v >> 8 & 0xf800) | (v >> 5 & 0x7e0) | (v >> 3 & 0x1f);
            opaque = mode == LFB_888 || (v >> 24) != 0;
        } else {
            v &= 0xffff;                              /* the depth in the upper half is dropped */
            if (mode == LFB_565 || mode == LFB_565_Z) c = v;
            else { c = (v << 1 & 0xffc0) | (v >> 4 & 0x20) | (v & 0x1f); opaque = (mode != LFB_1555 && mode != LFB_1555_Z) || (v & 0x8000); }
            if (bgr) c = (c >> 11) | (c & 0x7e0) | (c & 0x1f) << 11;
        }
        if (pipeline && dropped(c, opaque)) c = KEY16;
        else if (c == KEY16) c = 0xF81F;
        d[i] = (u16)c;
    }
}

/* Games draw the same text and panels again every frame. The Pi keeps what it was sent, up to GS_KEEP, and this is an exact
 * copy of that: rows that have not changed since the last time in the same place are only named. */
#define PIECES 512
#define BAND 16                     /* rows: one changing number should not resend a whole panel */
static struct { u32 at, size, used; int x, y, keyed; } piece[PIECES];      /* size = w | h << 16, 0 = free */
static u32 *kept; static u32 kept_size, kept_top;                     /* dwords */
static u32 full_at;                 /* the frame in which it was last found full of things still in use, plus 1 */

static void forget(void) { int i; for (i = 0; i < PIECES; i++) piece[i].size = 0; kept_top = 0; full_at = 0; }
static void make_keep(void) {
    u32 n = (u32)(drv.w * drv.h) * 3 / 4;             /* a screen and a half: menus put text over a full picture */
    if (n > GS_KEEP) n = GS_KEEP;
    if (kept_size >= n) return;
    kept = (u32 *)hw_alloc(n * 4); kept_size = kept ? n : 0; forget();
}
/* The place for these rows. *known: something of this shape was drawn there before. NULL: do not keep them. */
static u32 *find_piece(int x, int y, int w, int h, int keyed, u32 dwords, u32 *at, int *known) {
    u32 size = (u32)w | (u32)h << 16, home = ((u32)x >> 2 ^ (u32)y * 5 ^ (u32)w * 7) % PIECES, i, k, spare = home;
    if (dwords < 16) return NULL;
    make_keep();
    if (dwords > kept_size) return NULL;
    for (i = 0; i < 4; i++) {
        k = (home + i) % PIECES;
        if (piece[k].size == size && piece[k].x == x && piece[k].y == y && piece[k].keyed == keyed) { *known = 1; piece[k].used = drv.frames; *at = piece[k].at; return kept + *at; }
        if (piece[spare].size && (!piece[k].size || drv.frames - piece[k].used > drv.frames - piece[spare].used)) spare = k;     /* the longest unused */
    }
    if (dwords > kept_size - kept_top) {
        /* Full. If most of it is old, start again. If a frame simply needs more than fits, that would lose everything
         * every time: then what is in stays, and the rest goes the plain way. */
        u32 live = 0;
        if (full_at == drv.frames + 1) return NULL;
        for (i = 0; i < PIECES; i++) if (piece[i].size && drv.frames - piece[i].used <= 2) live += ((piece[i].size & 0xffff) + 1) / 2 * (piece[i].size >> 16);
        if (live > kept_size / 2) { full_at = drv.frames + 1; return NULL; }
        forget(); spare = home;
    }
    piece[spare].size = size; piece[spare].x = x; piece[spare].y = y; piece[spare].keyed = keyed; piece[spare].at = kept_top; piece[spare].used = drv.frames;
    kept_top += dwords;
    *known = 0; *at = piece[spare].at;
    return kept + *at;
}
static int equal(const u32 *a, const u32 *b, int n) {         /* a whole screen a frame goes through here */
    for (; n >= 8; n -= 8, a += 8, b += 8) if ((a[0] ^ b[0]) | (a[1] ^ b[1]) | (a[2] ^ b[2]) | (a[3] ^ b[3]) | (a[4] ^ b[4]) | (a[5] ^ b[5]) | (a[6] ^ b[6]) | (a[7] ^ b[7])) return 0;
    while (n--) if (*a++ != *b++) return 0;
    return 1;
}

static void send_rect(int buffer, int x, int y, int w, int h, const u8 *src, int stride, int mode, int pipeline, int keyed) {
    static u32 row[MAX_W / 2 + 1];
    int direct = mode == LFB_565 && !(w & 1) && !((u32)(size_t)src & 3) && !(stride & 3) && !(drv.s.lfb_format & 1) && !(pipeline && ((drv.s.reg[GS_R_CHROMA] >> 24) || (drv.s.reg[GS_R_ALPHATEST] & 7) != CMP_ALWAYS));
    int words = (w + 1) / 2, i, j, depth = mode == LFB_ZA16, pipe = 0;
    if (depth) { buffer = BUF_BACK; pipeline = 0; direct = !(w & 1) && !((u32)(size_t)src & 3) && !(stride & 3); }
    if (pipeline && !direct) keyed = 1;
    if (pipeline && pipe_matters()) { pipe = GS_LFB_PIPE | (mode == LFB_1555 || mode == LFB_1555_Z || mode == LFB_8888 ? GS_LFB_OPAQUE : 0); state_flush(); }
    while (h > 0) {
        int k = BAND - y % BAND, known = 0, same = 0, flags;
        u32 head[4], *old; const u32 *p = NULL;
        if (k > h) k = h;
        flags = (buffer == BUF_FRONT ? (h == k ? 3 : 1) : 0) | (keyed ? KEYED : 0) | (depth ? GS_LFB_DEPTH : 0) | pipe;
        head[0] = (u32)x | (u32)y << 16; head[1] = (u32)w | (u32)k << 16; head[2] = keyed ? (u32)KEY16 << 16 : 0; head[3] = 0;
        old = find_piece(x, y, w, k, keyed | depth << 1, (u32)(words * k), &head[3], &known);
        for (i = 0; i < k; i++, src += stride) {
            if (direct) p = (const u32 *)src; else { row[words - 1] = 0; convert((u16 *)row, src, w, mode, pipeline); p = row; }
            if (known && same == i && equal(p, old + i * words, words)) { same++; continue; }
            if (same == i) {                                  /* the first new row: everything has to go, the rows before it from the copy */
                known = 0;
                cmd_bulk(GS_LFB, flags | (old ? GS_LFB_KEEP : 0), head, old ? 4 : 3, (u32)(words * k));
                if (i) out_data(old, (u32)(i * words));
                same = -1;
            }
            if (old) for (j = 0; j < words; j++) old[i * words + j] = p[j];
            out_data(p, (u32)words);
        }
        if (same == k) {
            u32 *c; prim_close(); c = cmd_begin(GS_LFBAGAIN, flags, 4);
            for (i = 0; i < 4; i++) c[i] = head[i];
            if (buffer == BUF_FRONT) out_flush();
        }
        y += k; h -= k;
    }
}

static void copy_row(u16 *d, const u16 *s, int n) { u32 *a = (u32 *)d; const u32 *b = (const u32 *)s; int i; for (i = n >> 1; i; i--) *a++ = *b++; if (n & 1) d[n - 1] = s[n - 1]; }
/* The known picture's row for row y of the memory the game sees. */
static u16 *pic_row(int y) { return pic[wr.buffer].p + (wr.origin == 1 ? drv.h - 1 - y : y) * drv.w; }

/* Rectangles of tiles, joined with the band above when they line up. */
typedef struct { int x0, x1, y0, y1, keyed; } rect_t;
static void emit(const rect_t *r) {
    u32 stride = stride_of(wr.mode); int b = bpp(wr.mode), y, known = wr.shared && pic[wr.buffer].valid;
    {
        if (wr.origin == 1) send_rect(wr.buffer, r->x0, drv.h - r->y1, r->x1 - r->x0, r->y1 - r->y0, mem + (r->y1 - 1) * stride + r->x0 * b, -(int)stride, wr.mode, wr.pipeline, r->keyed);
        else send_rect(wr.buffer, r->x0, r->y0, r->x1 - r->x0, r->y1 - r->y0, mem + r->y0 * stride + r->x0 * b, (int)stride, wr.mode, wr.pipeline, r->keyed);
    }
    if (wr.shared) { for (y = r->y0; y < r->y1; y++) copy_row(pic_row(y) + r->x0, (u16 *)(mem + y * stride) + r->x0, r->x1 - r->x0); pic[wr.buffer].valid = known; return; }
    for (y = r->y0; y < r->y1; y++) fill((u32 *)(mem + y * stride + r->x0 * b), (u32)((r->x1 - r->x0) * b) >> 2, KEY32);
}
void lfb_push(void) {
    rect_t live[MAX_W / TILE_W], now[MAX_W / TILE_W];
    int nlive = 0, nnow, y, x, i, j, b, shift;
    u32 stride;
    if (!wr.on || !mem || stream_dead()) return;
    b = bpp(wr.mode); shift = b == 2 ? 1 : 0; stride = stride_of(wr.mode);
    for (y = 0; y < drv.h; y += TILE_H) {
        int y1 = y + TILE_H > drv.h ? drv.h : y + TILE_H;
        nnow = 0;
        for (x = 0; x < drv.w; x += TILE_W) {
            int x1 = x + TILE_W > drv.w ? drv.w : x + TILE_W, some = 0, holes = 0, r;
            if (wr.shared) {                          /* the memory holds the picture: what differs from it was written */
                for (r = y; r < y1 && !some; r++) some = !equal((const u32 *)(mem + r * stride + x * b), (const u32 *)(pic_row(r) + x), (x1 - x) >> 1);
            } else for (r = y; r < y1; r++) {
                const u32 *p = (const u32 *)(mem + r * stride + x * b), *e = p + ((x1 - x) >> shift);
                for (; p < e; p++) {
                    if (*p != KEY32) { some = 1; if (b == 2 && ((*p & 0xffff) == KEY16 || *p >> 16 == KEY16)) holes = 1; } else holes = 1;
                }
            }
            if (!some) continue;
            if (nnow && now[nnow - 1].x1 == x && now[nnow - 1].keyed == holes) now[nnow - 1].x1 = x1;
            else { rect_t *n = &now[nnow++]; n->x0 = x; n->x1 = x1; n->y0 = y; n->y1 = y1; n->keyed = holes; }
        }
        for (i = 0; i < nlive; i++) {
            for (j = 0; j < nnow; j++) if (now[j].y0 == y && now[j].x0 == live[i].x0 && now[j].x1 == live[i].x1 && now[j].keyed == live[i].keyed) break;
            if (j < nnow) now[j].y0 = live[i].y0; else emit(&live[i]);
        }
        for (j = 0; j < nnow; j++) live[j] = now[j];
        nlive = nnow;
    }
    for (i = 0; i < nlive; i++) emit(&live[i]);
}

/* The picture from the Pi, as 565. About 0.3 s for all of 640x480, so only when the driver does not know it already. */
static int fetch(int buffer, int x, int y, int w, int h, u8 *d, int stride) {
    u32 *p; u16 odd; int i;
    if (buffer == BUF_AUX || !back_works()) return 0;
    prim_close();
    p = cmd_begin(GS_READ, buffer == BUF_FRONT, 2);
    p[0] = (u32)x | (u32)y << 16; p[1] = (u32)w | (u32)h << 16;
    out_flush();
    for (i = 0; i < h; i++, d += stride) if (!back_take((u16 *)d, (u32)w)) return 0;
    if (w & h & 1) back_take(&odd, 1);
    back_stat.reads++; back_stat.pixels += (u32)(w * h);
    return 1;
}
/* Makes sure the driver knows the whole picture. 0 = it cannot. */
static int know(int buffer) {
    u32 n = (u32)(drv.w * drv.h) * 2;
    if (buffer == BUF_AUX || !back_works()) return 0;
    if (pic_size < n) {
        pic[0].valid = pic[1].valid = 0; pic_size = 0;
        pic[0].p = (u16 *)hw_alloc(n); pic[1].p = (u16 *)hw_alloc(n);
        if (!pic[0].p || !pic[1].p) return 0;
        pic_size = n;
    }
    prim_close();
    if (!pic[buffer].valid) pic[buffer].valid = fetch(buffer, 0, 0, drv.w, drv.h, (u8 *)pic[buffer].p, drv.w * 2);
    return pic[buffer].valid;
}
static void show_pic(u8 *d, int buffer, int origin) {
    int y;
    for (y = 0; y < drv.h; y++) copy_row((u16 *)(d + y * STRIDE16), pic[buffer].p + (origin == 1 ? drv.h - 1 - y : y) * drv.w, drv.w);
}
/* A Voodoo has one memory, so a game that holds both locks may read through either pointer and see what it wrote. Outlaws does. */
static int share(void) {
    if (wr.mode != LFB_565 || wr.pipeline || (drv.s.lfb_format & 1) || rd.buffer != wr.buffer || rd.origin != wr.origin || !know(wr.buffer)) return 0;
    show_pic(mem, wr.buffer, wr.origin);
    clean = 0; return wr.shared = 1;
}

FxBool GAPI grLfbLock(u32 type, int buffer, int mode, int origin, FxBool pipeline, GrLfbInfo_t *info) {
    int write = type & 1; u32 stride;
    if (!drv.open || buffer < 0 || buffer > BUF_AUX) return 0;
    if (write ? wr.on : rd.on) return 0;
    if (!write) mode = LFB_565;
    else if (mode == LFB_ANY) mode = buffer == BUF_AUX ? LFB_ZA16 : LFB_565;
    if (mode < 0 || mode > LFB_ZA16 || mode == 3 || (mode > LFB_8888 && mode < LFB_565_Z)) return 0;
    if (write && buffer == BUF_AUX && mode != LFB_ZA16) return 0;
    stride = stride_of(mode);
    if (!write) {
        if (wr.on) lfb_push();                        /* what the game has drawn directly is part of the picture */
        rd.buffer = buffer; rd.origin = origin;
        if (wr.on && (wr.shared ? wr.buffer == buffer && wr.origin == origin : share())) info->lfbPtr = mem;
        else {
            if (rmem_size < stride * (u32)drv.h) { rmem = (u8 *)hw_alloc(stride * (u32)drv.h); rmem_size = rmem ? stride * (u32)drv.h : 0; }
            if (!rmem) return 0;
            if (know(buffer)) show_pic(rmem, buffer, origin); else fill((u32 *)rmem, stride * (u32)drv.h >> 2, 0);
            info->lfbPtr = rmem;
        }
        info->strideInBytes = stride; info->writeMode = mode; info->origin = origin;
        rd.on = 1;
        return 1;
    }
    if (!need(stride * (u32)drv.h)) return 0;
    wr.buffer = buffer; wr.mode = mode; wr.origin = origin; wr.pipeline = pipeline; wr.shared = 0;
    if (rd.on && share()) {}
    else if (clean != bpp(mode)) { fill((u32 *)mem, stride * (u32)drv.h >> 2, KEY32); clean = bpp(mode); }
    info->lfbPtr = mem; info->strideInBytes = stride; info->writeMode = mode; info->origin = origin;
    wr.on = 1;
    return 1;
}
FxBool GAPI grLfbUnlock(u32 type, int buffer) {
    if (type & 1) { if (!wr.on || wr.buffer != buffer) return 0; lfb_push(); wr.on = wr.shared = 0; }
    else { if (!rd.on || rd.buffer != buffer) return 0; rd.on = 0; }
    return 1;
}
/* A picture that is known stays known: Archimedean Dynasty darkens a menu box row by row, reading each and writing it back. */
static void write_region(int buffer, int x, int y, int w, int h, const u8 *s, int stride, int format) {
    struct pic was = pic[buffer & 1]; int i;
    send_rect(buffer, x, y, w, h, s, stride, format, 0, 0);
    if (buffer == BUF_AUX || format != LFB_565 || (drv.s.lfb_format & 1)) return;
    pic[buffer].valid = was.valid; pic[buffer].parts = was.parts;
    if (was.valid) for (; h; h--, y++, s += stride) for (i = 0; i < w; i++) pic[buffer].p[y * drv.w + x + i] = ((const u16 *)s)[i];
}
FxBool GAPI grLfbWriteRegion(int buffer, u32 x, u32 y, int format, u32 w, u32 h, int stride, void *data) {
    if (!drv.open || format < 0 || format > LFB_ZA16 || format == 3 || (format > LFB_8888 && format < LFB_565_Z)) return 0;
    if (x >= (u32)drv.w || y >= (u32)drv.h) return 1;
    if (w > (u32)drv.w - x) w = (u32)drv.w - x;
    if (h > (u32)drv.h - y) h = (u32)drv.h - y;
    if (buffer == BUF_AUX && format != LFB_ZA16) return 0;
    if (w && h) write_region(buffer, (int)x, (int)y, (int)w, (int)h, (const u8 *)data, stride, format);
    return 1;
}
FxBool GAPI grLfbReadRegion(int buffer, u32 x, u32 y, u32 w, u32 h, u32 stride, void *data) {
    u8 *d = (u8 *)data; u32 i, j;
    if (!drv.open || buffer < 0 || buffer > BUF_AUX) return 0;
    for (j = 0; j < h; j++) for (i = 0; i < w; i++) ((u16 *)(d + j * stride))[i] = 0;
    if (x >= (u32)drv.w || y >= (u32)drv.h) return 1;
    if (w > (u32)drv.w - x) w = (u32)drv.w - x;
    if (h > (u32)drv.h - y) h = (u32)drv.h - y;
    if (wr.on) lfb_push();
    prim_close();
    if (buffer != BUF_AUX && ++pic[buffer].parts > 2) know(buffer);          /* a game that asks for a row at a time */
    if (buffer != BUF_AUX && pic[buffer].valid) for (j = 0; j < h; j++) for (i = 0; i < w; i++) ((u16 *)(d + j * stride))[i] = pic[buffer].p[(y + j) * (u32)drv.w + x + i];
    else if (w && h) fetch(buffer, (int)x, (int)y, (int)w, (int)h, d, (int)stride);
    return 1;
}
FxBool GAPI guFbReadRegion(int x, int y, int w, int h, void *d, int stride) { return grLfbReadRegion(BUF_BACK, (u32)x, (u32)y, (u32)w, (u32)h, (u32)stride, d); }
int lfb_region_pipe;                /* glide.dll: like all direct writes then, through the pipeline unless told otherwise */
FxBool GAPI guFbWriteRegion(int x, int y, int w, int h, const void *s, int stride) {
    if (!drv.open || x < 0 || y < 0 || x >= drv.w || y >= drv.h) return 0;
    if (w > drv.w - x) w = drv.w - x;
    if (h > drv.h - y) h = drv.h - y;
    if (w > 0 && h > 0) send_rect(BUF_BACK, x, y, w, h, (const u8 *)s, stride, LFB_565, lfb_region_pipe, 0);
    return 1;
}
/* Not Glide: a rectangle from one picture to the other, inside the Pi. way (1 = front to back, 0 = back to front, 2 = the same but not shown yet), x, y, w, h, to x, to y */
void lfb_copy(const u32 *a) {
    u32 *c;
    if (!drv.open || !a[3] || !a[4] || a[1] + a[3] > (u32)drv.w || a[5] + a[3] > (u32)drv.w || a[2] + a[4] > (u32)drv.h || a[6] + a[4] > (u32)drv.h) return;
    if (wr.on) lfb_push();
    prim_close(); c = cmd_begin(GS_COPY, a[0] == 1 ? 1 : a[0] ? 0 : 2, 3);
    c[0] = a[1] | a[2] << 16; c[1] = a[3] | a[4] << 16; c[2] = a[5] | a[6] << 16;
    if (!a[0]) out_flush();
}
void GAPI grLfbConstantAlpha(u8 a) { set_reg(GS_R_LFB, (drv.s.reg[GS_R_LFB] & 0xffff) | (u32)a << 16); }
void GAPI grLfbConstantDepth(u16 d) { set_reg(GS_R_LFB, (drv.s.reg[GS_R_LFB] & 0xff0000) | d); }
void GAPI grLfbWriteColorFormat(int f) { drv.s.lfb_format = f; }
void GAPI grLfbWriteColorSwizzle(FxBool b, FxBool w) { (void)b; (void)w; }
