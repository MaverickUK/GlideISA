/* State and geometry. ISA is the bottleneck, so this file spends processor time to save bytes:
 * only registers that really changed are sent, hidden and off-screen triangles are dropped here,
 * vertices carry only what the current state uses, and packing sends what is new about each. */
#include "drv.h"

void stage_trim(u32 *end);
drv_t drv;
static u32 on_pi[GS_REGS];
static int all_dirty, fog_sent;

static u32 float_bits(float f) { bits_t x; x.f = f; return x.u; }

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

void state_flush(void) {
    int r, e, i;
    u32 diff = 0, need = drv.need;
    if (drv.dirty) {
        for (r = 0; r < GS_REGS; r++) if (all_dirty || ((drv.dirty >> r & 1) && for_pi(r) != on_pi[r])) diff |= 1u << r;
        drv.dirty = 0; all_dirty = 0;
        if (diff) {
            prim_close();
            for (r = 0; r < GS_REGS; r = e) {
                u32 *p;
                if (!(diff >> r & 1)) { e = r + 1; continue; }
                for (e = r + 1; e < GS_REGS && ((diff >> e & 1) || (e + 1 < GS_REGS && (diff >> (e + 1) & 1))); e++) {}
                p = cmd_begin(GS_STATE, r, (u32)(e - r));
                for (i = r; i < e; i++) p[i - r] = on_pi[i] = for_pi(i);
            }
        }
        work_out_needs();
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

/* Fixed point that wraps, as on the chip: games "snap" vertices by adding a large number. */
static u32 fixed_xy(const GrVertex *v) { return ((u32)f2i(v->y * 16.0f) << 16) | ((u32)f2i(v->x * 16.0f) & 0xffffu); }

/* One vertex. Returns its size in dwords, or 0 if s or t does not fit 12.4. */
static int encode(u32 *o, const GrVertex *v, u32 f) {
    u32 *p = o;
    *p++ = fixed_xy(v);
    if (f & GS_V_COLOR) {
        const float *c = drv.s.delta0_on ? drv.s.delta0 : &v->r;
        *p++ = (u32)channel(v->a) << 24 | (u32)channel(c[0]) << 16 | (u32)channel(c[1]) << 8 | (u32)channel(c[2]);
    }
    if (f & GS_V_OOW) {
        float w = (f & (GS_V_ST16 | GS_V_STF)) && (drv.s.hints & HINT_W_DIFF_TMU0) ? v->tmuvtx[0].oow : v->oow;
        *p++ = float_bits(w);
        if (f & GS_V_ST16) {
            float z, s, t;
            if (!(w > 1e-6f)) return 0;
            z = 16.0f / w; s = v->tmuvtx[0].sow * z; t = v->tmuvtx[0].tow * z;
            if (!(s > -32700.0f && s < 32700.0f && t > -32700.0f && t < 32700.0f)) return 0;
            if (f & GS_V_OOZ) *p++ = float_bits(v->ooz);
            if (f & NEED_FOGW) *p++ = float_bits(v->oow);
            *p++ = ((u32)f2i(t) << 16) | ((u32)f2i(s) & 0xffffu);
            if (f & NEED_ST1) {
                if (drv.s.hints & HINT_W_DIFF_TMU1) { if (!(v->tmuvtx[1].oow > 1e-6f)) return 0; z = 16.0f / v->tmuvtx[1].oow; }
                s = v->tmuvtx[1].sow * z; t = v->tmuvtx[1].tow * z;
                if (!(s > -32700.0f && s < 32700.0f && t > -32700.0f && t < 32700.0f)) return 0;
                *p++ = ((u32)f2i(t) << 16) | ((u32)f2i(s) & 0xffffu);
            }
            return (int)(p - o);
        }
    }
    if (f & GS_V_OOZ) *p++ = float_bits(v->ooz);
    if (f & NEED_FOGW) *p++ = float_bits(v->oow);
    if (f & GS_V_STF) { *p++ = float_bits(v->tmuvtx[0].sow); *p++ = float_bits(v->tmuvtx[0].tow); if (f & NEED_ST1) { *p++ = float_bits(v->tmuvtx[1].sow); *p++ = float_bits(v->tmuvtx[1].tow); } }
    return (int)(p - o);
}

/* ------------------------------------------------------------------ primitives */
/* The command at the end of the stage stays open so that more vertices can join it. Lines and points are sent as they are;
 * triangles are packed, as described in glide_stream.h, which takes about half the bytes. */
static u32 *hdr;                    /* NULL = none open */
static u8 *bp;                      /* where the next packed byte goes. NULL = not packed */
static u32 oflags; static int osize, ocount;
static u32 seen[GS_K_MAX + 1][MAX_VERT]; static int nseen;     /* the new vertices of this command: number k is seen[k + 1]. seen[0] stays zero */
static int last0, last1, last2;                                /* its last triangle, as such numbers. -1 = none yet */
static u8 where[1024];                                         /* a guess at a vertex's number, checked before use */

static void store(u8 *p, u32 v) {
#ifdef __WATCOMC__
    *(u32 *)p = v;
#else
    p[0] = (u8)v; p[1] = (u8)(v >> 8); p[2] = (u8)(v >> 16); p[3] = (u8)(v >> 24);
#endif
}
static u32 *packed_end(void) { return hdr + 1 + ((bp - (u8 *)(hdr + 1)) + 3) / 4; }

void prim_close(void) {
    if (!hdr) return;
    if (bp) {
        store(bp, 0);
        hdr[0] = (u32)GS_HDR(GS_PACKED, (oflags & 0x1f) | (oflags & NEED_ST1 ? GS_K_TWO : 0) | (oflags & NEED_FOGW ? GS_K_FOGW : 0), packed_end() - (hdr + 1));
        stage_trim(packed_end());                       /* a polygon may close it half-way through */
        bp = NULL;
    } else hdr[0] = (u32)GS_HDR(oflags & NEED_ST1 ? GS_TRIS2 : GS_TRIS, oflags & 0xff, ocount * osize);
    hdr = NULL;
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
static int same(const u32 *a, const u32 *b, int n) { do { if (*a++ != *b++) return 0; } while (--n); return 1; }

static void append(const u32 *v, int count) {
    copy(hdr + 1 + ocount * osize, v, count * osize);
    ocount += count;
    stage_trim(hdr + 1 + ocount * osize);
}

/* This runs for every corner of every triangle, and what it saves on the bus is worth only some 500 cycles a triangle on a
 * Pentium 100. So: no calls, no copying, and count the instructions after any change (tools/compare/repack.c). */
#define PAIR(code, v, old) { \
    int x_ = (s16)(v) - (s16)(old), y_ = ((int)(v) >> 16) - ((int)(old) >> 16); \
    if ((u32)(x_ + 128) < 256u && (u32)(y_ + 128) < 256u) { p[0] = (u8)x_; p[1] = (u8)y_; p += 2; code = 1; } \
    else if ((u32)(x_ + 2048) < 4096u && (u32)(y_ + 2048) < 4096u) { store(p, (u32)(x_ & 4095) | (u32)y_ << 12); p += 3; code = 2; } \
    else { store(p, v); p += 4; code = 3; } }
#define LONG(code, v, old) { \
    u32 d_ = (v) - (old); \
    if (!d_) code = 0; \
    else if (d_ + 0x8000u < 0x10000u) { store(p, d_); p += 2; code = 1; } \
    else if (d_ + 0x800000u < 0x1000000u) { store(p, d_); p += 3; code = 2; } \
    else { store(p, v); p += 4; code = 3; } }
#define HASH(v) (((v) ^ (v) >> 7 ^ (v) >> 16) & 1023)

static int find(const u32 *v) {                      /* a vertex's number, or -1 */
    int k = where[HASH(v[0])];
    return k < nseen && seen[k + 1][0] == v[0] && same(seen[k + 1], v, osize) ? k : -1;
}

/* Writes vertex v, which is number k or new. Returns its number. */
static int put_vertex(const u32 *v, int k, u32 join) {
    u8 *p = bp, *ctl = p; const u32 *old; u32 *keep, f, one, two, c;
    if (k >= 0) { p[0] = (u8)(join << 6 | 1); p[1] = (u8)(nseen - k); bp = p + 2; return k; }
    f = oflags; old = seen[nseen]; keep = seen[nseen + 1]; join <<= 6;
    where[HASH(v[0])] = (u8)nseen;
    p += f & (GS_V_COLOR | GS_V_OOZ | NEED_ST1 | NEED_FOGW) ? 2 : 1; two = 0;
    PAIR(one, v[0], old[0]) keep[0] = v[0]; join |= one << 4; v++; old++; keep++;
    if (f & GS_V_COLOR) {
        c = *v; *keep++ = c;
        if (c != *old) {
            store(p, c);
            if ((c ^ *old) >> 24) { p += 4; two = 3; } else if (!((c ^ c >> 8) & 0xffff)) { p++; two = 1; } else { p += 3; two = 2; }
        }
        v++; old++;
    }
    if (f & GS_V_OOW) { LONG(c, *v, *old) join |= c << 2; *keep++ = *v++; old++; }
    if (f & GS_V_OOZ) { LONG(c, *v, *old) two |= c << 2; *keep++ = *v++; old++; }
    if (f & NEED_FOGW) { LONG(c, *v, *old) two |= c << 6; *keep++ = *v++; old++; }
    if (f & GS_V_ST16) {
        PAIR(c, *v, *old) join |= c; *keep++ = *v++; old++;
        if (f & NEED_ST1) { PAIR(c, *v, *old) two |= c << 4; *keep = *v; }
    } else if (f & GS_V_STF) {
        c = f & NEED_ST1 ? 4 : 2;
        do { store(p, *v); p += 4; *keep++ = *v++; } while (--c);
    }
    ctl[0] = (u8)join;
    if (f & (GS_V_COLOR | GS_V_OOZ | NEED_ST1 | NEED_FOGW)) ctl[1] = (u8)two;
    bp = p;
    return nseen++;
}

/* Is there room for a whole triangle in the open command? If not, starts another. */
static void packed_room(int n, u32 flags) {
    if (hdr && bp && oflags == flags && bp - (u8 *)hdr < 370 * 4 && nseen <= GS_K_MAX - 3) return;
    prim_close();
    hdr = cmd_begin(GS_PACKED, 0, 0) - 1; bp = (u8 *)(hdr + 1); oflags = flags; osize = n; nseen = 0; last0 = last1 = last2 = -1;
}
#define SPOT(k) ((k) < 0 ? -9 : (k) == last0 ? 0 : (k) == last1 ? 1 : (k) == last2 ? 2 : -9)

/* The triangle that vertex v, number k, makes with corners p and q of the last one. */
static int join_vertex(int p, int q, const u32 *v, int k) {
    if (p + q == 1) k = put_vertex(v, k, 1);
    else if (p + q == 3) { k = put_vertex(v, k, 2); last0 = last1; last1 = last2; }
    else { k = put_vertex(v, k, 3); last1 = last0; last0 = last2; }
    return last2 = k;
}

/* Three encoded vertices. Which way round they go does not matter to the Pi. */
static void add_triangle(const u32 *a, const u32 *b, const u32 *c, int n, u32 flags) {
    int i, j, k, p, q, r;
    packed_room(n, flags);
    i = find(a); j = find(b); k = find(c);
    p = SPOT(i); q = SPOT(j); r = SPOT(k);
    if (p + q > 0 && p != q) join_vertex(p, q, c, k);
    else if (q + r > 0 && q != r) join_vertex(q, r, a, i);
    else if (r + p > 0 && r != p) join_vertex(r, p, b, j);
    else {
        last0 = put_vertex(a, i, 0);
        last1 = put_vertex(b, j < 0 ? find(b) : j, 0);
        last2 = put_vertex(c, k < 0 ? find(c) : k, 0);
    }
    stage_trim(packed_end());
}

static void add_fan(const u32 *v, int nv, int n, u32 flags) {
    const u32 *e = v + 2 * n; int first, before, p, q;
    add_triangle(v, v + n, e, n, flags);
    if (nv == 3) return;
    first = find(v); before = find(e);
    for (nv -= 3; nv; nv--) {
        e += n;
        packed_room(n, flags);
        p = SPOT(first); q = SPOT(before);
        if (p + q > 0 && p != q) before = join_vertex(p, q, e, find(e));
        else { add_triangle(v, e - n, e, n, flags); first = find(v); before = find(e); }
    }
    stage_trim(packed_end());
}

static u32 enc[130 * MAX_VERT];
#define KEEP (0xffu | NEED_ST1 | NEED_FOGW)

/* Encodes nv vertices. Returns the flags used, or 0 if the whole shape is off the screen. */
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

static float area2(const GrVertex *a, const GrVertex *b, const GrVertex *c) {
    return (b->x - a->x) * (c->y - a->y) - (b->y - a->y) * (c->x - a->x);
}
static int culled(float area) {
    int mode = drv.s.reg[GS_R_MISC] & 3;
    return mode == 1 ? area <= 0 : mode == 2 ? area >= 0 : area == 0;
}

static void triangle(const GrVertex *a, const GrVertex *b, const GrVertex *c) {
    const GrVertex *v[3]; u32 f; int n;
    drv.tris_in++;
    if (!drv.open || culled(area2(a, b, c))) return;
    state_flush();
    v[0] = a; v[1] = b; v[2] = c;
    if (!(f = encode_all(v, 3, &n, drv.need))) return;
    drv.tris_out++;
    add_triangle(enc, enc + n, enc + 2 * n, n, f & KEEP);
}

/* Convex polygons, as a fan. */
static void polygon(const GrVertex *const *v, int nv) {
    float area = 0; u32 f; int i, n;
    if (nv < 3) return;
    if (nv == 3) { triangle(v[0], v[1], v[2]); return; }
    drv.tris_in += (u32)nv - 2;
    if (!drv.open) return;
    for (i = 1; i + 1 < nv; i++) area += area2(v[0], v[i], v[i + 1]);
    if (culled(area)) return;
    state_flush();
    if (!(f = encode_all(v, nv, &n, drv.need))) return;
    drv.tris_out += (u32)nv - 2;
    add_fan(enc, nv, n, f & KEEP);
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
void GAPI grConstantColorValue4(float a, float r, float g, float b) { (void)a; drv.s.delta0[0] = r; drv.s.delta0[1] = g; drv.s.delta0[2] = b; }
void GAPI _grColorCombineDelta0Mode(FxBool on) { drv.s.delta0_on = on; }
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
    drv.s.delta0_on = t[fn][5];
    grColorCombine(t[fn][0], t[fn][1], t[fn][2], t[fn][3], t[fn][4]);
}
