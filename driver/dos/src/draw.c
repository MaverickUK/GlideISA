/* State and geometry. ISA is the bottleneck, so this file spends processor time to save bytes:
 * only registers that really changed are sent, hidden and off-screen triangles are dropped here,
 * vertices carry only what the current state uses, and packing sends what is new about each. */
#include "drv.h"

void stage_trim(u32 *end);
drv_t drv;
static u32 on_pi[GS_REGS];
static int all_dirty, fog_sent;
static u32 float_bits(float f) { bits_t x; x.f = f; return x.u; }
static int cx0, cy0, cx1, cy1;          /* the clip window in 1/16 pixels */
static u32 serial = 1;                  /* see memo */
static int wide;                        /* vertices need the fields of texture unit 1, or a second 1/w */


/* ------------------------------------------------------------------ state */
void set_reg(int r, u32 v) { if (drv.s.reg[r] != v) { drv.s.reg[r] = v; drv.dirty |= 1u << r; } }
void sent_all(void) { fog_sent = 0; all_dirty = 1; drv.dirty = ~0u; }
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
            wide = (drv.need & (NEED_ST1 | NEED_FOGW)) || (drv.s.hints & (HINT_W_DIFF_TMU0 | HINT_W_DIFF_TMU1));
            serial++;
        }
        drv.dirty = 0; all_dirty = 0;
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

/* ------------------------------------------------------------------ primitives */
/* The command at the end of the stage stays open so that more vertices can join it. Lines and points are sent as they are;
 * triangles are packed, as described in glide_stream.h, which takes about half the bytes.
 *
 * This runs for every corner of every triangle, in the time the game needs for itself. So: whole numbers where possible, no copying,
 * nothing worked out twice, and count the instructions after any change (tests/count.py). */
typedef struct { int x, y; u32 c, w, z, fw; int s, t, s1, t1; u32 spare[6]; } corner_t;      /* what is sent of a vertex. 0 what is not in use */
static u32 *hdr;                    /* NULL = none open */
static u8 *bp, *full;               /* where the next packed byte goes, and where to start another command. NULL = not packed */
static u32 oflags; static int osize, ocount;
static corner_t seen[GS_K_MAX + 10];                           /* the new corners of this command: number k is seen[k + 1]. seen[0] stays zero */
static corner_t *top = seen, *fresh; static int nseen;         /* seen[nseen], and where the next one is worked out */
static int last0, last1, last2;                                /* its last triangle, as such numbers. -1 = none yet */
static u8 where[1024];                                         /* a guess at a corner's number, checked before use */
#define KEEP (0xffu | NEED_ST1 | NEED_FOGW)
#define TWO_CONTROL (GS_V_COLOR | GS_V_OOZ | NEED_ST1 | NEED_FOGW)

#ifdef __WATCOMC__
#define STORE(p, v) (*(u32 *)(p) = (v))
#define FAST __watcall              /* arguments in registers */
#else
#define FAST
static void STORE(u8 *p, u32 v) { p[0] = (u8)v; p[1] = (u8)(v >> 8); p[2] = (u8)(v >> 16); p[3] = (u8)(v >> 24); }
#endif
static u32 *packed_end(void) { return hdr + 1 + ((bp - (u8 *)(hdr + 1)) + 3) / 4; }

void prim_close(void) {
    if (!hdr) return;
    if (bp == (u8 *)(hdr + 1)) stage_trim(hdr);             /* everything was off the screen */
    else if (bp) {
        STORE(bp, 0);
        hdr[0] = (u32)GS_HDR(GS_PACKED, (oflags & 0x1f) | (oflags & NEED_ST1 ? GS_K_TWO : 0) | (oflags & NEED_FOGW ? GS_K_FOGW : 0), packed_end() - (hdr + 1));
        stage_trim(packed_end());
    } else hdr[0] = (u32)GS_HDR(oflags & NEED_ST1 ? GS_TRIS2 : GS_TRIS, oflags & 0xff, ocount * osize);
    hdr = NULL; bp = full = NULL;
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
static void packed_open(u32 flags) {
    prim_close();
    hdr = cmd_begin(GS_PACKED, 0, 0) - 1; bp = (u8 *)(hdr + 1); full = (u8 *)(hdr + 370); oflags = flags;
    nseen = 0; top = seen; last0 = last1 = last2 = -1; serial++;
}
/* Room for a shape of 8 corners in an open command with these flags. */
#define PACKED_ROOM(f) if (bp >= full || oflags != (f) || nseen > GS_K_MAX - 8) packed_open(f);

/* A corner as sent. 0: s or t does not fit 12.4. */
static int FAST work_out(corner_t *o, const GrVertex *v, u32 f) {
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
        o->w = a.u;
    }
    o->z = f & GS_V_OOZ ? in[6] : 0;
    if (f & GS_V_ST16) {
        if ((int)a.u <= 0x358637BD) return 0;                          /* 1e-6. Positive floats sort like whole numbers */
        z = 16.0f / a.f;
        a.f = v->tmuvtx[0].sow * z + STEP_ONE; b.f = v->tmuvtx[0].tow * z + STEP_ONE;
        i = (int)(a.u - ONE_BITS); k = (int)(b.u - ONE_BITS);
        o->s = i; o->t = k;
        if ((u32)(i + 32700) > 65400u || (u32)(k + 32700) > 65400u) return 0;
        if (f & NEED_ST1) {
            if (drv.s.hints & HINT_W_DIFF_TMU1) { if ((int)in[14] <= 0x358637BD) return 0; z = 16.0f / v->tmuvtx[1].oow; }
            a.f = v->tmuvtx[1].sow * z + STEP_ONE; b.f = v->tmuvtx[1].tow * z + STEP_ONE;
            i = (int)(a.u - ONE_BITS); k = (int)(b.u - ONE_BITS);
            o->s1 = i; o->t1 = k;
            if ((u32)(i + 32700) > 65400u || (u32)(k + 32700) > 65400u) return 0;
        } else o->s1 = o->t1 = 0;
    } else {
        o->s = o->t = o->s1 = o->t1 = 0;
        if (f & GS_V_STF) { o->s = (int)in[9]; o->t = (int)in[10]; if (f & NEED_ST1) { o->s1 = (int)in[12]; o->t1 = (int)in[13]; } }
    }
    o->fw = f & NEED_FOGW ? in[8] : 0;
    return 1;
}

#define PLACE(v) (((v)->x ^ (v)->y * 32 ^ (v)->x >> 7) & 1023)
#define PAIR(code, dx, dy, a, b) { \
    int x_ = (dx), y_ = (dy); \
    if ((u32)(x_ + 2048) < 4096u && (u32)(y_ + 2048) < 4096u) { \
        if ((u32)(x_ + 128) < 256u && (u32)(y_ + 128) < 256u) { x_ &= 255; STORE(p, (u32)x_ | (u32)y_ << 8); p += 2; code = 1; } \
        else { x_ &= 4095; STORE(p, (u32)x_ | (u32)y_ << 12); p += 3; code = 2; } \
    } else { STORE(p, ((u32)(a) & 0xffffu) | (u32)(b) << 16); p += 4; code = 3; } }
#define LONG(code, v, old) { \
    u32 v_ = (v), d_ = v_ - (old); \
    if (!d_) code = 0; \
    else if (d_ + 0x800000u < 0x1000000u) { STORE(p, d_); if (d_ + 0x8000u < 0x10000u) { p += 2; code = 1; } else { p += 3; code = 2; } } \
    else { STORE(p, v_); p += 4; code = 3; } }

/* Sends the corner that was worked out in top + 1. */
static void FAST put_new(u32 join) {
    const corner_t *o = top, *v = o + 1; u8 *ctl = bp, *p = ctl; u32 f = oflags, two = 0, c;
    top = (corner_t *)v; join <<= 6;
    where[PLACE(v)] = (u8)nseen++;
    p += f & TWO_CONTROL ? 2 : 1;
    PAIR(c, v->x - o->x, v->y - o->y, v->x, v->y) join |= c << 4;
    if (f & GS_V_COLOR && v->c != o->c) {
        c = v->c; STORE(p, c);
        if ((c ^ o->c) >> 24) { p += 4; two = 3; } else if (!((c ^ c >> 8) & 0xffff)) { p++; two = 1; } else { p += 3; two = 2; }
    }
    if (f & GS_V_OOW) { LONG(c, v->w, o->w) join |= c << 2; }
    if (f & GS_V_OOZ) { LONG(c, v->z, o->z) two |= c << 2; }
    if (f & NEED_FOGW) { LONG(c, v->fw, o->fw) two |= c << 6; }
    if (f & GS_V_ST16) {
        PAIR(c, v->s - o->s, v->t - o->t, v->s, v->t) join |= c;
        if (f & NEED_ST1) { PAIR(c, v->s1 - o->s1, v->t1 - o->t1, v->s1, v->t1) two |= c << 4; }
    } else if (f & GS_V_STF) {
        STORE(p, (u32)v->s); STORE(p + 4, (u32)v->t); p += 8;
        if (f & NEED_ST1) { STORE(p, (u32)v->s1); STORE(p + 4, (u32)v->t1); p += 8; }
    }
    ctl[0] = (u8)join;
    if (f & TWO_CONTROL) ctl[1] = (u8)two;
    bp = p;
}
/* Sends corner number k, or a new one. Returns its number. */
static int FAST put(int k, u32 join) {
    if (k < 0) { put_new(join); return nseen - 1; }
    bp[0] = (u8)(join << 6 | 1); bp[1] = (u8)(nseen - k); bp += 2; return k;
}
#define SPOT(k) ((k) < 0 ? -9 : (k) == last0 ? 0 : (k) == last1 ? 1 : (k) == last2 ? 2 : -9)

/* The triangle that corner k makes with corners p and q of the last one. */
static int FAST join_corner(int pq, int k) {
    if (pq == 1) k = put(k, 1);
    else if (pq == 3) { k = put(k, 2); last0 = last1; last1 = last2; }
    else { k = put(k, 3); last1 = last0; last0 = last2; }
    return last2 = k;
}

/* Neighbouring triangles share corners. What came of a corner lately is found again by its own numbers, which saves working it out:
 * its number in the open command, and on which sides it is outside the clip window. serial changes when that is no longer true. */
#define MEMO 32
typedef struct { u32 in[14]; u32 serial; u8 num, out, spare[2]; } memo_t;
static memo_t memo[MEMO], *asked[8];                            /* asked: where to remember a corner's number. NULL: it came from there */
static int outside;                                             /* the sides on which every corner so far is outside */

/* A corner's number, -1: it is new and in *fresh++, -2: s or t does not fit. */
static int FAST corner(const GrVertex *v, int nr) {
    const u32 *in = (const u32 *)v; int k, out; corner_t *o; const corner_t *e;
    memo_t *m = &memo[(in[0] >> 15 ^ in[1] >> 12 ^ in[1] >> 17) & (MEMO - 1)];
    if (m->serial == serial && m->in[0] == in[0] && m->in[1] == in[1] && m->in[9] == in[9] && m->in[10] == in[10]
        && !((m->in[8] ^ in[8]) | (m->in[3] ^ in[3]) | (m->in[4] ^ in[4]) | (m->in[5] ^ in[5]) | (m->in[6] ^ in[6]) | (m->in[7] ^ in[7]))
        && (!wide || !((m->in[11] ^ in[11]) | (m->in[12] ^ in[12]) | (m->in[13] ^ in[13]) | (m->in[2] ^ in[14])))) {
        outside &= m->out; asked[nr] = NULL; return m->num;
    }
    o = fresh;
    if (!work_out(o, v, oflags)) return -2;
    m->serial = 0; asked[nr] = m;
    m->in[0] = in[0]; m->in[1] = in[1]; m->in[3] = in[3]; m->in[4] = in[4]; m->in[5] = in[5]; m->in[6] = in[6]; m->in[7] = in[7]; m->in[8] = in[8]; m->in[9] = in[9]; m->in[10] = in[10];
    if (wide) { m->in[11] = in[11]; m->in[12] = in[12]; m->in[13] = in[13]; m->in[2] = in[14]; }
    out = 0;
    if (o->x < cx0) out = 1;
    if (o->x > cx1) out |= 2;
    if (o->y < cy0) out |= 4;
    if (o->y > cy1) out |= 8;
    m->out = (u8)out; outside &= out;
    k = where[PLACE(o)];
    if (k < nseen) {
        e = &seen[k + 1];
        if (e->x == o->x && e->y == o->y && e->s == o->s && e->t == o->t && e->w == o->w && e->c == o->c && e->z == o->z && e->fw == o->fw && e->s1 == o->s1 && e->t1 == o->t1) return k;
    }
    fresh = o + 1;
    return -1;
}
#define REMEMBER(nr, number) { memo_t *m_ = asked[nr]; if (m_) { m_->num = (u8)(number); m_->serial = serial; } }

/* A convex shape of up to 8 corners, as a fan, with these flags. 0: s or t does not fit. */
static int FAST shape(const GrVertex *const *v, int nv, u32 f) {
    int k[8], i, p, q, r;
    PACKED_ROOM(f)
    fresh = top + 1; outside = 15;
    for (i = 0; i < nv; i++) if ((k[i] = corner(v[i], i)) == -2) return 0;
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
    if (!shape(v, nv, f)) shape(v, nv, (f & ~GS_V_ST16) | GS_V_STF);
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

#define AREA2(a, b, c) (((b)->x - (a)->x) * ((c)->y - (a)->y) - ((b)->y - (a)->y) * ((c)->x - (a)->x))
/* Culled by the bits of the area: 0 and -0, or the sign. */
#define CULLED(area) (cull == 1 ? (int)(area).u <= 0 : cull == 2 ? (int)(area).u >= 0 || (area).u == 0x80000000u : !((area).u << 1))

/* Same as shape(), for the most frequent one. */
static void triangle(const GrVertex *a, const GrVertex *b, const GrVertex *c) {
    int i, j, k, p, q, cull = (int)(drv.s.reg[GS_R_MISC] & 3); u32 f; bits_t area;
    drv.tris_in++;
    area.f = AREA2(a, b, c);
    if (CULLED(area) || !drv.open) return;
    if (drv.dirty) state_flush();
    f = drv.need & KEEP;
    PACKED_ROOM(f)
    fresh = top + 1; outside = 15;
    if ((i = corner(a, 0)) == -2 || (j = corner(b, 1)) == -2 || (k = corner(c, 2)) == -2) {
        const GrVertex *v[3]; v[0] = a; v[1] = b; v[2] = c; shape(v, 3, (f & ~GS_V_ST16) | GS_V_STF); return;
    }
    if (outside) return;
    drv.tris_out++;
    p = SPOT(i); q = SPOT(j);
    if (p + q > 0 && p != q) { k = join_corner(p + q, k); REMEMBER(2, k) return; }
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
    for (area.f = 0, i = 1; i + 1 < nv; i++) area.f += AREA2(v[0], v[i], v[i + 1]);
    if (CULLED(area)) return;
    if (drv.dirty) state_flush();
    if (nv <= 8) { any_shape(v, nv); return; }
    for (part[0] = v[0], i = 1; i + 1 < nv; i += 6) { int n; for (n = 1; n < 8 && i + n - 1 < nv; n++) part[n] = v[i + n - 1]; any_shape(part, n); }
}

static const GrVertex *plist[128];
static void poly_list(int n, const GrVertex *v) { int i; if (n > 128) n = 128; for (i = 0; i < n; i++) plist[i] = v + i; polygon(plist, n); }
static void poly_index(int n, const int *l, const GrVertex *v) { int i; if (n > 128) n = 128; for (i = 0; i < n; i++) plist[i] = v + l[i]; polygon(plist, n); }

static void simple(const GrVertex *a, const GrVertex *b, u32 shape) {
    const GrVertex *v[2]; u32 f; int n, k = b ? 2 : 1;
    if (!drv.open) return;
    state_flush();
    v[0] = a; v[1] = b;
    if (!(f = encode_all(v, k, &n, drv.need & ~NEED_FOGW))) return;     /* lines and points: TRIS has no room for it */
    f = (f & KEEP) | shape;
    if (hdr && !bp && oflags == f && room(k)) append(enc, k);
    else copy(prim_open(f, n, k), enc, k * n);
}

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
void GAPI grConstantColorValue4(float a, float r, float g, float b) { (void)a; drv.s.delta0[0] = r; drv.s.delta0[1] = g; drv.s.delta0[2] = b; serial++; }
void GAPI _grColorCombineDelta0Mode(FxBool on) { drv.s.delta0_on = on; serial++; }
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
void GAPI grHints(u32 type, u32 mask) {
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
    drv.s.delta0_on = t[fn][5]; serial++;
    grColorCombine(t[fn][0], t[fn][1], t[fn][2], t[fn][3], t[fn][4]);
}
