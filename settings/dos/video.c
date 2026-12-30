#include "video.h"
#include <dos.h>
#include <i86.h>
#include <conio.h>
#include <string.h>
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned long u32;

int video_bits;
static u16 pitch, grain, seg; static int bank_now = -1, old_mode; static int two_windows;
static const u8 rgb[COLOURS][3] = { { 4, 20, 12 }, { 11, 90, 51 }, { 20, 64, 42 }, { 138, 167, 150 }, { 159, 196, 173 }, { 207, 227, 213 }, { 244, 243, 234 }, { 224, 176, 74 }, { 255, 216, 115 }, { 255, 255, 255 }, { 0, 0, 0 },
    { 128, 167, 143 }, { 118, 133, 63 }, { 173, 61, 43 }, { 44, 42, 92 }, { 154, 106, 48 } };
static const u8 zone[3][3] = { { 47, 168, 79 }, { 240, 192, 32 }, { 232, 72, 56 } };
static u8 raw_of[RAWS][4], line[640 * 4 + 8];

static int tint(int c) { static const u8 near_[3] = { C_GOLD2, C_GOLD, C_BRICK }; return video_bits == 4 && c >= C_OK ? near_[c - C_OK] : c; }
static void pack(const u8 *c, u8 *o) {               /* one pixel, as the card wants it */
    u16 v;
    switch (video_bits) {
    case 32: case 24: o[0] = c[2]; o[1] = c[1]; o[2] = c[0]; o[3] = 0; break;
    case 16: v = (u16)((c[0] >> 3) << 11 | (c[1] >> 2) << 5 | c[2] >> 3); o[0] = (u8)v; o[1] = (u8)(v >> 8); break;
    case 15: v = (u16)((c[0] >> 3) << 10 | (c[1] >> 3) << 5 | c[2] >> 3); o[0] = (u8)v; o[1] = (u8)(v >> 8); break;
    }
}
static int vesa_mode(u16 mode, int bits) {
    static u8 info[256]; union REGS r; struct SREGS s; u16 *w = (u16 *)info; int b;
    memset(info, 0, sizeof info); segread(&s); r.w.ax = 0x4F01; r.w.cx = mode; s.es = FP_SEG(info); r.w.di = FP_OFF(info);
    int86x(0x10, &r, &r, &s);
    if (r.w.ax != 0x004F || !(w[0] & 1) || !(info[2] & 1) || w[9] != 640 || w[10] != 480) return 0;       /* must exist, with a window */
    b = info[25]; if (b == 16 && info[33] == 5) b = 15;           /* green has 5 bits: 15-bit colour */
    if (bits == 24 ? b != 24 && b != 32 : bits == 16 ? b != 15 && b != 16 : b != bits) return 0;
    r.w.ax = 0x4F02; r.w.bx = mode; int86(0x10, &r, &r);
    if (r.w.ax != 0x004F) return 0;
    grain = w[2] ? w[2] : 64; seg = w[4] ? w[4] : 0xA000; pitch = w[8]; video_bits = b; bank_now = -1;
    two_windows = !(info[2] & 2) && (info[3] & 3) == 3;           /* the first window cannot be read, the second can */
    return 1;
}
static void palette(int i, const u8 *c) { outp(0x3C8, i); outp(0x3C9, c[0] >> 2); outp(0x3C9, c[1] >> 2); outp(0x3C9, c[2] >> 2); }
int video_open(int most) {
    static u8 id[512]; union REGS r; struct SREGS s; int i, vesa; u8 c[3];
    r.h.ah = 0x0F; int86(0x10, &r, &r); old_mode = r.h.al;
    r.w.ax = 0x1A00; int86(0x10, &r, &r); if (r.h.al != 0x1A || r.h.bl < 7) return 0;      /* not a VGA */
    segread(&s); r.w.ax = 0x4F00; s.es = FP_SEG(id); r.w.di = FP_OFF(id); int86x(0x10, &r, &r, &s); vesa = r.w.ax == 0x004F && !memcmp(id, "VESA", 4);
    if (!(vesa && ((most >= 24 && vesa_mode(0x112, 24)) || (most >= 16 && (vesa_mode(0x111, 16) || vesa_mode(0x110, 16))) || (most >= 8 && vesa_mode(0x101, 8))))) {
        r.w.ax = 0x0012; int86(0x10, &r, &r); video_bits = 4; pitch = 80; seg = 0xA000;
        for (i = 0; i < 16; i++) { inp(0x3DA); outp(0x3C0, i); outp(0x3C0, i); }
        inp(0x3DA); outp(0x3C0, 0x20);
    }
    if (video_bits <= 8) for (i = 0; i < COLOURS; i++) palette(i, rgb[i]);
    if (video_bits == 8) for (i = 0; i < 216; i++) { c[0] = (u8)(i / 36 * 51); c[1] = (u8)(i / 6 % 6 * 51); c[2] = (u8)(i % 6 * 51); palette(i + 16, c); }
    if (video_bits == 8) for (i = 0; i < 3; i++) palette(C_OK + i, zone[i]);
    for (i = 0; i < COLOURS; i++) pack(rgb[i], raw_of[i]);
    for (i = 0; i < 3; i++) pack(zone[i], raw_of[C_OK + i]);
    return 1;
}
void video_close(void) { union REGS r; r.w.ax = old_mode; int86(0x10, &r, &r); }

static void bank(int n) {
    union REGS r;
    if (n == bank_now) return;
    bank_now = n; r.w.ax = 0x4F05; r.w.bx = 0; r.w.dx = (u16)((long)n * 64 / grain); int86(0x10, &r, &r);
    if (two_windows) { r.w.ax = 0x4F05; r.w.bx = 1; r.w.dx = (u16)((long)n * 64 / grain); int86(0x10, &r, &r); }
}
static void move(u32 at, u8 *p, unsigned n, int read) {
    while (n) {
        unsigned off = (unsigned)(at & 0xFFFF), k = off && 0x10000L - off < n ? (unsigned)(0x10000L - off) : n; u8 far *v = MK_FP(seg, off);
        bank((int)(at >> 16));
        if (read) _fmemcpy(p, v, k); else _fmemcpy(v, p, k);
        at += k; p += k; n -= k;
    }
}
static int bytes(void) { return (video_bits + 7) / 8; }

/* 16 colours: four planes of single bits. */
static void planar(int x, int y, int n, const u8 *c) {
    int first = x >> 3, last = (x + n - 1) >> 3, p, b, i, at; u8 far *v = MK_FP(0xA000, y * 80); u8 m, d;
    outpw(0x3CE, 0x0005); outpw(0x3CE, 0xFF08); outpw(0x3CE, 0x0001); outpw(0x3CE, 0x0003);
    for (p = 0; p < 4; p++) {
        outpw(0x3C4, 0x0002 | (0x100 << p)); outpw(0x3CE, 0x0004 | p << 8);
        for (b = first; b <= last; b++) {
            m = d = 0;
            for (i = 0; i < 8; i++) { at = b * 8 + i - x; if (at >= 0 && at < n) { m |= (u8)(0x80 >> i); if (c[at] >> p & 1) d |= (u8)(0x80 >> i); } }
            v[b] = m == 0xFF ? d : (u8)((v[b] & ~m) | d);
        }
    }
    outpw(0x3C4, 0x0F02);
}
void ui_row(int x, int y, int n, const u8 *c) {
    int i, b = bytes(); u8 *o = line;
    if (video_bits == 4) { planar(x, y, n, c); return; }
    if (b == 1) { move((u32)y * pitch + x, (u8 *)c, (unsigned)n, 0); return; }
    if (b == 2) for (i = 0; i < n; i++) ((u16 *)line)[i] = *(u16 *)raw_of[c[i]];
    else for (i = 0; i < n; i++, o += b) { const u8 *r = raw_of[c[i]]; o[0] = r[0]; o[1] = r[1]; o[2] = r[2]; if (b == 4) o[3] = 0; }
    move((u32)y * pitch + (u32)x * b, line, (unsigned)(n * b), 0);
}
static const u8 bayer[16] = { 0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5 };
void picture_row(int x, int y, int n, const u8 *p) {
    static u8 c[640]; int i, b = bytes(); u8 *o = line;
    if (b > 1) { for (i = 0; i < n; i++, p += 3, o += b) { if (b == 2) { u8 t[4]; pack(p, t); o[0] = t[0]; o[1] = t[1]; } else pack(p, o); } move((u32)y * pitch + (u32)x * b, line, (unsigned)(n * b), 0); return; }
    if (video_bits == 8) {                           /* a cube of 6 x 6 x 6 colours, dithered */
        for (i = 0; i < n; i++, p += 3) { int d = bayer[(y & 3) * 4 + (i & 3)] * 3 + 1; c[i] = (u8)(16 + (p[0] + d) / 51 * 36 + (p[1] + d) / 51 * 6 + (p[2] + d) / 51); if (p[0] + d > 305 || p[1] + d > 305 || p[2] + d > 305) c[i] = (u8)(c[i] > 231 ? 231 : c[i]); }
        move((u32)y * pitch + x, c, (unsigned)n, 0); return;
    }
    {   /* the 16 of the menu: the nearest, and what is left over goes to the next pixel */
        int e[3], k, j; long best, d; e[0] = e[1] = e[2] = (bayer[(y & 3) * 4] - 8) * 4;
        for (i = 0; i < n; i++, p += 3) {
            int w[3]; u8 at = 0; best = 0x7FFFFFFFL;
            for (k = 0; k < 3; k++) { w[k] = p[k] + e[k]; w[k] = w[k] < 0 ? 0 : w[k] > 255 ? 255 : w[k]; }
            for (j = 0; j < COLOURS; j++) { d = 0; for (k = 0; k < 3; k++) { long q = w[k] - rgb[j][k]; d += q * q * (k == 1 ? 2 : 1); } if (d < best) { best = d; at = (u8)j; } }
            c[i] = at; for (k = 0; k < 3; k++) e[k] = (w[k] - rgb[at][k]) * 3 / 4;
        }
        planar(x, y, n, c);
    }
}
void fill(int x, int y, int w, int h, int c) { static u8 row[640]; c = tint(c); memset(row, c, (size_t)w); while (h--) ui_row(x, y++, w, row); }

int text_width(const font_t *f, const char *s, int n) { int w = 0; while (*s && n--) w += f->width[(*s++ & 127) - 32]; return w; }
void text(const font_t *f, int x, int y, int w, int side, const char *s, int fg, int bg) {
    static u8 row[640]; int r, i, at, tw = text_width(f, s, -1), start = side == LEFT ? 0 : side == CENTRE ? (w - tw) / 2 : w - tw; const char *p;
    if (start < 0) start = 0;
    fg = tint(fg); bg = tint(bg);
    for (r = 0; r < f->height; r++) {
        memset(row, bg, (size_t)w); at = start;
        for (p = s; *p; p++) {
            int c = (*p & 127) - 32, cw = f->width[c], b = (cw + 7) >> 3; const u8 *g = f->bits + f->at[c] + r * b;
            if (at + cw > w) break;
            for (i = 0; i < cw; i++) if (g[i >> 3] & (0x80 >> (i & 7))) row[at + i] = (u8)fg;
            at += cw;
        }
        ui_row(x, y + r, w, row);
    }
}
int wrapped(const font_t *f, int x, int y, int w, int step, const char *s, int fg, int bg) {
    static char l[128];
    while (*s) {
        int n = 0, last = 0;
        while (s[n] && n < 127) { if (s[n] == ' ') last = n; if (text_width(f, s, n + 1) > w) break; n++; }
        if (s[n] && last) n = last;
        memcpy(l, s, (size_t)n); l[n] = 0; text(f, x, y, w, LEFT, l, fg, bg);
        if (step > f->height) fill(x, y + f->height, w, step - f->height, bg);
        y += step; s += n; while (*s == ' ') s++;
    }
    return y;
}

/* ------------------------------------------------------------------ the mouse */
int mouse_x = 320, mouse_y = 240;
static int have_mouse, buttons, visible, cur_x, cur_y; static u8 under[19][4 * 24];
static const char *const arrow[19] = { "#", "##", "#.#", "#..#", "#...#", "#....#", "#.....#", "#......#", "#.......#", "#........#", "#.....#####", "#..#..#", "#.# #..#", "##  #..#", "#    #..#", "     #..#", "      #..#", "      #..#", "       ##" };
int mouse_open(void) { union REGS r; r.w.ax = 0; int86(0x33, &r, &r); have_mouse = r.w.ax == 0xFFFF; if (have_mouse) { r.w.ax = 0x0B; int86(0x33, &r, &r); } return have_mouse; }
static void raw_planes(int x, int y, u8 *b, int read) {
    u8 far *v = MK_FP(0xA000, y * 80 + (x >> 3)); int p, i;
    outpw(0x3CE, 0x0005); outpw(0x3CE, 0xFF08); outpw(0x3CE, 0x0001); outpw(0x3CE, 0x0003);
    for (p = 0; p < 4; p++) { outpw(0x3C4, 0x0002 | (0x100 << p)); outpw(0x3CE, 0x0004 | p << 8); for (i = 0; i < 3 && (x >> 3) + i < 80; i++) if (read) b[p * 3 + i] = v[i]; else v[i] = b[p * 3 + i]; }
    outpw(0x3C4, 0x0F02);
}
static void swap_under(int read) {
    int y, w = 640 - cur_x < 12 ? 640 - cur_x : 12;
    for (y = 0; y < 19 && cur_y + y < 480; y++) if (video_bits == 4) raw_planes(cur_x, cur_y + y, under[y], read); else move((u32)(cur_y + y) * pitch + (u32)cur_x * bytes(), under[y], (unsigned)(w * bytes()), read);
}
void mouse_hide(void) { if (visible) { visible = 0; swap_under(0); } }
void mouse_show(void) {
    int y, x, e;
    if (!have_mouse || visible) return;
    cur_x = mouse_x; cur_y = mouse_y; swap_under(1); visible = 1;
    for (y = 0; y < 19 && cur_y + y < 480; y++) for (x = 0; arrow[y][x]; x = e) {
        static u8 run[12]; char c = arrow[y][x];
        for (e = x; arrow[y][e] == c; e++) run[e - x] = (u8)(c == '#' ? C_BLACK : C_WHITE);
        if (cur_x + e > 640) e = 640 - cur_x;
        if (e <= x) break;
        if (c != ' ') ui_row(cur_x + x, cur_y + y, e - x, run);
    }
}
int mouse_poll(void) {
    union REGS r; int dx, dy, was = buttons;
    if (!have_mouse) return 0;
    r.w.ax = 0x0B; int86(0x33, &r, &r); dx = (short)r.w.cx; dy = (short)r.w.dx;
    r.w.ax = 3; int86(0x33, &r, &r); buttons = r.w.bx & 1;
    if (dx || dy) { mouse_hide(); mouse_x += dx; mouse_y += dy; if (mouse_x < 0) mouse_x = 0; if (mouse_x > 639) mouse_x = 639; if (mouse_y < 0) mouse_y = 0; if (mouse_y > 479) mouse_y = 479; }
    mouse_show();
    return buttons && !was;
}
int mouse_held(void) { return buttons; }
