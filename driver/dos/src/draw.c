/* State and geometry. ISA is the bottleneck, so this file spends processor time to save bytes:
 * only registers that really changed are sent, hidden and off-screen triangles are dropped here,
 * vertices carry only what the current state uses, and packing sends what is new about each. */
#include "drv.h"
#include "shape_api.h"

void stage_trim(u32 *end);
drv_t drv;
static u32 on_pi[GS_REGS];
static int all_dirty, fog_sent;
static u32 float_bits(float f) { bits_t x; x.f = f; return x.u; }
static int cx0, cy0, cx1, cy1;          /* the clip window in 1/16 pixels */
static void new_serial(void);           /* see memo */
static int own_w;                       /* a texture's 1/w is a field of its own */


/* ------------------------------------------------------------------ state */
void set_reg(int r, u32 v) { if (drv.s.reg[r] != v) { drv.s.reg[r] = v; drv.dirty |= 1u << r; } }
static int view_known;               /* the Pi has the last GS_M_VIEW */
/* In any ordinary view 1/z is a + b * 1/w for every corner, so once a and b are found it need not be sent. line_next: found, and used from the next command on. */
static float line_a, line_b, next_a, next_b; static int line_known, line_next, line_sent; int line_off;     /* 1 = given up for now, 2 = never (tests) */
static bits_t line_most;               /* up to this 1/w, what the Pi makes of 1/w as it is sent is at most 2 depth steps out */
static u32 line_wait = 16, line_when, line_tries, corners_out, line_corners;

static u32 settings_again(u32 diff); static void forget_settings(void);
void sent_all(void) { forget_settings(); line_sent = 0; view_known = 0; fog_sent = 0; all_dirty = 1; drv.dirty = ~0u; }
void state_changed(void) { drv.dirty = ~0u; }

static void field(int r, int shift, u32 mask, u32 v) { set_reg(r, (drv.s.reg[r] & ~(mask << shift)) | (v & mask) << shift); }

#define USES_LOCAL 1u
#define USES_LOCAL_A 2u
#define USES_OTHER 4u
#define USES_OTHER_A 8u
#define USES_TEX 16u
static u32 unit_uses(u32 reg) {
    u32 fn = reg & 0xff, u = 0;
    if (fn == FN_LOCAL || fn == FN_SCALE_ADD || (fn >= FN_SCALE_SUB)) u |= USES_LOCAL;
    if (fn == FN_LOCAL_ALPHA || fn == FN_SCALE_ADD_A || fn == FN_BLEND_A || fn == 0x10) u |= USES_LOCAL_A;
    if (fn >= FN_SCALE && fn <= FN_BLEND_A) u |= USES_OTHER;
    if (fn >= FN_SCALE) switch (reg >> 8 & 7) {
        case FAC_LOCAL: u |= USES_LOCAL; break;
        case FAC_OTHER_A: u |= USES_OTHER_A; break;
        case FAC_LOCAL_A: u |= USES_LOCAL_A; break;
        case FAC_TEX_A: case FAC_TEX_RGB: u |= USES_TEX; break;
    }
    return u;
}

/* Does unit 0's combine look at what unit 1 gives it? */
static int wants_unit1(u32 tc) {
    u32 c = tc & 0xff, a = tc >> 16 & 0xff;
    return (c >= FN_SCALE && c <= FN_BLEND_A) || (a >= FN_SCALE && a <= FN_BLEND_A) || (c >= FN_SCALE && (tc >> 8 & 7) == FAC_OTHER_A) || (a >= FN_SCALE && (tc >> 24 & 7) == FAC_OTHER_A);
}

static void work_out_needs(void) {
    const u32 *r = drv.s.reg;
    u32 cc = r[GS_R_COLORCOMBINE], ac = r[GS_R_ALPHACOMBINE], depth = r[GS_R_DEPTH] & 15, fog = r[GS_R_FOGMODE] & 0xff;
    u32 c = unit_uses(cc), a = unit_uses(ac), n = 0;
    int cl = cc >> 12 & 3, co = cc >> 16 & 3, al = ac >> 12 & 3, ao = ac >> 16 & 3, tex, col;
    /* Nothing looks at alpha: skip what only the alpha unit wants. */
    if ((r[GS_R_BLEND] & 0xffff) == 0x0404 && (r[GS_R_ALPHATEST] & 7) == CMP_ALWAYS && !(r[GS_R_MISC] >> 5 & 1)) a = 0;
    if (c & USES_LOCAL_A) a |= USES_LOCAL;
    if (c & USES_OTHER_A) a |= USES_OTHER;
    tex = (c & USES_TEX) || (a & USES_TEX) || ((c & USES_OTHER) && co == OTHER_TEXTURE) || ((a & (USES_OTHER | USES_OTHER_A)) && ao == OTHER_TEXTURE)
        || ((r[GS_R_CHROMA] >> 24) && co == OTHER_TEXTURE);
    col = ((c & USES_LOCAL) && cl == ITERATED) || ((c & USES_OTHER) && co == OTHER_ITERATED)
        || ((a & (USES_LOCAL | USES_LOCAL_A)) && al == ITERATED) || ((a & (USES_OTHER | USES_OTHER_A)) && ao == OTHER_ITERATED)
        || fog == 1 || ((r[GS_R_CHROMA] >> 24) && co == OTHER_ITERATED);
    if (col) n |= GS_V_COLOR;
    if (tex) {
        n |= GS_V_ST16 | GS_V_OOW;
        if (settings.tmus > 1 && wants_unit1(r[GS_R_TEXCOMBINE])) n |= drv.s.hints & HINT_ST_DIFF_TMU1 ? NEED_UNIT1 | NEED_ST1 : NEED_UNIT1;
    }
    /* The "compare to bias" modes, 2 higher, still store the real depth. */
    if (depth == DEPTH_W || depth == DEPTH_W + 2 || fog == 2) n |= tex && (drv.s.hints & HINT_W_DIFF_TMU0) ? GS_V_OOW | NEED_FOGW : GS_V_OOW;
    if (depth == DEPTH_Z || depth == DEPTH_Z + 2) n |= GS_V_OOZ;
    if (line_off != 2 && n & GS_V_ST16 && n & (GS_V_OOZ | NEED_FOGW) && (!(n & GS_V_OOZ) || (line_known && !line_off))) n |= NEED_FROMW;
    drv.need = n;
}

/* Culling happens here, so the Pi never hears about it. */
static u32 for_pi(int r) { return r == GS_R_MISC ? drv.s.reg[r] & ~3u : drv.s.reg[r]; }

/* The registers work_out_needs() looks at, and the hints, which count as TEXCOMBINE. */
#define MATTERS (1u << GS_R_COLORCOMBINE | 1u << GS_R_ALPHACOMBINE | 1u << GS_R_DEPTH | 1u << GS_R_FOGMODE | 1u << GS_R_BLEND | 1u << GS_R_ALPHATEST | 1u << GS_R_MISC | 1u << GS_R_CHROMA | 1u << GS_R_TEXCOMBINE)
#define NEXT_BIT(bits, r) { while (!((bits) & 255u)) { (bits) >>= 8; (r) += 8; } while (!((bits) & 1u)) { (bits) >>= 1; (r)++; } }

/* Games change something every few triangles, so this looks only at what they touched. */
void state_flush(void) {
    int r, e, i;
    u32 d = drv.dirty & ((1u << GS_REGS) - 1), diff = 0, need = drv.need;
    if (drv.dirty) {
        if (all_dirty) { diff = (1u << GS_REGS) - 1; d = 0; }
        for (r = 0; d; d >>= 1, r++) { NEXT_BIT(d, r) if (for_pi(r) != on_pi[r]) diff |= 1u << r; }
        if (drv.dirty & MATTERS) work_out_needs();
        if (drv.dirty & (MATTERS | 1u << GS_R_CLIPMIN | 1u << GS_R_CLIPMAX)) {
            u32 lo = drv.s.reg[GS_R_CLIPMIN], hi = drv.s.reg[GS_R_CLIPMAX];
            cx0 = (s16)lo * 16; cy0 = ((int)lo >> 16) * 16; cx1 = (s16)hi * 16 - 1; cy1 = ((int)hi >> 16) * 16 - 1;
            own_w = !!(drv.s.hints & (HINT_W_DIFF_TMU0 | HINT_W_DIFF_TMU1));
            new_serial();
        }
        drv.dirty = 0; all_dirty = 0;
        if (diff) { if (drv.need != need) prim_close(); diff = settings_again(diff); }
        if (diff) {
            prim_close();
            for (r = 0; diff; r = e) {
                u32 *p;
                NEXT_BIT(diff, r)
                for (e = r + 1, d = diff >> 1; d & 3; e++) d >>= 1;            /* one unchanged register in between costs less than another command */
                p = cmd_begin(GS_STATE, r, (u32)(e - r));
                for (i = r; i < e; i++) p[i - r] = on_pi[i] = for_pi(i);
                diff = d;
            }
        }
    }
    if (drv.need != need) prim_close();
    if (drv.need & GS_V_ST16) tex_flush();
}

u32 to_argb(u32 c) {
    switch (drv.s.color_format) {
    case 1: return (c & 0xff00ff00u) | (c >> 16 & 0xff) | (c & 0xff) << 16;              /* ABGR */
    case 2: return c >> 8 | c << 24;                                                      /* RGBA */
    case 3: return c >> 24 | (c >> 8 & 0xff00) | (c & 0xff00) << 8 | (c & 0xff) << 24;    /* BGRA */
    }
    return c;
}

/* ------------------------------------------------------------------ vertices */
#define MAX_VERT 9                  /* dwords: position, colour, 1/w, 1/z, 1/w for fog, s, t, and s, t for unit 1 */
static int channel(float f) { int v = f2i(f); return v < 0 ? 0 : v > 255 ? 255 : v; }
static int lo16(u32 v) { return (int)(s16)(v & 0xffff); }
static int hi16(u32 v) { return (int)(s16)(v >> 16); }

/* Whole numbers and sixteenths without FISTP or floating-point compares, which are slow on a Pentium: after adding the right large number,
 * the wanted digits, rounded to nearest, are the low bits of the float. */
#define STEP_16TH 786432.0f         /* 1.5 * 2^19: the last bit of the sum is 1/16. For numbers under 2^18 */
#define STEP_ONE  12582912.0f       /* 1.5 * 2^23: the last bit of the sum is 1 */
#define ONE_BITS  0x4B400000u       /* that number as bits: 0 */

/* ------------------------------------------------------------------ primitives */
/* The command at the end of the stage stays open so that more vertices can join it. Lines and points are sent as they are;
 * triangles are packed, as described in glide_stream.h, which takes about half the bytes.
 *
 * This runs for every corner of every triangle, in the time the game needs for itself. So: whole numbers where possible, no copying,
 * nothing worked out twice, and count the instructions after any change (tests/count.py). */
typedef struct { int x, y; u32 w; int s, t; u32 c; int s1, t1; u32 z, fw, on_line, place, spare[4]; } corner_t;        /* what is sent of a vertex. c, s1 and t1 are 0 when not in use,
                                       z and fw anything: most games do without, and then the second half, a cache line, is left alone.
                                       Only with NEED_FROMW: on_line = 1: 1/z need not be sent, 2: in the same place as corner number "place" */
static u32 *hdr;                    /* NULL = none open */
static u8 *packed_at, *full;               /* where the next packed byte goes, and where to start another command. NULL = not packed */
static u32 oflags; static int osize, ocount;
#define SHAPES 0x10000u             /* in oflags: the open command is a GS_SHAPES */
#define WALLS  0x20000u             /* or a GS_WALLS */
#define FLOWS  0x40000u             /* or a GS_FLOWS */
/* A Pentium's data cache is 16 KB, 8 on the first ones, the game needs it too, and some PCs have no other: a Packard Bell of 1996 takes 28 clocks to
 * read a line from memory and 8 to write a dword that is not in the cache (docs/status.md). So the tables here are small and used over and over, and what is
 * about to be written is read first: that brings in a whole line. In recorded games 99% of the corners used again are among the last 32. */
#define SEEN 32
#ifdef __WATCOMC__
void touch(const void *);           /* Watcom drops a read whose value is not used, volatile or not */
#pragma aux touch = "test [eax],al" __parm [__eax] __modify __exact []
#define TOUCH(p) touch(p)
#else
#define TOUCH(p) (void)(p)
#endif
static corner_t seen_room[SEEN + 11], *seen;                               /* the last new corners of this command: number k is seen[k + 1 - oldest] */
static corner_t *top, *fresh; static int nseen, oldest;                              /* the last new corner, and where the next one is worked out */
static int last0, last1, last2;                                /* its last triangle, as such numbers. -1 = none yet */
static u8 where[256];                                          /* a guess at a corner's number, checked before use */
/* Neighbouring triangles share corners. What came of a corner lately is found again by its own numbers, which saves working it out: its number in the
 * open command, and on which sides it is outside the clip window. tag = serial, sides, number, and serial changes when those are no longer true.
 * Only what the open command uses is kept and compared, and again nearly every game needs only the first half. */
#define MEMO 32
typedef struct { u32 x, y, w, s, t, s1, t1, tag, r, g, b, a, z, w0, w1, spare; } memo_t;
static memo_t memo_room[MEMO + 1], *memo, *asked[8], nobody;            /* asked: where to remember a corner's number */
static u32 serial = 0x10000;                                    /* steps of 0x10000. 0 = never */
static u32 slots = (MEMO - 1) * sizeof(memo_t);                 /* 0 while shapes are moved: those are not remembered */
static u32 quick;                                               /* the open command's flags if corner.h knows them, or 0 */
static void all_forgotten(void) { int i, k; serial = 0x10000; for (i = 0; i <= MEMO; i++) { u32 *p = (u32 *)&memo_room[i]; for (k = 0; k < 16; k++) p[k] = 0; } }
/* Runs for every command, so nearly every wall in Quake: keep it small, and look at 1/z's variables only if there is a 1/z. */
static void new_serial(void) {
    u32 f = oflags;
    if ((f & ~(u32)(GS_V_COLOR | NEED_ST1)) != (GS_V_ST16 | GS_V_OOW) && ((f & ~(u32)(GS_V_COLOR | NEED_ST1 | NEED_FROMW)) != (GS_V_ST16 | GS_V_OOW | GS_V_OOZ) || !(f & NEED_FROMW || line_off))) f = 0;
    if (own_w || (f & GS_V_COLOR && drv.s.delta0_on)) f = 0;
    quick = f;
    if (!(serial += 0x10000)) all_forgotten();
}
#define KEEP (0xffu | NEED_ST1 | NEED_FOGW | NEED_FROMW)
#define TWO_CONTROL (GS_V_COLOR | GS_V_OOZ | NEED_ST1 | NEED_FOGW)

#ifdef __WATCOMC__
#define STORE(p, v) (*(u32 *)(p) = (v))
/* Arguments in registers. __watcall does not do that with -5s, so the compiler is told which, for each function. */
#pragma aux in_registers __parm [__eax] [__edx] [__ecx] __value [__eax] __modify [__eax __edx __ecx]
#pragma aux (in_registers) work_out
#pragma aux (in_registers) put_other
#pragma aux (in_registers) put_new
#pragma aux (in_registers) put
#pragma aux (in_registers) put_from_w
#pragma aux (in_registers) line_miss
#pragma aux (in_registers) join_corner
#pragma aux (in_registers) corner
#pragma aux (in_registers) shape
#pragma aux (in_registers) thin
#else
static void STORE(u8 *p, u32 v) { p[0] = (u8)v; p[1] = (u8)(v >> 8); p[2] = (u8)(v >> 16); p[3] = (u8)(v >> 24); }
#endif
static u32 *packed_end(void) { return hdr + 1 + ((packed_at - (u8 *)(hdr + 1)) + 3) / 4; }

static void shapes_close(void) {
    int op = GS_SHAPES;
    if (oflags & WALLS) { op = GS_WALLS; if ((packed_at - (u8 *)hdr) & 2) { *(u16 *)packed_at = GS_WALL_NONE; packed_at += 2; } }
    else if (oflags & FLOWS) op = GS_FLOWS;
    else STORE(packed_at, 0);
    hdr[0] = (u32)GS_HDR(op, oflags & 31, packed_end() - (hdr + 1)); stage_trim(packed_end());
}
void prim_close(void) {
    if (!hdr) return;
    if (oflags & (SHAPES | WALLS | FLOWS)) shapes_close();
    else if (packed_at == (u8 *)(hdr + 1)) stage_trim(hdr);             /* everything was off the screen */
    else if (packed_at) {
        STORE(packed_at, 0);
        hdr[0] = (u32)GS_HDR(GS_PACKED, (oflags & 0x1f) | (oflags & NEED_ST1 ? GS_K_TWO : 0) | (oflags & (NEED_FOGW | NEED_FROMW) ? (oflags & NEED_FROMW ? GS_K_FROMW : 0) | (oflags & NEED_FOGW ? GS_K_FOGW : 0) : 0) | ((oflags & (GS_V_OOW | GS_V_STF)) == GS_V_OOW ? GS_K_STEPS : 0), packed_end() - (hdr + 1));
        stage_trim(packed_end());
    } else hdr[0] = (u32)GS_HDR(oflags & NEED_ST1 ? GS_TRIS2 : GS_TRIS, oflags & 0xff, ocount * osize);
    hdr = NULL; packed_at = full = NULL;
}
/* Settings the Pi remembers (GS_SET). They come in groups that change together, such as all of a texture. One that comes back while triangles or walls are being put in a command
 * is 2 bytes in that command. The place in the list follows from the values, or is the one next to it, and there it is first only noted: many never come back. */
typedef struct { u32 key, v[3]; } group_t;                      /* key: first register + 1, and GS_SENT: the Pi has it */
#define GS_SENT 0x100u
static group_t groups[GS_SETS];
static const u8 group_first[GS_REGS] = { 0, 0, 0, 3, 3, 3, 6, 6, 8, 9, 9, 11, 12, 13, 13, 13, 16, 17, 17, 17, 20 }, group_size[GS_REGS] = { 3, 3, 3, 3, 3, 3, 2, 2, 1, 2, 2, 1, 1, 3, 3, 3, 1, 3, 3, 3, 1 };
static void forget_settings(void) { int i; for (i = 0; i < GS_SETS; i++) groups[i].key = 0; }
/* What is asked for from now on cannot be a corner from before a change, as the settings are part of it. */
static void seen_again(void);
static void after_settings(void) { seen_again(); last0 = last1 = last2 = -1; new_serial(); }
#define SAME_GROUP(g) (((g)->key & 255u) == key && !(((g)->v[0] ^ a) | ((g)->v[1] ^ b) | ((g)->v[2] ^ c)))
static int with_settings(void) { return hdr && packed_at && packed_at < full && !(oflags & (SHAPES | FLOWS)); }      /* the open command can have them */
/* Settings by number, as a part of the open command if it can have them. Also for palettes (tex.c). */
void settings_use(u32 nr) {
    u8 *p = packed_at;
    if (!with_settings()) { prim_close(); cmd_begin(GS_USE + (int)(nr >> 8), (int)(nr & 255u), 0); return; }
    packed_at = p + 2;
    if (oflags & WALLS) { *(u16 *)p = (u16)(GS_WALL_SET | nr); return; }
    p[0] = (u8)(nr >> 8 << 2 | 3); p[1] = (u8)nr; after_settings();
}
static u32 settings_again(u32 diff) {                           /* which registers are still to be sent */
    u32 rest = 0, d = diff, a, b, c, h, key, learn[11], use[11]; int r = 0, n, k, nlearn = 0, nuse = 0; group_t *g;
    while (d) {
        NEXT_BIT(d, r)
        k = group_first[r]; n = group_size[r]; key = (u32)k + 1;
        a = for_pi(k); b = n > 1 ? drv.s.reg[k + 1] : 0; c = n > 2 ? drv.s.reg[k + 2] : 0;
        h = a ^ a >> 7 ^ a >> 15 ^ b ^ b >> 9 ^ c << 2 ^ key << 4; h &= 1023; if (h >= GS_SETS) h -= 512;
        g = &groups[h];
        if (!SAME_GROUP(g)) { h ^= 1; g = &groups[h]; }
        if (SAME_GROUP(g) && g->key & GS_SENT) {
            use[nuse++] = h; on_pi[k] = a; if (n > 1) on_pi[k + 1] = b; if (n > 2) on_pi[k + 2] = c;
        } else if (SAME_GROUP(g)) { g->key |= GS_SENT; learn[nlearn++] = h; }
        else {
            if (g->key & GS_SENT && !(groups[h ^ 1].key & GS_SENT)) g = &groups[h ^ 1];
            g->key = key; g->v[0] = a; g->v[1] = b; g->v[2] = c; rest |= ((1u << n) - 1) << k;
        }
        n += k - r; d >>= n; r += n;
    }
    for (n = 0; n < nuse; n++) settings_use(use[n]);
    for (n = 0; n < nlearn; n++) {
        u32 *o; g = &groups[learn[n]]; r = (int)(g->key & 255u) - 1; k = group_size[r];
        prim_close(); o = cmd_begin(GS_SET, r, 1 + (u32)k); *o++ = learn[n]; for (key = 0; key < (u32)k; key++) o[key] = on_pi[r + key] = g->v[key];
    }
    return rest & diff;
}
static u32 *prim_open(u32 flags, int size, int count) {
    u32 *p;
    prim_close();
    p = cmd_begin(GS_TRIS, (int)(flags & 0xff), (u32)(size * count));
    hdr = p - 1; oflags = flags; osize = size; ocount = count;
    return p;
}
static int room(int more) { return (u32)(ocount + more) * osize < 400u; }
static void copy(u32 *d, const u32 *s, int n) { while (n--) *d++ = *s++; }

static void append(const u32 *v, int count) {
    copy(hdr + 1 + ocount * osize, v, count * osize);
    ocount += count;
    stage_trim(hdr + 1 + ocount * osize);
}
/* What repeated corners are looked up in starts on a cache line. The compiler only sees to 4 bytes. */
#define LINE(room) ((void *)(((size_t)(room) + 31) & ~(size_t)31))
static void clear_first(void) { static corner_t none; memo = LINE(memo_room); seen = LINE(seen_room); seen[0] = none; }      /* not const: the compiler puts those at odd addresses */
/* The list is full: it starts again after the last corner, which the next one is the difference from. */
static void seen_again(void) { seen[0] = *top; top = seen; oldest = nseen; }
/* Only for games that send 1/z or a fog 1/w of its own. Quake opens a command for nearly every wall: it must not even look at these variables,
 * as each may have to come from memory. */
static void line_open(u32 flags) {
    if (oflags & (GS_V_OOZ | NEED_FROMW)) corners_out += (u32)nseen;
    nseen = 0;
    if (line_off == 1 && drv.frames - line_when > line_wait) { line_off = 0; line_corners = corners_out; drv.dirty |= 1u << GS_R_TEXCOMBINE; }       /* the game may have begun since: look again */
    if (line_next) { line_a = next_a; line_b = next_b; line_most.f = 32768.0f / (line_b > 1.0f ? line_b : line_b < -1.0f ? -line_b : 1.0f); line_next = line_sent = 0; }
    if (flags & NEED_FROMW && !line_sent) { u32 *p = cmd_begin(GS_DEPTHLINE, 0, 2); p[0] = float_bits(line_a); p[1] = float_bits(line_b); line_sent = 1; }
}
static void packed_open(u32 flags) {
    prim_close();
    if ((oflags | flags) & (GS_V_OOZ | NEED_FROMW)) line_open(flags);
    hdr = cmd_begin(GS_PACKED, 0, 0) - 1; packed_at = (u8 *)(hdr + 1); full = (u8 *)(hdr + 370); oflags = flags;
    nseen = oldest = 0; clear_first(); top = seen; last0 = last1 = last2 = -1; new_serial();
}
/* Room for a shape of 8 corners in an open command with these flags. */
#define PACKED_ROOM(f) if (packed_at >= full || oflags != (f) || nseen > GS_K_MAX - 8) packed_open(f); \
    if (top >= seen + SEEN) seen_again();

/* A repeated texture looks the same a whole number of repeats further on, and 256 is that for both sides of every texture. So where s or t is too large
 * for 12.4, as on Quake's walls, a shape is moved to near 0: 2 to 4 bytes a corner instead of 8. 1: the next corner says how far, 2: use that. */
static int far_on, far_by[4], was_far;          /* far_by is 0 unless far_on. was_far: the last shape had to be moved, so the next is tried that way first */
#define WHOLE (256 * 16)
/* What nearly every corner needs lies together below, up to polygon(), and the rest after that: a Pentium's code cache is only 8 or 16 KB as well,
 * and parts that lie far apart can push each other out. */
static int work_out(corner_t *o, const GrVertex *v, u32 f);
static int far_corner(const GrVertex *v, int nr);
static void large_shape(const GrVertex *const *v, int nv, u32 f);

#ifdef __WATCOMC__                      /* the usual ones are in corner.h, and these are what it leaves */
#define IN_C(name) name##_c
#pragma aux (in_registers) put_new_c
#pragma aux (in_registers) corner_c
static void put_new_c(u32 join);
static int corner_c(const GrVertex *v, int nr);
#else
#define IN_C(name) name
#endif
static void put_from_w(u32 join);
static void put_new(u32 join);
static int corner(const GrVertex *v, int nr);        /* a corner's number, -1: it is new and in *fresh++, -2: s or t does not fit */
#define PLACE(v) (((v)->x ^ (v)->y * 32 ^ (v)->x >> 7) & 255)
/* Sends corner number k, or a new one. Returns its number. */
static int put(int k, u32 join) {
    if (k < 0) { put_new(join); return nseen - 1; }
    packed_at[0] = (u8)(join << 6 | 1); packed_at[1] = (u8)(nseen - k); packed_at += 2; return k;
}
#define SPOT(k) ((k) < 0 ? -9 : (k) == last0 ? 0 : (k) == last1 ? 1 : (k) == last2 ? 2 : -9)

/* The triangle that corner k makes with corners p and q of the last one. */
static int join_corner(int pq, int k) {
    if (pq == 1) k = put(k, 1);
    else if (pq == 3) { k = put(k, 2); last0 = last1; last1 = last2; }
    else { k = put(k, 3); last1 = last0; last0 = last2; }
    return last2 = k;
}

static int outside;                                             /* the sides on which every corner so far is outside */
static bits_t same_w; static float same_z;                      /* the last 1/w, and 16 divided by it: flat pictures have one for everything */
#ifdef __WATCOMC__
static void line_miss(corner_t *o);
#include "corner.h"
#endif
/* In the order they were asked: if two shared a slot, the last one's numbers are in it. */
#define REMEMBER(nr, number) { memo_t *m_ = asked[nr]; m_->tag = (m_->tag & 0xf00u) | serial | (u32)(number); }

static int far_away(int *i, int *k, int unit) {
    int *by = far_by + unit * 2;
    /* STEP_ONE's sums are right to 2^22, and beyond that they are larger still. Less is allowed here, so that no such sum looks right once it is moved. */
    if ((u32)(*i + 0x3e0000) > 0x7c0000u || (u32)(*k + 0x3e0000) > 0x7c0000u) return 0;
    if (far_on == 1) {
        u32 clamp = drv.s.reg[unit ? GS_R_TEXMODE1 : GS_R_TEXMODE];
        if ((drv.need & (NEED_UNIT1 | NEED_ST1)) == NEED_UNIT1) clamp |= drv.s.reg[GS_R_TEXMODE1];         /* the same s and t for both */
        by[0] = clamp & 4 ? 0 : (*i + WHOLE / 2) & ~(WHOLE - 1); by[1] = clamp & 8 ? 0 : (*k + WHOLE / 2) & ~(WHOLE - 1);
    }
    *i -= by[0]; *k -= by[1];
    return 1;
}
/* Works that out from a shape's first corner, after which corner() can do them all. Only for what corner.h knows, as this has to be small. */
static int how_far(const GrVertex *v) {
    const u32 *in = (const u32 *)v; bits_t a, b; int i, k;
    if ((int)in[8] <= 0x358637BD) return 0;
    if (in[8] != same_w.u) { same_w.u = in[8]; same_z = 16.0f / v->oow; }
    a.f = v->tmuvtx[0].sow * same_z + STEP_ONE; b.f = v->tmuvtx[0].tow * same_z + STEP_ONE;
    i = (int)(a.u - ONE_BITS); k = (int)(b.u - ONE_BITS);
    if (!far_away(&i, &k, 0)) return 0;
    if (quick & NEED_ST1) {
        a.f = v->tmuvtx[1].sow * same_z + STEP_ONE; b.f = v->tmuvtx[1].tow * same_z + STEP_ONE;
        i = (int)(a.u - ONE_BITS); k = (int)(b.u - ONE_BITS);
        if (!far_away(&i, &k, 1)) return 0;
    }
    return 1;
}

/* A convex shape of up to 8 corners, as a fan, with these flags. 0: s or t does not fit. */
static int shape(const GrVertex *const *v, int nv, u32 f) {
    int k[8], i, p, q, r;
    PACKED_ROOM(f)
    fresh = top + 1; outside = 15;
    i = 0;
    if (far_on) {
        memo = &nobody; slots = 0; nobody.tag = 0;
        if (quick) { if (!how_far(v[0])) return 0; }
        else { if ((k[0] = far_corner(v[0], 0)) == -2) return 0; i = 1; }
        far_on = 2;
    }
    for (; i < nv; i++) if ((k[i] = corner(v[i], i)) == -2) return 0;
    if (outside) return 1;
    drv.tris_out += (u32)nv - 2;
    p = SPOT(k[0]); q = SPOT(k[1]); r = SPOT(k[2]);
    if (p + q > 0 && p != q) k[2] = join_corner(p + q, k[2]);
    else if (q + r > 0 && q != r) k[0] = join_corner(q + r, k[0]);
    else if (r + p > 0 && r != p) k[1] = join_corner(r + p, k[1]);
    else { last0 = k[0] = put(k[0], 0); last1 = k[1] = put(k[1], 0); last2 = k[2] = put(k[2], 0); }
    REMEMBER(0, k[0]) REMEMBER(1, k[1]) REMEMBER(2, k[2])
    for (i = 3; i < nv; i++) {
        p = SPOT(k[0]); q = SPOT(k[i - 1]);
        if (p + q > 0 && p != q) k[i] = join_corner(p + q, k[i]);
        else { last0 = put(k[0], 0); last1 = put(k[i - 1], 0); last2 = k[i] = put(k[i], 0); }       /* two corners in one place */
        REMEMBER(i, k[i])
    }
    return 1;
}
static void any_shape(const GrVertex *const *v, int nv) {
    u32 f = drv.need & KEEP;
    if (was_far || !shape(v, nv, f)) large_shape(v, nv, f);
}

#define AREA2(a, b, c) (((b)->x - (a)->x) * ((c)->y - (a)->y) - ((b)->y - (a)->y) * ((c)->x - (a)->x))
/* Culled by the bits of the area: 0 and -0, or the sign. */
#define CULLED(area) (cull == 1 ? (int)(area).u <= 0 : cull == 2 ? (int)(area).u >= 0 || (area).u == 0x80000000u : !((area).u << 1))

/* Nothing shows of a triangle that lies between the middles of the pixels, as many do in a model far away. They are left out, unless the Pi draws more than
 * one sample for each of the game's pixels. SMALL: less than 8 pixels, by the bits of twice the area. Only those are looked at, as looking has its price too:
 * about one in 25 has to be left out to pay for the others. So drv.looks counts them, and at 0 it is over until the next frame. Tomb Raider puts its
 * corners on whole pixels and never gains. */
#define SMALL(area) (((area).u & 0x7fffffffu) < 0x41800000u && drv.looks > 0)
#define FINER(look) (GS_LOOK_GET(look, GS_LOOK_AA) > 1 || GS_LOOK_GET(look, GS_LOOK_SIZE) || GS_LOOK_GET(look, GS_LOOK_DOUBLE))
/* In 16ths the middles are 8, 24, 40 and so on. Take 8 off, and there is none from one corner to the others if all are alike but for their last four
 * bits, and none of them lies on one (then those bits are 0), which counts as in. */
#define GAP(a, b, c) ((((a) ^ (b)) | ((a) ^ (c))) < 16u && (a) & 15 && (b) & 15 && (c) & 15)
#define FITS_16(n) ((n) - (0x49400000u - 8 - 32768) < 65536u)              /* as in work_out(): what it makes of any other is something else */
void looks_again(void) { drv.looks = FINER(settings.look) ? 0 : 64; }
static int unseen(const GrVertex *a, const GrVertex *b, const GrVertex *c) {
    bits_t i, j, k;
    i.f = a->x + STEP_16TH; j.f = b->x + STEP_16TH; k.f = c->x + STEP_16TH; i.u -= 8; j.u -= 8; k.u -= 8;
    if (!GAP(i.u, j.u, k.u)) {
        i.f = a->y + STEP_16TH; j.f = b->y + STEP_16TH; k.f = c->y + STEP_16TH; i.u -= 8; j.u -= 8; k.u -= 8;
        if (!GAP(i.u, j.u, k.u)) { drv.looks--; return 0; }
    }
    if (!FITS_16(i.u)) return 0;
    if (drv.looks < 1024) drv.looks += 25;
    return 1;
}

#define FLAT (GS_V_ST16 | GS_V_OOW)
#define BITS(v, nr) (((const u32 *)(v))[nr])
static int thin(const GrVertex *a, const GrVertex *b, const GrVertex *c);
/* Same as shape(), for the most frequent one. */
static void triangle(const GrVertex *a, const GrVertex *b, const GrVertex *c) {
    int i, j, k, p, q, cull = (int)(drv.s.reg[GS_R_MISC] & 3); u32 f; bits_t area;
    drv.tris_in++;
    area.f = AREA2(a, b, c);
    if (CULLED(area) || !drv.open) return;
    if (SMALL(area) && unseen(a, b, c)) return;
    if (drv.dirty) state_flush();
    f = drv.need & KEEP;
    /* A column or a row of pixels, with nothing but a texture: that is how Blood draws everything. */
    if (f == FLAT && (BITS(c, 0) == BITS(a, 0) ? BITS(b, 1) == BITS(a, 1) : BITS(c, 1) == BITS(a, 1) && BITS(b, 0) == BITS(c, 0)) && thin(a, b, c)) return;
    PACKED_ROOM(f)
    fresh = top + 1; outside = 15;
    if ((i = corner(a, 0)) == -2 || (j = corner(b, 1)) == -2 || (k = corner(c, 2)) == -2) {
        const GrVertex *v[3]; v[0] = a; v[1] = b; v[2] = c; large_shape(v, 3, f); return;
    }
    if (outside) return;
    drv.tris_out++;
    p = SPOT(i); q = SPOT(j);
    if (p + q > 0 && p != q) { k = join_corner(p + q, k); REMEMBER(0, i) REMEMBER(1, j) REMEMBER(2, k) return; }
    f = (u32)SPOT(k);
    if (q + (int)f > 0 && q != (int)f) i = join_corner(q + (int)f, i);
    else if ((int)f + p > 0 && (int)f != p) j = join_corner((int)f + p, j);
    else { last0 = i = put(i, 0); last1 = j = put(j, 0); last2 = k = put(k, 0); }
    REMEMBER(0, i) REMEMBER(1, j) REMEMBER(2, k)
}

/* Convex polygons, as a fan. */
static void polygon(const GrVertex *const *v, int nv) {
    bits_t area; int i, cull = (int)(drv.s.reg[GS_R_MISC] & 3); const GrVertex *part[8];
    if (nv < 3) return;
    if (nv == 3) { triangle(v[0], v[1], v[2]); return; }
    drv.tris_in += (u32)nv - 2;
    if (!drv.open) return;
    /* It is convex, so its triangles all face one way, and once there is enough of it, that is known. Before that it may be rounding:
     * corners in 16ths of a pixel can give a sliver as long as the screen up to 128 pixels, either way, and a wall cut at the edge of the view often starts with one. */
    for (area.f = 0, i = 1; i + 1 < nv && (area.u & 0x7fffffffu) < 0x43800000u; i++) area.f += AREA2(v[0], v[i], v[i + 1]);
    if (CULLED(area)) return;
    if (SMALL(area)) { for (i = 1; i + 1 < nv && unseen(v[0], v[i], v[i + 1]); i++) ; if (i + 1 == nv) return; }
    if (drv.dirty) state_flush();
    if (nv <= 8) { any_shape(v, nv); return; }
    for (part[0] = v[0], i = 1; i + 1 < nv; i += 6) { int n; for (n = 1; n < 8 && i + n - 1 < nv; n++) part[n] = v[i + n - 1]; any_shape(part, n); }
}

static const GrVertex *plist[128];
static void poly_list(int n, const GrVertex *v) { int i; if (n > 128) n = 128; for (i = 0; i < n; i++) plist[i] = v + i; polygon(plist, n); }
static void poly_index(int n, const int *l, const GrVertex *v) { int i; if (n > 128) n = 128; for (i = 0; i < n; i++) plist[i] = v + l[i]; polygon(plist, n); }

/* ------------------------------------------------------------------ the less frequent ways */
#define PAIR(into, shift, dx, dy, a, b) { \
    u32 x_ = (u32)(dx), y_ = (u32)(dy); \
    if (((x_ + 128) | (y_ + 128)) < 256u) { x_ &= 255; y_ <<= 8; STORE(p, x_ | y_); p += 2; into |= 1u << (shift); } \
    else if (((x_ + 2048) | (y_ + 2048)) < 4096u) { x_ &= 4095; y_ <<= 12; STORE(p, x_ | y_); p += 3; into |= 2u << (shift); } \
    else { x_ = (u32)(a); y_ = (u32)(b); x_ &= 0xffff; y_ <<= 16; STORE(p, x_ | y_); p += 4; into |= 3u << (shift); } }
#define LONG(into, shift, v, old) { \
    u32 d_ = (v) - (old); \
    if (d_) { \
        if (d_ + 0x800000u < 0x1000000u) { STORE(p, d_); if (d_ + 0x8000u < 0x10000u) { p += 2; into |= 1u << (shift); } else { p += 3; into |= 2u << (shift); } } \
        else { STORE(p, (v)); p += 4; into |= 3u << (shift); } } }
/* 1/w, in the steps of GS_K_STEPS */
#define STEPS(into, shift, v, old) { \
    u32 d_ = (v) - (old); \
    if (d_) { \
        if (d_ + 128 < 256u) { *p++ = (u8)d_; into |= 1u << (shift); } \
        else if (d_ + 0x8000u < 0x10000u) { STORE(p, d_); p += 2; into |= 2u << (shift); } \
        else { STORE(p, (v)); p += 3; into |= 3u << (shift); } } }
#define SHADE(into, v, old) { \
    u32 c_ = (v), d_ = c_ ^ (old); \
    if (d_) { STORE(p, c_); if (d_ >> 24) { p += 4; into |= 3; } else if (!((c_ ^ c_ >> 8) & 0xffff)) { p++; into |= 1; } else { p += 3; into |= 2; } } }

/* The parts that few games use often go after all the rest of the driver. In between, they push the drawing and the texture calls onto the same places
 * in the code cache (16 KB, four ways): that cost Quake 3% on a Pentium MMX. tools/speed/lines.py counts it. */
#ifdef __WATCOMC__
#pragma code_seg("SELDOM", "CODE")
#endif
/* A triangle one pixel wide, if it is one of the "lines" in glide_stream.h: 2 to 5 bytes instead of 20, when it is next to the last one. 0: it is not.
 * The last one's numbers are still true while nothing has been put in the command after it: at, and serial for which command that is. */
static int thin(const GrVertex *a, const GrVertex *b, const GrVertex *c) {
    static struct { u8 *at; u32 serial, w; int row, x, p, q, s, t, s1, t1, ms, mt, far_s, far_t; } l;
    const u32 *ia = (const u32 *)a, *ib = (const u32 *)b, *ic = (const u32 *)c; bits_t x, y, z, w; int row = ia[0] != ic[0], at, p, q, s, t, s1, t1, d, e; u32 n;
    if ((ib[9] ^ ic[9]) | (ib[10] ^ ic[10]) | (ia[8] ^ ib[8]) | (ia[8] ^ ic[8]) || (int)ia[8] <= 0x358637BD) return 0;
    if (row) { x.f = a->y + STEP_16TH; w.f = b->y + STEP_16TH; y.f = a->x + STEP_16TH; z.f = c->x + STEP_16TH; }
    else { x.f = a->x + STEP_16TH; w.f = b->x + STEP_16TH; y.f = a->y + STEP_16TH; z.f = c->y + STEP_16TH; }
    at = (int)(x.u - 0x49400000u); p = (int)(y.u - 0x49400000u); q = (int)(z.u - 0x49400000u);
    if (w.u - x.u != 16 || (u32)(at + 32000) > 64000u || (u32)(p + 32000) > 64000u || (u32)(q + 32000) > 64000u) return 0;
    if (ia[8] != same_w.u) { same_w.u = ia[8]; same_z = 16.0f / a->oow; }
    x.f = a->tmuvtx[0].sow * same_z + STEP_ONE; y.f = a->tmuvtx[0].tow * same_z + STEP_ONE; z.f = b->tmuvtx[0].sow * same_z + STEP_ONE; w.f = b->tmuvtx[0].tow * same_z + STEP_ONE;
    s = (int)(x.u - ONE_BITS); t = (int)(y.u - ONE_BITS); s1 = (int)(z.u - ONE_BITS); t1 = (int)(w.u - ONE_BITS);
    /* as far_away(): beyond this the sums are not right */
    if ((u32)(s + 0x3e0000) > 0x7c0000u || (u32)(t + 0x3e0000) > 0x7c0000u || (u32)(s1 + 0x3e0000) > 0x7c0000u || (u32)(t1 + 0x3e0000) > 0x7c0000u) return 0;
    if (l.at == packed_at && l.serial == serial && quick == FLAT && packed_at < full && l.row == row && l.x + 16 == at && l.w == ia[8]
        && !((d = p - l.p) & 15) && (u32)(d + 2032) <= 4064u && !((e = q - l.q) & 15) && (u32)(e + 2032) <= 4064u
        && (u32)(s - l.far_s + 32700) <= 65400u && (u32)(t - l.far_t + 32700) <= 65400u && (u32)(s1 - l.far_s + 32700) <= 65400u && (u32)(t1 - l.far_t + 32700) <= 65400u) {
        u8 *to = packed_at; u32 one = (u32)row << 6 | 2, two = 0;
        {   u8 *p = to + 2;
            if (d) { if (d == 16) two = 1; else if (d == -16) two = 2; else { two = 3; *p++ = (u8)(d >> 4); } }
            if (e) { if (e == 16) two |= 4; else if (e == -16) two |= 8; else { two |= 12; *p++ = (u8)(e >> 4); } }
            d = s - l.s; e = t - l.t;
            if (d != l.ms || e != l.mt) { if (!(d | e)) two |= 0x80; else PAIR(one, 2, d, e, s - l.far_s, t - l.far_t) }
            l.ms = d; l.mt = e; d = s1 - l.s1; e = t1 - l.t1;
            if (d != l.ms || e != l.mt) {
                if (e == l.mt && (u32)(d + 128) < 256u) { two |= 0x10; *p++ = (u8)d; }
                else if (d == l.ms && (u32)(e + 128) < 256u) { two |= 0x20; *p++ = (u8)e; }
                else { n = 0; PAIR(n, 0, d, e, s1 - l.far_s, t1 - l.far_t) two |= (n + 2) << 4; }
            }
            to[0] = (u8)one; to[1] = (u8)two; packed_at = p;
        }
        last0 = last1 = last2 = -1; drv.tris_out++;
    } else {                                        /* the first: as any other, but with three corners of its own, which is what the next one starts from */
        const GrVertex *v[3]; u32 before = drv.tris_out;
        v[0] = a; v[1] = b; v[2] = c; last0 = last1 = last2 = -1; l.at = NULL;
        any_shape(v, 3);
        if (drv.tris_out == before || quick != FLAT) return 1;      /* it was off the screen, or s or t had to go as they are */
        l.far_s = l.far_t = 0;
        if (was_far) { u32 clamp = drv.s.reg[GS_R_TEXMODE]; if (drv.need & NEED_UNIT1) clamp |= drv.s.reg[GS_R_TEXMODE1];
            if (!(clamp & 4)) l.far_s = (s + WHOLE / 2) & ~(WHOLE - 1);
            if (!(clamp & 8)) l.far_t = (t + WHOLE / 2) & ~(WHOLE - 1); }
        l.serial = serial; l.row = row; l.w = ia[8]; l.ms = l.mt = 0;
    }
    l.at = packed_at; l.x = at; l.p = p; l.q = q; l.s = s; l.t = t; l.s1 = s1; l.t1 = t1;
    return 1;
}

/* Sends the corner that was worked out in top + 1. Every new corner comes through here, so the layouts nearly every game uses have their own
 * lines, and the one for two textures its own function: the fewer things one function has to think of, the better the compiler does. */
static void put_other(u32 join, const corner_t *o) {
    u8 *p = packed_at + 2; u32 f = oflags, two = 0;
    if ((f & ~(u32)(GS_V_COLOR | GS_V_OOZ)) == (GS_V_ST16 | GS_V_OOW | NEED_ST1)) {
        PAIR(join, 4, o[1].x - o->x, o[1].y - o->y, o[1].x, o[1].y)
        SHADE(two, o[1].c, o->c)                                    /* what is not in use is 0 in both, and sends nothing */
        STEPS(join, 2, o[1].w, o->w)
        if (f & GS_V_OOZ) LONG(two, 2, o[1].z, o->z)
        PAIR(join, 0, o[1].s - o->s, o[1].t - o->t, o[1].s, o[1].t)
        PAIR(two, 4, o[1].s1 - o->s1, o[1].t1 - o->t1, o[1].s1, o[1].t1)
        packed_at[0] = (u8)join; packed_at[1] = (u8)two; packed_at = p;
        return;
    }
    if (!(f & TWO_CONTROL)) p--;
    PAIR(join, 4, o[1].x - o->x, o[1].y - o->y, o[1].x, o[1].y)
    if (f & GS_V_COLOR) SHADE(two, o[1].c, o->c)
    if (f & GS_V_STF) LONG(join, 2, o[1].w, o->w)
    else if (f & GS_V_OOW) STEPS(join, 2, o[1].w, o->w)
    if (f & GS_V_OOZ) LONG(two, 2, o[1].z, o->z)
    if (f & NEED_FOGW) { if (f & GS_V_STF) LONG(two, 6, o[1].fw, o->fw) else STEPS(two, 6, o[1].fw, o->fw) }
    if (f & GS_V_ST16) {
        PAIR(join, 0, o[1].s - o->s, o[1].t - o->t, o[1].s, o[1].t)
        if (f & NEED_ST1) PAIR(two, 4, o[1].s1 - o->s1, o[1].t1 - o->t1, o[1].s1, o[1].t1)
    } else if (f & GS_V_STF) {
        STORE(p, (u32)o[1].s); STORE(p + 4, (u32)o[1].t); p += 8;
        if (f & NEED_ST1) { STORE(p, (u32)o[1].s1); STORE(p + 4, (u32)o[1].t1); p += 8; }
    }
    packed_at[0] = (u8)join;
    if (f & TWO_CONTROL) packed_at[1] = (u8)two;
    packed_at = p;
}
/* GS_K_FROMW */
#define SHADE_FROMW(into, v, old, grey_too) { \
    u32 c_ = (v), d_ = c_ ^ (old); \
    if (d_ >> 24) { into |= 3; if (grey_too && !((c_ ^ c_ >> 8) & 0xffff)) { u32 g_ = c_ >> 24 << 8 | (c_ & 255); STORE(p, g_); p += 2; into |= 8; } else { STORE(p, c_); p += 4; } } \
    else if (d_) { STORE(p, c_); if (!((c_ ^ c_ >> 8) & 0xffff)) { p++; into |= 1; } else { p += 3; into |= 2; } } }
static void put_from_w(u32 join) {
    corner_t *o = top, *n = o + 1, *e; u8 *p = packed_at; u32 two = 0, f = oflags, d; 
    top = n; join <<= 6;
    TOUCH(p + 32);
    where[PLACE(n)] = (u8)nseen;
    if (n->on_line == 2) {
        e = &seen[(int)n->place + 1 - oldest]; p += 3;
        SHADE_FROMW(two, n->c, e->c, 1)
        if (n->s != e->s || n->t != e->t) PAIR(join, 2, n->s - e->s, n->t - e->t, n->s, n->t)
        if (n->s1 != e->s1 || n->t1 != e->t1) PAIR(two, 4, n->s1 - e->s1, n->t1 - e->t1, n->s1, n->t1)
        packed_at[0] = (u8)(join | 2); packed_at[1] = (u8)(nseen++ - (int)n->place); packed_at[2] = (u8)two; packed_at = p;
        return;
    }
    nseen++; p += 2;
    PAIR(join, 4, n->x - o->x, n->y - o->y, n->x, n->y)
    SHADE_FROMW(two, n->c, o->c, n->on_line)
    STEPS(join, 2, n->w, o->w)
    if (!n->on_line) { if (n->z == o->z) two |= 4; else { STORE(p, n->z); p += 4; two |= 12; } }
    if (f & NEED_FOGW && n->fw != n->w) {
        d = n->fw - o->fw;
        if (d + 128 < 256u) { *p++ = (u8)d; two |= 1u << 6; } else if (d + 0x8000u < 0x10000u) { STORE(p, d); p += 2; two |= 2u << 6; } else { STORE(p, n->fw); p += 3; two |= 3u << 6; }
    }
    PAIR(join, 0, n->s - o->s, n->t - o->t, n->s, n->t)
    if (f & NEED_ST1) PAIR(two, 4, n->s1 - o->s1, n->t1 - o->t1, n->s1, n->t1)
    packed_at[0] = (u8)join; packed_at[1] = (u8)two; packed_at = p;
}
/* Looks for a and b among the corners that are not on the line: two that differ enough give one, and it is used when most of the others are on it. */
static void line_learn(float w, float z) {
    static float w0, z0, w1, z1, a, b; static int n, bad; float d;
    if (!(w > 1e-6f && w < 1e6f)) return;
    if (++line_tries > (line_known ? 4096u : 1024u)) {              /* are three in four corners not on it? Then it is not such a game, or a menu */
        int off = corners_out + (u32)nseen - line_corners < line_tries + line_tries / 3;
        line_tries = 0; line_corners = corners_out + (u32)nseen;
        if (!off) line_wait = 16;
        else { line_off = 1; n = 0; if (line_wait < 256) line_wait *= 2; line_when = drv.frames; drv.dirty |= 1u << GS_R_TEXCOMBINE; full = NULL; return; }
    }
    if (!n) { w0 = w1 = w; z0 = z1 = z; n = 1; bad = 0; return; }
    d = n == 1 ? 0 : a + b * w - z;
    if (d > 0.5f || d < -0.5f) { if (++bad > 4 + n / 4) n = 0; return; }
    if (n == 1 && w < w0 * 1.1f && w > w0 * 0.9f) return;
    n++;
    if (w < w0) { w0 = w; z0 = z; } else if (w > w1) { w1 = w; z1 = z; } else if (n > 2) goto known;
    b = (z1 - z0) / (w1 - w0); a = z0 - b * w0;
known:
    if (n < 24 || w1 < w0 * 1.25f || (line_known && line_when == drv.frames)) return;
    if (line_known) {                       /* the same one again? */
        float p = a - line_a + (b - line_b) * w0, q = a - line_a + (b - line_b) * w1;
        if (p < 0.25f && p > -0.25f && q < 0.25f && q > -0.25f) { n = 0; return; }
    }
    next_a = a; next_b = b; line_known = line_next = 1; line_when = drv.frames; line_tries = 0; line_corners = corners_out + (u32)nseen; n = 0; full = NULL; drv.dirty |= 1u << GS_R_TEXCOMBINE;
}
#ifdef __WATCOMC__
static void line_miss(corner_t *o) { bits_t z; z.u = o->z; o->on_line = 0; if (!line_off) line_learn(same_w.f, z.f); }        /* from corner.h */
#endif
/* What NEED_FROMW needs to know of a new corner. k = where to look for one in the same place, and w = the 1/w that 1/z follows from. corner.h has this too. */
static void follow(corner_t *o, u32 f, int k, float w) {
    const corner_t *e; bits_t d, z, near_w;
    z.u = o->z;
    if (!(f & NEED_FROMW)) { if (!line_off) line_learn(w, z.f); return; }
    if (k >= oldest && k < nseen && (e = &seen[k + 1 - oldest], e->x == o->x) && e->y == o->y && e->w == o->w && (!(f & GS_V_OOZ) || e->z == o->z) && (!(f & NEED_FOGW) || e->fw == o->fw)) {
        o->place = (u32)k; o->on_line = 2; return;
    }
    o->on_line = 1;
    if (!(f & GS_V_OOZ)) return;
    d.f = w * line_b + line_a - z.f; near_w.f = w;
    if ((d.u & 0x7fffffffu) > 0x3f000000u || near_w.u > line_most.u) { o->on_line = 0; if (!line_off) line_learn(w, z.f); }                /* half a step of a Voodoo's depth buffer */
}
#ifdef __WATCOMC__
#define corners_off 0
#else
int corners_off;
#endif
static void IN_C(put_new)(u32 join) {
    const corner_t *o = top; u8 *p = packed_at; u32 two;
    if (oflags & NEED_FROMW) { put_from_w(join); return; }
    top = (corner_t *)(o + 1); join <<= 6;
    TOUCH(p + 32);
    where[PLACE(o + 1)] = (u8)nseen++;
    if (oflags == (GS_V_ST16 | GS_V_OOW)) {
        p++;
        PAIR(join, 4, o[1].x - o->x, o[1].y - o->y, o[1].x, o[1].y)
        STEPS(join, 2, o[1].w, o->w)
        PAIR(join, 0, o[1].s - o->s, o[1].t - o->t, o[1].s, o[1].t)
        packed_at[0] = (u8)join; packed_at = p;
    } else if ((oflags & ~(u32)(GS_V_COLOR | GS_V_OOZ)) == (GS_V_ST16 | GS_V_OOW)) {
        p += 2; two = 0;
        PAIR(join, 4, o[1].x - o->x, o[1].y - o->y, o[1].x, o[1].y)
        SHADE(two, o[1].c, o->c)
        STEPS(join, 2, o[1].w, o->w)
        if (oflags & GS_V_OOZ) LONG(two, 2, o[1].z, o->z)
        /* Too far for a difference, but a corner of the texture? (corners_off is only for the tests: what comes out must draw the same.) */
        if (!corners_off && (u32)(o[1].s - o->s + 2048) >= 4096u | (u32)(o[1].t - o->t + 2048) >= 4096u && !((o[1].s | o[1].t) & ~0xff0) && !((o[1].s + 16 | o[1].t + 16) & 0xfe0)) { join |= (u32)(o[1].s >> 4 & 1 | o[1].t >> 3 & 2); two |= 0x20; }
        else PAIR(join, 0, o[1].s - o->s, o[1].t - o->t, o[1].s, o[1].t)
        packed_at[0] = (u8)join; packed_at[1] = (u8)two; packed_at = p;
    } else put_other(join, o);
}
/* Whole pixels apart and less than one must both give another slot. A float from 256 to 511 has its ones at bit 15, from 512 at bit 14. */
static memo_t *slot(const u32 *in) { u32 a = in[0] >> 2 ^ in[1]; return (memo_t *)((u8 *)memo + ((a >> 4 ^ a) >> 6 & slots)); }
/* The numbers of a corner that this command uses. m's tag is 0 until its number is known. */
static void keep(memo_t *m, const u32 *in, u32 f) {
    m->x = in[0]; m->y = in[1]; m->w = in[8]; m->s = in[9]; m->t = in[10]; m->tag = 0;
    if (f & NEED_ST1) { m->s1 = in[12]; m->t1 = in[13]; }
    if (f & GS_V_COLOR) { m->r = in[3]; m->g = in[4]; m->b = in[5]; m->a = in[7]; }
    if (f & GS_V_OOZ) m->z = in[6];
    if (own_w) { m->w0 = in[11]; m->w1 = in[14]; }
}
static int same_corner(const corner_t *e, const corner_t *o, u32 f) {
    return e->x == o->x && e->y == o->y && e->s == o->s && e->t == o->t && e->w == o->w && e->c == o->c && e->s1 == o->s1 && e->t1 == o->t1
        && (!(f & GS_V_OOZ) || e->z == o->z) && (!(f & NEED_FOGW) || e->fw == o->fw);
}

/* A corner's number, -1: it is new and in *fresh++, -2: s or t does not fit. */
static int IN_C(corner)(const GrVertex *v, int nr) {
    const u32 *in = (const u32 *)v; int k; u32 f = oflags; corner_t *o;
    memo_t *m = slot(in);
    asked[nr] = m;
    if ((m->tag ^ serial) < 0x10000u && m->x == in[0] && m->y == in[1] && !((m->w ^ in[8]) | (m->s ^ in[9]) | (m->t ^ in[10]))
        && (!(f & NEED_ST1) || !((m->s1 ^ in[12]) | (m->t1 ^ in[13])))
        && (!(f & GS_V_COLOR) || !((m->r ^ in[3]) | (m->g ^ in[4]) | (m->b ^ in[5]) | (m->a ^ in[7])))
        && (!(f & GS_V_OOZ) || m->z == in[6]) && (!own_w || !((m->w0 ^ in[11]) | (m->w1 ^ in[14])))) {
        outside &= (int)(m->tag >> 8 & 15); return (int)(m->tag & 255);
    }
    o = fresh;
    TOUCH(o);                                                       /* m's line was read with its tag */
    if (f & GS_V_COLOR) TOUCH(&m->r);
    if ((f & (GS_V_ST16 | GS_V_OOW | NEED_FOGW)) == (GS_V_ST16 | GS_V_OOW) && !own_w) {
        /* work_out() for what nearly every game sends. A division takes a Pentium up to 39 clocks, but whole-number work can go on beside it:
         * so nothing else may touch a float, call or branch between the division and the use of its answer. */
        bits_t a, b; int i;
        a.f = v->x + STEP_16TH; b.f = v->y + STEP_16TH;
        i = (int)(a.u - 0x49400000u); k = (int)(b.u - 0x49400000u);
        if ((u32)(i + 32768) > 65535u) i = (s16)f2i(v->x * 16.0f);
        if ((u32)(k + 32768) > 65535u) k = (s16)f2i(v->y * 16.0f);
        o->x = i; o->y = k; o->c = 0;
        if (f & GS_V_COLOR) {
            const float *c = drv.s.delta0_on ? drv.s.delta0 : &v->r; bits_t r, g;
            r.f = c[0] + STEP_ONE; g.f = c[1] + STEP_ONE; b.f = c[2] + STEP_ONE; a.f = v->a + STEP_ONE;
            r.u -= ONE_BITS; g.u -= ONE_BITS; b.u -= ONE_BITS; a.u -= ONE_BITS;
            if ((r.u | g.u | b.u | a.u) > 255u) { a.u = (u32)channel(v->a); r.u = (u32)channel(c[0]); g.u = (u32)channel(c[1]); b.u = (u32)channel(c[2]); }
            o->c = ((a.u << 8 | r.u) << 8 | g.u) << 8 | b.u;
        }
        if ((int)in[8] <= 0x358637BD) return -2;                    /* 1e-6. Positive floats sort like whole numbers */
        if (in[8] == same_w.u) {
            keep(m, in, f);
            a.f = v->tmuvtx[0].sow * same_z + STEP_ONE; b.f = v->tmuvtx[0].tow * same_z + STEP_ONE;
        } else {
            float z = 16.0f / v->oow;
            keep(m, in, f);
            same_w.u = in[8];
            a.f = v->tmuvtx[0].sow * z + STEP_ONE; b.f = v->tmuvtx[0].tow * z + STEP_ONE; same_z = z;
        }
        o->w = GS_STEP(in[8]); o->s1 = o->t1 = 0;
        if (f & GS_V_OOZ) o->z = in[6];
        i = (int)(a.u - ONE_BITS) - far_by[0]; k = (int)(b.u - ONE_BITS) - far_by[1];
        o->s = i; o->t = k;
        if ((u32)(i + 32700) > 65400u || (u32)(k + 32700) > 65400u) return -2;
        if (f & NEED_ST1) {
            a.f = v->tmuvtx[1].sow * same_z + STEP_ONE; b.f = v->tmuvtx[1].tow * same_z + STEP_ONE;
            i = (int)(a.u - ONE_BITS) - far_by[2]; k = (int)(b.u - ONE_BITS) - far_by[3];
            o->s1 = i; o->t1 = k;
            if ((u32)(i + 32700) > 65400u || (u32)(k + 32700) > 65400u) return -2;
        }
    } else {
        if (!work_out(o, v, f)) return -2;
        keep(m, in, f);
    }
    k = 0;
    if (o->x < cx0) k = 1;
    if (o->x > cx1) k |= 2;
    if (o->y < cy0) k |= 4;
    if (o->y > cy1) k |= 8;
    m->tag = (u32)k << 8; outside &= k;
    k = where[PLACE(o)];
    if (k >= oldest && k < nseen && same_corner(&seen[k + 1 - oldest], o, f)) return k;
    if (f & (GS_V_OOZ | NEED_FROMW)) follow(o, f, k, f & NEED_FOGW || !(drv.s.hints & HINT_W_DIFF_TMU0) ? v->oow : v->tmuvtx[0].oow);
    fresh = o + 1;
    return -1;
}
/* A corner as sent. 0: s or t does not fit 12.4. */
static int work_out(corner_t *o, const GrVertex *v, u32 f) {
    const u32 *in = (const u32 *)v; bits_t a, b; int i, k; float z;
    a.f = v->x + STEP_16TH; b.f = v->y + STEP_16TH;
    i = (int)(a.u - 0x49400000u); k = (int)(b.u - 0x49400000u);
    /* Fixed point that wraps, as on the chip: games "snap" vertices by adding a large number. */
    if ((u32)(i + 32768) > 65535u) i = (s16)f2i(v->x * 16.0f);
    if ((u32)(k + 32768) > 65535u) k = (s16)f2i(v->y * 16.0f);
    o->x = i; o->y = k;
    if (f & GS_V_COLOR) {
        const float *c = drv.s.delta0_on ? drv.s.delta0 : &v->r; bits_t r, g;
        r.f = c[0] + STEP_ONE; g.f = c[1] + STEP_ONE; b.f = c[2] + STEP_ONE; a.f = v->a + STEP_ONE;
        r.u -= ONE_BITS; g.u -= ONE_BITS; b.u -= ONE_BITS; a.u -= ONE_BITS;
        if ((r.u | g.u | b.u | a.u) > 255u) { a.u = (u32)channel(v->a); r.u = (u32)channel(c[0]); g.u = (u32)channel(c[1]); b.u = (u32)channel(c[2]); }
        o->c = ((a.u << 8 | r.u) << 8 | g.u) << 8 | b.u;
    } else o->c = 0;
    o->w = 0;
    if (f & GS_V_OOW) {
        a.u = in[8];
        if ((f & (GS_V_ST16 | GS_V_STF)) && (drv.s.hints & HINT_W_DIFF_TMU0)) a.u = in[11];
        o->w = GS_STEP(a.u);
    }
    o->z = f & GS_V_OOZ ? in[6] : 0;
    if (f & GS_V_ST16) {
        if ((int)a.u <= 0x358637BD) return 0;                          /* 1e-6. Positive floats sort like whole numbers */
        z = 16.0f / a.f;
        a.f = v->tmuvtx[0].sow * z + STEP_ONE; b.f = v->tmuvtx[0].tow * z + STEP_ONE;
        i = (int)(a.u - ONE_BITS); k = (int)(b.u - ONE_BITS);
        if (far_on && !far_away(&i, &k, 0)) return 0;
        o->s = i; o->t = k;
        if ((u32)(i + 32700) > 65400u || (u32)(k + 32700) > 65400u) return 0;
        if (f & NEED_ST1) {
            if (drv.s.hints & HINT_W_DIFF_TMU1) { if ((int)in[14] <= 0x358637BD) return 0; z = 16.0f / v->tmuvtx[1].oow; }
            a.f = v->tmuvtx[1].sow * z + STEP_ONE; b.f = v->tmuvtx[1].tow * z + STEP_ONE;
            i = (int)(a.u - ONE_BITS); k = (int)(b.u - ONE_BITS);
            if (far_on && !far_away(&i, &k, 1)) return 0;
            o->s1 = i; o->t1 = k;
            if ((u32)(i + 32700) > 65400u || (u32)(k + 32700) > 65400u) return 0;
        } else o->s1 = o->t1 = 0;
    } else {
        o->s = o->t = o->s1 = o->t1 = 0;
        if (f & GS_V_STF) {                                            /* 1/w rounded as in the other forms, or a wall that is drawn twice would not be in one place. s/w and t/w follow it */
            float far_w = a.f; a.u = o->w <<= 10; z = (int)a.u > 0x358637BD ? a.f / far_w : 1.0f;
            b.f = v->tmuvtx[0].sow * z; o->s = (int)b.u; b.f = v->tmuvtx[0].tow * z; o->t = (int)b.u;
            if (f & NEED_ST1) { b.f = v->tmuvtx[1].sow * z; o->s1 = (int)b.u; b.f = v->tmuvtx[1].tow * z; o->t1 = (int)b.u; }
        }
    }
    o->fw = !(f & NEED_FOGW) ? 0 : GS_STEP(in[8]) << (f & GS_V_STF ? 10 : 0);
    return 1;
}

/* The first corner of a shape that is moved, for the less usual layouts. Its corners' numbers are not for others, so they are not remembered. Whole corners that are the same may still be shared. */
static int far_corner(const GrVertex *v, int nr) {
    corner_t *o = fresh; int k = 0; u32 f = oflags;
    asked[nr] = &nobody;
    if (!work_out(o, v, f)) return -2;
    far_on = 2; nobody.tag = 0;
    if (o->x < cx0) k = 1;
    if (o->x > cx1) k |= 2;
    if (o->y < cy0) k |= 4;
    if (o->y > cy1) k |= 8;
    outside &= k;
    k = where[PLACE(o)];
    if (k >= oldest && k < nseen && same_corner(&seen[k + 1 - oldest], o, f)) return k;
    if (f & (GS_V_OOZ | NEED_FROMW)) follow(o, f, k, f & NEED_FOGW || !(drv.s.hints & HINT_W_DIFF_TMU0) ? v->oow : v->tmuvtx[0].oow);
    fresh = o + 1;
    return -1;
}
/* s or t does not fit: moved by whole repeats if that helps, or else as floats. */
static void large_shape(const GrVertex *const *v, int nv, u32 f) {
    int ok = 0;
    was_far = 0;
    if (f & GS_V_ST16) {
        far_on = 1; ok = shape(v, nv, f); far_on = 0; memo = LINE(memo_room); slots = (MEMO - 1) * sizeof(memo_t);
        if (ok) was_far = far_by[0] | far_by[1] | far_by[2] | far_by[3];
        far_by[0] = far_by[1] = far_by[2] = far_by[3] = 0; }
    if (!ok) shape(v, nv, (f & ~(GS_V_ST16 | NEED_FROMW)) | GS_V_STF);
}
/* One vertex. Returns its size in dwords, or 0 if s or t does not fit 12.4. */
static int encode(u32 *o, const GrVertex *v, u32 f) {
    const u32 *in = (const u32 *)v; u32 *p = o; bits_t x, y;
    /* Fixed point that wraps, as on the chip: games "snap" vertices by adding a large number, and those go the slow way. */
    if ((in[0] & 0x7fffffffu) < 0x48800000u && (in[1] & 0x7fffffffu) < 0x48800000u) {
        x.f = v->x + STEP_16TH; y.f = v->y + STEP_16TH; *p++ = y.u << 16 | (x.u & 0xffffu);
    } else *p++ = ((u32)f2i(v->y * 16.0f) << 16) | ((u32)f2i(v->x * 16.0f) & 0xffffu);
    if (f & GS_V_COLOR) {
        const float *c = drv.s.delta0_on ? drv.s.delta0 : &v->r; bits_t r, g, b, a;
        a.f = v->a + STEP_ONE; r.f = c[0] + STEP_ONE; g.f = c[1] + STEP_ONE; b.f = c[2] + STEP_ONE;
        a.u ^= ONE_BITS; r.u ^= ONE_BITS; g.u ^= ONE_BITS; b.u ^= ONE_BITS;
        if ((a.u | r.u | g.u | b.u) & ~255u) { a.u = (u32)channel(v->a); r.u = (u32)channel(c[0]); g.u = (u32)channel(c[1]); b.u = (u32)channel(c[2]); }
        *p++ = a.u << 24 | r.u << 16 | g.u << 8 | b.u;
    }
    if (f & GS_V_OOW) {
        bits_t w; float z;
        w.u = (f & (GS_V_ST16 | GS_V_STF)) && (drv.s.hints & HINT_W_DIFF_TMU0) ? in[11] : in[8];
        *p++ = w.u;
        if (f & GS_V_ST16) {
            if ((int)w.u <= 0x358637BD) return 0;                      /* 1e-6. Positive floats sort like whole numbers */
            z = 16.0f / w.f;
            x.f = v->tmuvtx[0].sow * z + STEP_ONE; y.f = v->tmuvtx[0].tow * z + STEP_ONE;
            if (x.u - (ONE_BITS - 32700u) > 65400u || y.u - (ONE_BITS - 32700u) > 65400u) return 0;
            if (f & GS_V_OOZ) *p++ = in[6];
            if (f & NEED_FOGW) *p++ = in[8];
            *p++ = y.u << 16 | (x.u & 0xffffu);
            if (f & NEED_ST1) {
                if (drv.s.hints & HINT_W_DIFF_TMU1) { if ((int)in[14] <= 0x358637BD) return 0; z = 16.0f / v->tmuvtx[1].oow; }
                x.f = v->tmuvtx[1].sow * z + STEP_ONE; y.f = v->tmuvtx[1].tow * z + STEP_ONE;
                if (x.u - (ONE_BITS - 32700u) > 65400u || y.u - (ONE_BITS - 32700u) > 65400u) return 0;
                *p++ = y.u << 16 | (x.u & 0xffffu);
            }
            return (int)(p - o);
        }
    }
    if (f & GS_V_OOZ) *p++ = in[6];
    if (f & NEED_FOGW) *p++ = in[8];
    if (f & GS_V_STF) { *p++ = in[9]; *p++ = in[10]; if (f & NEED_ST1) { *p++ = in[12]; *p++ = in[13]; } }
    return (int)(p - o);
}

static u32 enc[2 * MAX_VERT];
/* Encodes the ends of a line, or a point. Returns the flags used, or 0 if it is off the screen. */
static u32 encode_all(const GrVertex *const *v, int nv, int *size, u32 f) {
    u32 *p = enc, lo = drv.s.reg[GS_R_CLIPMIN], hi = drv.s.reg[GS_R_CLIPMAX];
    int i, n = 0, x0 = 32767, y0 = 32767, x1 = -32768, y1 = -32768;
    for (i = 0; i < nv; i++) {
        n = encode(p, v[i], f);
        if (!n) { f = (f & ~GS_V_ST16) | GS_V_STF; i = -1; p = enc; x0 = y0 = 32767; x1 = y1 = -32768; continue; }
        { int x = lo16(p[0]), y = hi16(p[0]);
          if (x < x0) x0 = x;
          if (x > x1) x1 = x;
          if (y < y0) y0 = y;
          if (y > y1) y1 = y; }
        p += n;
    }
    *size = n;
    if (x1 < lo16(lo) * 16 || y1 < hi16(lo) * 16 || x0 >= lo16(hi) * 16 || y0 >= hi16(hi) * 16) return 0;
    return f | 0x10000u;             /* never 0 */
}

static void simple(const GrVertex *a, const GrVertex *b, u32 shape) {
    const GrVertex *v[2]; u32 f; int n, k = b ? 2 : 1;
    if (!drv.open) return;
    state_flush();
    v[0] = a; v[1] = b;
    if (!(f = encode_all(v, k, &n, drv.need & ~NEED_FOGW))) return;     /* lines and points: TRIS has no room for it */
    f = (f & KEEP) | shape;
    if (hdr && !packed_at && oflags == f && room(k)) append(enc, k);
    else copy(prim_open(f, n, k), enc, k * n);
}

#ifdef __WATCOMC__
#pragma code_seg()
#endif
void GAPI grDrawTriangle(const GrVertex *a, const GrVertex *b, const GrVertex *c) { triangle(a, b, c); }
void GAPI grDrawPolygon(int n, const int *l, const GrVertex *v) { poly_index(n, l, v); }
void GAPI grDrawPolygonVertexList(int n, const GrVertex *v) { poly_list(n, v); }
void GAPI grDrawPlanarPolygon(int n, const int *l, const GrVertex *v) { poly_index(n, l, v); }
void GAPI grDrawPlanarPolygonVertexList(int n, const GrVertex *v) { poly_list(n, v); }
void GAPI grDrawLine(const GrVertex *a, const GrVertex *b) { simple(a, b, GS_P_LINES); }
void GAPI grDrawPoint(const GrVertex *a) { simple(a, NULL, GS_P_POINTS); }
/* Edges are not smoothed: the shapes are drawn as they are. */
void GAPI grAADrawTriangle(const GrVertex *a, const GrVertex *b, const GrVertex *c, FxBool ab, FxBool bc, FxBool ca) { (void)ab; (void)bc; (void)ca; triangle(a, b, c); }
void GAPI grAADrawPolygon(int n, const int *l, const GrVertex *v) { poly_index(n, l, v); }
void GAPI grAADrawPolygonVertexList(int n, const GrVertex *v) { poly_list(n, v); }
void GAPI grAADrawLine(const GrVertex *a, const GrVertex *b) { simple(a, b, GS_P_LINES); }
void GAPI grAADrawPoint(const GrVertex *a) { simple(a, NULL, GS_P_POINTS); }

/* ------------------------------------------------------------------ clipping to the window */
static float axis(const GrVertex *v, int y) { return y ? v->y : v->x; }
static int clip_edge(const GrVertex *in, int n, GrVertex *out, int y, float at, int keep_less) {
    int i, m = 0;
    const GrVertex *s = &in[n - 1];
    for (i = 0; i < n; i++) {
        const GrVertex *p = &in[i];
        int pin = keep_less ? axis(p, y) <= at : axis(p, y) >= at, sin = keep_less ? axis(s, y) <= at : axis(s, y) >= at;
        if (pin != sin) {                 /* every member is a float that varies linearly on screen */
            float d = (at - axis(s, y)) / (axis(p, y) - axis(s, y)); int k;
            const float *a = &s->x, *b = &p->x; float *o = &out[m++].x;
            for (k = 0; k < (int)(sizeof(GrVertex) / sizeof(float)); k++) o[k] = a[k] + d * (b[k] - a[k]);
            if (y) o[1] = at; else o[0] = at;
        }
        if (pin) out[m++] = *p;
        s = p;
    }
    return m;
}
#define CLIP_VERTS 100
static void clipped(int n, const GrVertex *v) {
    static GrVertex a[CLIP_VERTS + 8], b[CLIP_VERTS + 8];
    float x0 = (float)lo16(drv.s.reg[GS_R_CLIPMIN]), y0 = (float)hi16(drv.s.reg[GS_R_CLIPMIN]);
    float x1 = (float)lo16(drv.s.reg[GS_R_CLIPMAX]), y1 = (float)hi16(drv.s.reg[GS_R_CLIPMAX]);
    if (n < 3 || n > CLIP_VERTS) return;
    n = clip_edge(v, n, a, 0, x1, 1); if (!n) return;
    n = clip_edge(a, n, b, 1, y1, 1); if (!n) return;
    n = clip_edge(b, n, a, 0, x0, 0); if (!n) return;
    n = clip_edge(a, n, b, 1, y0, 0);
    poly_list(n, b);
}
void GAPI guDrawTriangleWithClip(const GrVertex *a, const GrVertex *b, const GrVertex *c) { GrVertex v[3]; v[0] = *a; v[1] = *b; v[2] = *c; clipped(3, v); }
void GAPI guAADrawTriangleWithClip(const GrVertex *a, const GrVertex *b, const GrVertex *c) { GrVertex v[3]; v[0] = *a; v[1] = *b; v[2] = *c; clipped(3, v); }
void GAPI guDrawPolygonVertexListWithClip(int n, const GrVertex *v) { clipped(n, v); }

/* ------------------------------------------------------------------ state calls */
static u32 combine(int fn, int fac, int loc, int oth, int inv) { return (u32)(fn & 0xff) | (u32)(fac & 15) << 8 | (u32)(loc & 3) << 12 | (u32)(oth & 3) << 16 | (u32)!!inv << 20; }
void GAPI grColorCombine(int fn, int fac, int loc, int oth, FxBool inv) { set_reg(GS_R_COLORCOMBINE, combine(fn, fac, loc, oth, inv)); }
void GAPI grAlphaCombine(int fn, int fac, int loc, int oth, FxBool inv) { set_reg(GS_R_ALPHACOMBINE, combine(fn, fac, loc, oth, inv)); }
void GAPI grTexCombine(int tmu, int fn, int fac, int afn, int afac, FxBool inv, FxBool ainv) {
    if (tmu == 0 || (tmu == 1 && settings.tmus > 1)) set_reg(tmu ? GS_R_TEXCOMBINE1 : GS_R_TEXCOMBINE, (u32)(fn & 0xff) | (u32)(fac & 15) << 8 | (u32)!!inv << 12 | (u32)(afn & 0xff) << 16 | (u32)(afac & 15) << 24 | (u32)!!ainv << 28);
}
void GAPI grConstantColorValue(u32 c) { set_reg(GS_R_CONSTCOLOR, to_argb(c)); }
void GAPI grConstantColorValue4(float a, float r, float g, float b) { (void)a; drv.s.delta0[0] = r; drv.s.delta0[1] = g; drv.s.delta0[2] = b; new_serial(); }
void GAPI _grColorCombineDelta0Mode(FxBool on) { drv.s.delta0_on = on; new_serial(); }
void GAPI grAlphaControlsITRGBLighting(FxBool on) { (void)on; }         /* not supported by the renderer */
void GAPI grAlphaBlendFunction(int rs, int rd, int as, int ad) { set_reg(GS_R_BLEND, (u32)(rs & 15) | (u32)(rd & 15) << 4 | (u32)(as & 15) << 8 | (u32)(ad & 15) << 12); }
void GAPI grAlphaTestFunction(int fn) { field(GS_R_ALPHATEST, 0, 7, (u32)fn); }
void GAPI grAlphaTestReferenceValue(u8 v) { field(GS_R_ALPHATEST, 8, 255, v); }
void GAPI grDepthBufferMode(int m) { field(GS_R_DEPTH, 0, 15, (u32)m); }
void GAPI grDepthBufferFunction(int fn) { field(GS_R_DEPTH, 4, 7, (u32)fn); }
void GAPI grDepthMask(FxBool on) { field(GS_R_DEPTH, 8, 1, (u32)!!on); }
void GAPI grDepthBiasLevel(s16 v) { field(GS_R_DEPTH, 16, 0xffff, (u32)(u16)v); }
void GAPI grColorMask(FxBool rgb, FxBool a) { field(GS_R_MISC, 4, 3, (u32)!!rgb | (u32)!!a << 1); }
void GAPI grCullMode(int m) { field(GS_R_MISC, 0, 3, (u32)m); }
void GAPI grSstOrigin(int o) { field(GS_R_MISC, 6, 1, (u32)(o == 1)); }
void GAPI grChromakeyMode(int m) { field(GS_R_CHROMA, 24, 1, (u32)(m == 1)); }
void GAPI grChromakeyValue(u32 c) { field(GS_R_CHROMA, 0, 0xffffff, to_argb(c)); }
void GAPI grFogMode(int m) { set_reg(GS_R_FOGMODE, (u32)m & 0x3ff); }
void GAPI grFogColorValue(u32 c) { set_reg(GS_R_FOGCOLOR, to_argb(c) & 0xffffff); }
void GAPI grDitherMode(int m) { (void)m; }
/* ------------------------------------------------------------------ shapes the Pi remembers (shape_api.h) */
static u32 shape_next, view_sent[GS_M_MATRIX];
static void SHAPE_CALL shape_keep(u32 nr, const u32 *corners, int n) {
    u32 *p;
    if (!drv.open) return;
    prim_close(); p = cmd_begin(GS_SHAPE, 0, 1 + 2 * (u32)n); p[0] = nr; copy(p + 1, corners, 2 * n);
}
static void SHAPE_CALL shape_model(const float *values) {
    const u32 *v = (const u32 *)values; int i, from = GS_M_MATRIX;
    if (!drv.open) return;
    for (i = 0; i < GS_M_MATRIX; i++) if (v[i] != view_sent[i] || !view_known) from = 0;
    if (!from) { for (i = 0; i < GS_M_MATRIX; i++) view_sent[i] = v[i]; view_known = 1; }
    prim_close(); copy(cmd_begin(GS_MODEL, from, (u32)(GS_M_VALUES - from)), v + from, GS_M_VALUES - from);
}
static int SHAPE_CALL shape_draw(u32 nr, const shape_corner_t *c, int n) {
    u32 f; u8 *p;
    if (!drv.open) return 1;
    if (drv.dirty) state_flush();
    if ((drv.need & KEEP) != (GS_V_COLOR | GS_V_ST16 | GS_V_OOW) || drv.s.delta0_on) return 0;
    drv.tris_in += (u32)n - 2; drv.tris_out += (u32)n - 2;
    f = SHAPES | (c ? 0 : GS_SHAPES_SAME) | (drv.s.reg[GS_R_MISC] & 3);
    if (!hdr || oflags != f || nr != shape_next || packed_at >= full) {
        prim_close(); hdr = cmd_begin(GS_SHAPES, 0, 1) - 1; hdr[1] = nr; packed_at = (u8 *)(hdr + 2); full = (u8 *)(hdr + 200); oflags = f;
    }
    hdr[1] += 0x10000; shape_next = nr + 1;
    if (!c) return 1;
    for (p = packed_at; n--; c++, p++) { bits_t v; v.f = c->light * 255.0f + STEP_ONE; v.u -= ONE_BITS; *p = (u8)(v.u <= 255 ? v.u : (int)v.u < 0 ? 0 : 255); }
    packed_at = p; return 1;
}
static void SHAPE_CALL shape_lights(u32 table, const float *values) {
    u32 *p;
    if (!drv.open) return;
    prim_close(); p = cmd_begin(GS_LIGHTS, 0, 1 + GS_NORMALS); p[0] = table; copy(p + 1, (const u32 *)values, GS_NORMALS);
}
static int SHAPE_CALL shape_lit(u32 first, int count, int table, u32 light) {
    u32 *p, f = drv.s.reg[GS_R_MISC] & 3;
    if (!drv.open) return 1;
    if (drv.dirty) { state_flush(); f = drv.s.reg[GS_R_MISC] & 3; }
    if ((drv.need & KEEP) != (GS_V_COLOR | GS_V_ST16 | GS_V_OOW) || drv.s.delta0_on) return 0;
    prim_close(); p = cmd_begin(GS_SHAPES, (table < 0 ? GS_SHAPES_SAME : GS_SHAPES_LIT) | f, table < 0 ? 1 : 3); p[0] = first | (u32)count << 16;
    if (table >= 0) { p[1] = (u32)table; p[2] = light; }
    return 1;
}
static void SHAPE_CALL wall_keep(u32 nr, const float *corners, int floats) {
    u32 *p;
    if (!drv.open) return;
    prim_close(); p = cmd_begin(GS_WALL, 0, 1 + (u32)floats); p[0] = nr; copy(p + 1, (const u32 *)corners, floats);
}
static int SHAPE_CALL wall_draw(u32 nr, int two, int n) {
    u32 f;
    if (!drv.open) return 1;
    if (drv.dirty) state_flush();
    if ((drv.need & KEEP) != (GS_V_ST16 | GS_V_OOW | (two ? NEED_ST1 : 0))) return 0;
    drv.tris_in += (u32)n - 2; drv.tris_out += (u32)n - 2;
    f = WALLS | (drv.s.reg[GS_R_MISC] & 3);
    if (!hdr || oflags != f || packed_at >= full) { prim_close(); hdr = cmd_begin(GS_WALLS, 0, 0) - 1; packed_at = (u8 *)(hdr + 1); full = (u8 *)(hdr + 200); oflags = f; }
    *(u16 *)packed_at = (u16)nr; packed_at += 2; return 1;
}
static int SHAPE_CALL wall_wave(u32 nr, u32 kind, const u32 *how, int n) {
    u32 f; int i, most = kind == GS_WALLS_SKY ? 4 : 1, same = 1;
    if (!drv.open) return 1;
    if (drv.dirty) state_flush();
    if ((drv.need & KEEP) != (GS_V_ST16 | GS_V_OOW | (kind == GS_WALLS_WAVE ? NEED_ST1 : 0))) return 0;
    drv.tris_in += (u32)n - 2; drv.tris_out += (u32)n - 2;
    f = WALLS | kind | (drv.s.reg[GS_R_MISC] & 3);
    if (hdr && oflags == f) for (i = 0; i < most; i++) if (hdr[1 + i] != how[i]) same = 0;
    if (!hdr || oflags != f || !same || packed_at >= full) { prim_close(); hdr = cmd_begin(GS_WALLS, 0, (u32)most) - 1; for (i = 0; i < most; i++) hdr[1 + i] = how[i]; packed_at = (u8 *)(hdr + 1 + most); full = (u8 *)(hdr + 200); oflags = f; }
    *(u16 *)packed_at = (u16)nr; packed_at += 2; return 1;
}
static int SHAPE_CALL wall_flow(u32 nr, const u32 *st, int n) {
    u32 f, *p;
    if (!drv.open) return 1;
    if (drv.dirty) state_flush();
    if ((drv.need & KEEP) != (GS_V_ST16 | GS_V_OOW)) return 0;
    drv.tris_in += (u32)n - 2; drv.tris_out += (u32)n - 2;
    f = FLOWS | (drv.s.reg[GS_R_MISC] & 3);
    if (!hdr || oflags != f || packed_at >= full) { prim_close(); hdr = cmd_begin(GS_FLOWS, 0, 0) - 1; packed_at = (u8 *)(hdr + 1); full = (u8 *)(hdr + 200); oflags = f; }
    p = (u32 *)packed_at; *p++ = nr; while (n--) *p++ = *st++; packed_at = (u8 *)p; return 1;
}
static int SHAPE_CALL spark_draw(const u32 *list, int dwords, int flags) {
    if (!drv.open) return 1;
    if (drv.dirty) state_flush();
    if ((drv.need & KEEP) != (GS_V_COLOR | GS_V_ST16 | GS_V_OOW) || drv.s.delta0_on) return 0;
    drv.tris_in += (u32)(dwords - 3) >> 1; drv.tris_out += (u32)(dwords - 3) >> 1;
    prim_close(); copy(cmd_begin(GS_SPARKS, flags, (u32)dwords), list, dwords); return 1;
}
/* mesh_api_t. As triangle(), from where corner() has done its work. */
static u32 mesh_off;                                            /* what of a corner this command does not use: 1 = colour, 2 = second s, t. 4 = a wall: few others have its corners, so where[] will do for those */
#define LATE 64                                                 /* the last corners, found by their numbers. A model's seam has two in one place, with another s, t */
static mesh_corner_t late[LATE];
#define MESH_PLACE(v) (((v)->x ^ (v)->y * 32 ^ (v)->x >> 7 ^ (v)->s ^ (v)->t * 8) & (LATE - 1))
static int SHAPE_CALL mesh_start(void) {
    u32 f;
    if (!drv.open) return 0;
    if (drv.dirty) state_flush();
    f = drv.need & KEEP; mesh_off = (f & GS_V_COLOR ? 0 : 1) | (f & NEED_ST1 ? 0 : 2);
    return (f & ~(u32)(GS_V_COLOR | NEED_ST1)) == (GS_V_ST16 | GS_V_OOW) && !own_w && !(f & GS_V_COLOR && drv.s.delta0_on);
}
static int mesh_find(mesh_corner_t *m) {                        /* its number in the open command, or -1 */
    const mesh_corner_t *e;
    if ((m->tag ^ serial) < 0x10000u) return (int)(m->tag & 255);
    if (mesh_off) { if (mesh_off & 1) m->c = 0; if (mesh_off & 2) m->s1 = m->t1 = 0; if (mesh_off & 4) {
            const corner_t *o; int k = where[PLACE(m)];
            if (k < oldest || k >= nseen || (o = &seen[k + 1 - oldest], (o->x ^ m->x) | (o->y ^ m->y) | (o->s ^ m->s) | (o->t ^ m->t)) || ((o->w ^ m->w) | (o->c ^ m->c) | (u32)(o->s1 ^ m->s1) | (u32)(o->t1 ^ m->t1))) return -1;
            m->tag = serial | (u32)k; return k;
        }
    }
    e = &late[MESH_PLACE(m)];
    if ((e->tag ^ serial) >= 0x10000u || ((e->x ^ m->x) | (e->y ^ m->y) | (e->s ^ m->s) | (e->t ^ m->t)) || ((e->w ^ m->w) | (e->c ^ m->c) | (u32)(e->s1 ^ m->s1) | (u32)(e->t1 ^ m->t1))) return -1;
    m->tag = e->tag; return (int)(e->tag & 255);
}
static int mesh_put(mesh_corner_t *m, int k, u32 join) {
    if (k < 0) {
        corner_t *o = top + 1; mesh_corner_t *e; int a, b; u32 c;
        TOUCH(o);
        if (mesh_off & 4) {
            a = m->x; b = m->y; o->x = a; o->y = b; c = m->w; a = m->s; o->w = c; o->s = a; b = m->t; c = m->c; o->t = b; o->c = c; a = m->s1; b = m->t1; o->s1 = a; o->t1 = b;
            put_new(join); k = nseen - 1; m->tag = serial | (u32)k; return k;
        }
        e = &late[MESH_PLACE(m)]; TOUCH(e);
        a = m->x; b = m->y; o->x = a; e->x = a; o->y = b; e->y = b; c = m->w; a = m->s; o->w = c; e->w = c; o->s = a; e->s = a;
        b = m->t; c = m->c; o->t = b; e->t = b; o->c = c; e->c = c; a = m->s1; b = m->t1; o->s1 = a; e->s1 = a; o->t1 = b; e->t1 = b;
        put_new(join); k = nseen - 1; m->tag = e->tag = serial | (u32)k; return k;
    }
    return put(k, join);
}
static int mesh_join(int pq, mesh_corner_t *m, int k) {
    if (pq == 1) k = mesh_put(m, k, 1);
    else if (pq == 3) { k = mesh_put(m, k, 2); last0 = last1; last1 = last2; }
    else { k = mesh_put(m, k, 3); last1 = last0; last0 = last2; }
    return last2 = k;
}
static void mesh_draw(mesh_corner_t *a, mesh_corner_t *b, mesh_corner_t *c) {
    u32 f = drv.need & KEEP; int i, j, k, p, q, r;
    PACKED_ROOM(f)
    drv.tris_out++;
    i = mesh_find(a); j = mesh_find(b); k = mesh_find(c); p = SPOT(i); q = SPOT(j);
    if (p + q > 0 && p != q) { mesh_join(p + q, c, k); return; }
    r = SPOT(k);
    if (q + r > 0 && q != r) mesh_join(q + r, a, i);
    else if (r + p > 0 && r != p) mesh_join(r + p, b, j);
    else { last0 = mesh_put(a, i, 0); last1 = mesh_put(b, j, 0); last2 = mesh_put(c, k, 0); }
}
#define IAREA(a, b, c) (((b)->x - (a)->x) * ((c)->y - (a)->y) - ((b)->y - (a)->y) * ((c)->x - (a)->x))
#define ICULLED(area) (cull == 1 ? (area) <= 0 : cull == 2 ? (area) >= 0 : !(area))
/* As unseen(). area: 256ths of a pixel */
#define TINY(area) ((area) < 4096 && (area) > -4096)
static int mesh_unseen(const mesh_corner_t *a, const mesh_corner_t *b, const mesh_corner_t *c) {
    u32 i = (u32)a->x - 8, j = (u32)b->x - 8, k = (u32)c->x - 8;
    if (FINER(settings.look)) return 0;
    if (GAP(i, j, k)) return 1;
    i = (u32)a->y - 8; j = (u32)b->y - 8; k = (u32)c->y - 8;
    return GAP(i, j, k);
}
static void SHAPE_CALL mesh_tri(mesh_corner_t *a, mesh_corner_t *b, mesh_corner_t *c) {
    int cull = (int)(drv.s.reg[GS_R_MISC] & 3), area = IAREA(a, b, c);
    drv.tris_in++; if (!ICULLED(area) && !(TINY(area) && mesh_unseen(a, b, c))) mesh_draw(a, b, c);
}
static void SHAPE_CALL mesh_strip(mesh_corner_t *c, int n) {
    int cull = (int)(drv.s.reg[GS_R_MISC] & 3), i, area;
    drv.tris_in += (u32)n - 2;
    for (i = 0; i + 2 < n; i++, c++) { area = IAREA(c, c + 1, c + 2); if (i & 1) area = -area; if (!ICULLED(area) && !(TINY(area) && mesh_unseen(c, c + 1, c + 2))) mesh_draw(c, c + 1, c + 2); }
}
static void SHAPE_CALL mesh_fan(mesh_corner_t *c, int n, int flat) {
    int cull = (int)(drv.s.reg[GS_R_MISC] & 3), i, area = 0;
    drv.tris_in += (u32)n - 2;
    if (flat) { for (i = 1; i + 1 < n && area < 65536 && area > -65536; i++) area += IAREA(c, c + i, c + i + 1); if (ICULLED(area)) return; if (flat == 1) mesh_off |= 4; }       /* as polygon() */
    for (i = 1; i + 1 < n; i++) {
        if (!flat) { area = IAREA(c, c + i, c + i + 1); if (ICULLED(area)) continue; }
        if (TINY(area) && mesh_unseen(c, c + i, c + i + 1)) continue;
        mesh_draw(c, c + i, c + i + 1);
    }
    mesh_off &= 3;
}
static void walls_ask(wall_api_t *a) { if (settings.shapes) { a->flow = wall_flow; a->wave = wall_wave; a->keep = wall_keep; a->model = shape_model; a->draw = wall_draw; } }
static void shapes_ask(shape_api_t *a) { if (settings.shapes) { a->keep = shape_keep; a->model = shape_model; a->draw = shape_draw; a->lights = shape_lights; a->lit = shape_lit; } }

void GAPI grHints(u32 type, u32 mask) {
    if (type == HINT_SHAPES) { shapes_ask((shape_api_t *)(size_t)mask); return; }  /* our opengl32.dll */
    if (type == HINT_WALLS) { walls_ask((wall_api_t *)(size_t)mask); return; }
    if (type == HINT_SPARKS) { if (settings.shapes) ((spark_api_t *)(size_t)mask)->draw = spark_draw; return; }
    if (type == HINT_TEXELS) { tex_api_t *a = (tex_api_t *)(size_t)mask; a->part = tex_part; a->set = tex_set; a->get = tex_get; return; }
    if (type == HINT_MESH) { mesh_api_t *a = (mesh_api_t *)(size_t)mask; a->start = mesh_start; a->tri = mesh_tri; a->strip = mesh_strip; a->fan = mesh_fan; return; }
    if (type == HINT_NOTE) { hw_log((const char *)(size_t)mask); return; }        /* our opengl32.dll */
    if (type == HINT_COPY) { lfb_copy((const u32 *)(size_t)mask); return; }       /* our ddraw.dll */
    if (type == 0 && drv.s.hints != (int)mask) { drv.s.hints = (int)mask; drv.dirty |= 1u << GS_R_TEXCOMBINE; } }
void GAPI grClipWindow(u32 x0, u32 y0, u32 x1, u32 y1) {
    if (x1 > (u32)drv.w) x1 = (u32)drv.w;
    if (y1 > (u32)drv.h) y1 = (u32)drv.h;
    if (x0 > x1) x0 = x1;
    if (y0 > y1) y0 = y1;
    set_reg(GS_R_CLIPMIN, x0 | y0 << 16); set_reg(GS_R_CLIPMAX, x1 | y1 << 16);
}
void GAPI grFogTable(const u8 *t) {
    static u32 last[16];
    u32 v[16]; int i, diff = !fog_sent;
    for (i = 0; i < 16; i++) { v[i] = t[i * 4] | (u32)t[i * 4 + 1] << 8 | (u32)t[i * 4 + 2] << 16 | (u32)t[i * 4 + 3] << 24; if (v[i] != last[i]) diff = 1; }
    if (!drv.open || !diff) return;
    prim_close();
    copy(cmd_begin(GS_FOGTABLE, 0, 16), v, 16); copy(last, v, 16);
    fog_sent = 1;
}
void GAPI grDisableAllEffects(void) {
    grAlphaBlendFunction(4, 0, 4, 0); grAlphaTestFunction(CMP_ALWAYS); grChromakeyMode(0);
    grDepthBiasLevel(0); grDepthBufferMode(DEPTH_OFF); grFogMode(0);
}
void GAPI grBufferClear(u32 color, u8 alpha, u16 depth) {
    u32 *p;
    if (!drv.open) return;
    state_flush(); prim_close();
    p = cmd_begin(GS_CLEAR, 0, 2);
    p[0] = (to_argb(color) & 0xffffff) | (u32)alpha << 24; p[1] = depth;
}
void GAPI grGammaCorrectionValue(float v) { if (drv.open) { prim_close(); *cmd_begin(GS_GAMMA, 0, 1) = float_bits(settings.gamma > 0 ? settings.gamma : v); } }
void GAPI grGlideGetState(GrState *s) { *(state_t *)s = drv.s; }
void GAPI grGlideSetState(const GrState *s) { drv.s = *(const state_t *)s; state_changed(); }
void GAPI grResetTriStats(void) { drv.tris_in = drv.tris_out = 0; }
void GAPI grTriStats(u32 *in, u32 *out) { *in = drv.tris_in; *out = drv.tris_out; }

/* The usual ready-made combinations. */
void GAPI guAlphaSource(int mode) {
    static const u8 t[4][4] = { { FN_LOCAL, 0, CONSTANT, OTHER_CONSTANT }, { FN_LOCAL, 0, ITERATED, OTHER_CONSTANT },
        { FN_SCALE, FAC_ONE, CONSTANT, OTHER_TEXTURE }, { FN_SCALE, FAC_LOCAL, ITERATED, OTHER_TEXTURE } };
    if (mode >= 0 && mode < 4) grAlphaCombine(t[mode][0], t[mode][1], t[mode][2], t[mode][3], 0);
}
void GAPI guColorCombineFunction(int fn) {
    /* function, factor, local, other, invert, use the colour of grConstantColorValue4 */
    static const u8 t[17][6] = {
        { FN_ZERO, 0, CONSTANT, OTHER_CONSTANT, 0, 0 }, { FN_LOCAL, 0, CONSTANT, OTHER_CONSTANT, 0, 0 },
        { FN_LOCAL, 0, ITERATED, OTHER_CONSTANT, 0, 0 }, { FN_LOCAL, 0, ITERATED, OTHER_CONSTANT, 0, 1 },
        { FN_SCALE, FAC_ONE, CONSTANT, OTHER_TEXTURE, 0, 0 }, { FN_SCALE, FAC_LOCAL, CONSTANT, OTHER_TEXTURE, 0, 0 },
        { FN_SCALE, FAC_LOCAL, ITERATED, OTHER_TEXTURE, 0, 0 }, { FN_SCALE, FAC_LOCAL, ITERATED, OTHER_TEXTURE, 0, 1 },
        { FN_SCALE_ADD_A, FAC_LOCAL, ITERATED, OTHER_TEXTURE, 0, 0 }, { FN_SCALE, FAC_LOCAL_A, CONSTANT, OTHER_TEXTURE, 0, 0 },
        { FN_SCALE_ADD, FAC_LOCAL_A, ITERATED, OTHER_TEXTURE, 0, 0 }, { FN_SCALE_ADD, FAC_ONE, ITERATED, OTHER_TEXTURE, 0, 0 },
        { FN_SCALE_SUB, FAC_ONE, ITERATED, OTHER_TEXTURE, 0, 0 }, { FN_BLEND, FAC_TEX_A, CONSTANT, OTHER_ITERATED, 0, 0 },
        { FN_SCALE_ADD, FAC_LOCAL_A, ITERATED, OTHER_TEXTURE, 0, 0 }, { FN_SCALE_ADD_A, FAC_LOCAL, ITERATED, OTHER_TEXTURE, 0, 0 },
        { FN_ZERO, 0, CONSTANT, OTHER_CONSTANT, 1, 0 } };
    if (fn < 0 || fn > 16) return;
    drv.s.delta0_on = t[fn][5]; new_serial();
    grColorCombine(t[fn][0], t[fn][1], t[fn][2], t[fn][3], t[fn][4]);
}
