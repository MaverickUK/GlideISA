/* GlideMinder: the Glide ISA card's settings, for each game's folder. Plain DOS, any VGA. No card needed. */
#include <bios.h>
#include <conio.h>
#include <ctype.h>
#include <direct.h>
#include <dos.h>
#include <io.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "logo.h"
#include "model.h"
#include "scene.h"
#include "topics.h"
#include "video.h"

#define VERSION "0.1"
#define GAMES 40
typedef struct { char dir[80]; set_t now, saved; char driver; } game_t;      /* driver: 0 = none there, 1 = ours, 2 = another */
static game_t *games[GAMES]; static int ngames, game = -1;
static set_t nogame; static char ini[90], message[80];
#define CUR (game < 0 ? &nogame : &games[game]->now)

enum { X_PRESET = 100, X_CARD, X_END = -1 };
static const struct { const char *name; int rows[9]; int story[8]; } pages[8] = {
    { "Game", { X_END }, { X_END } }, { "3D quality", { X_PRESET, K_AA, K_SCALE, K_FILTER, K_SHARP, X_END }, { T_PRESET, T_AA, T_SCALE, T_FILTER, T_SHARP, X_END } },
    { "Colour", { K_AUTH, K_COLOR, K_DITHER, K_OUT, X_END }, { T_AUTH, T_COLOR, T_DITHER, T_OUT, T_NVIDIA, X_END } }, { "Voodoo 5 effects", { K_BLUR, K_DOF, X_END }, { T_BLUR, T_DOF, T_TBUF, T_V5, X_END } },
    { "Other cards", { X_CARD, K_VIB, K_BLOOM, K_STYLE, X_END }, { T_LOOK, T_VIB, T_BLOOM, T_STYLE, X_END } }, { "Screen and card", { K_GAMMA, K_STATS, K_PORT, K_BOARD, K_TMUS, K_INTRO, K_WAIT, K_READBACK, X_END }, { T_GAMMA, T_STATS, X_END } }, { "Overclocking", { K_SPEED, K_GRAPHICS, X_END }, { X_END } }, { "About", { X_END }, { X_END } } };
static int have_mouse, page, sel, zoom, story = -1, full, plain, top;                /* top: the first game shown in the list */
#define LIST 12

/* ------------------------------------------------------------------ files */
static char *join(const char *dir, const char *name) { static char p[100]; size_t n = strlen(dir); strcpy(p, dir); if (n && p[n - 1] != '\\') strcat(p, "\\"); strcat(p, name); return p; }
static char far_text[CFG_MAX + 2];
static const char *load(const char *path) { int f, n = 0; if (_dos_open(path, 0, &f) == 0) { unsigned got; if (_dos_read(f, far_text, CFG_MAX, &got) == 0) n = (int)got; _dos_close(f); } far_text[n] = 0; return far_text; }
static char whose(const char *dir) {
    static char b[4096 + 16]; int f; unsigned got, i, keep = 0; char r = 2;
    if (_dos_open(join(dir, "GLIDE2X.OVL"), 0, &f)) return 0;
    while (r == 2 && _dos_read(f, b + keep, 4096, &got) == 0 && got) {
        got += keep; for (i = 0; i + 10 <= got; i++) if (b[i] == 'G' && !memcmp(b + i, "Glide ISA ", 10)) { r = 1; break; }
        keep = got < 9 ? got : 9; memmove(b, b + got - keep, keep);
    }
    _dos_close(f); return r;
}
static int add_game(const char *dir) {               /* its place in the list, or -1 */
    static char d[80]; int i; size_t n = strlen(dir); game_t *g;
    if (!n || n > 66) return -1;
    strcpy(d, dir); strupr(d); if (n > 3 && d[n - 1] == '\\') d[n - 1] = 0;
    for (i = 0; i < ngames; i++) if (!strcmp(games[i]->dir, d)) return i;
    if (ngames == GAMES || !(g = malloc(sizeof *g))) return -1;
    strcpy(g->dir, d); cfg_read(load(join(d, "GLIDEISA.CFG")), &g->saved); g->now = g->saved; g->driver = whose(d);
    games[ngames] = g; return ngames++;
}
static int is_dir(const char *d) { struct find_t f; size_t n = strlen(d); if (n == 3 && d[1] == ':') return 1; return n && _dos_findfirst(d, _A_SUBDIR | _A_HIDDEN, &f) == 0 && (f.attrib & _A_SUBDIR); }
static void read_list(void) { FILE *f = fopen(ini, "r"); char l[100]; if (!f) return; while (fgets(l, sizeof l, f)) { l[strcspn(l, "\r\n")] = 0; if (l[0] && l[0] != ';' && is_dir(l)) add_game(l); } fclose(f); }
static void write_list(void) { FILE *f = fopen(ini, "w"); int i; if (!f) return; fputs("; GlideMinder's list of game folders\n", f); for (i = 0; i < ngames; i++) fprintf(f, "%s\n", games[i]->dir); fclose(f); }
static const char *short_name(const char *dir) { static char n[14]; const char *p = strrchr(dir, '\\'); int i; p = p && p[1] ? p + 1 : dir; for (i = 0; p[i] && i < 13; i++) n[i] = (char)(i ? tolower(p[i]) : toupper(p[i])); n[i] = 0; return n; }
static int same(const set_t *a, const set_t *b) { return !memcmp(a, b, sizeof *a); }
static int changed(void) { int i; for (i = 0; i < ngames; i++) if (!same(&games[i]->now, &games[i]->saved)) return 1; return 0; }
static int save_all(void) {
    static char o[CFG_MAX + 200]; int i, n, f, ok = 1; unsigned did;
    for (i = 0; i < ngames; i++) {
        game_t *g = games[i]; char *path;
        if (same(&g->now, &g->saved)) continue;
        path = join(g->dir, "GLIDEISA.CFG"); n = cfg_write(load(path), &g->now, o, sizeof o);
        if (n < 0) { sprintf(message, "GLIDEISA.CFG for %s would be too long", short_name(g->dir)); ok = 0; continue; }
        did = 0;
        if (_dos_creat(path, _A_NORMAL, &f) || _dos_write(f, o, (unsigned)n, &did) || did != (unsigned)n) { sprintf(message, "Could not write in %.50s", g->dir); ok = 0; } else g->saved = g->now;
        if (did || !ok) _dos_close(f);
    }
    if (ok) strcpy(message, "Saved");
    return ok;
}

/* ------------------------------------------------------------------ drawing */
static void nav(void) {
    int i, y = 81; char n[4];
    for (i = 0; i < 8; i++, y += 28) { int on = i == page, bg = on ? C_BG : C_GREEN, fg = on ? C_HOT : C_WHITE; fill(0, y, 160, 8, bg); text(&font_bold, 0, y + 8, 16, LEFT, "", fg, bg); text(&font_bold, 16, y + 8, 116, LEFT, pages[i].name, fg, bg); sprintf(n, "%d", i + 1); text(&font_plain, 132, y + 8, 28, LEFT, n, fg, bg); fill(0, y + 8 + font_bold.height, 160, 20 - font_bold.height, bg); }
}
static void status(void) {
    fill(0, 412, 160, 68, C_GREEN);
    text(&font_bold, 16, 418, 140, LEFT, game < 0 ? "No game chosen" : short_name(games[game]->dir), C_WHITE, C_GREEN);
    if (game >= 0) { static char d[80]; strcpy(d, games[game]->dir); while (text_width(&font_plain, d, -1) > 140) d[strlen(d) - 1] = 0; text(&font_plain, 16, 433, 140, LEFT, d, C_PALE, C_GREEN); }
    text(&font_plain, 16, 448, 140, LEFT, message[0] && strlen(message) < 24 ? message : changed() ? "Not saved yet" : "", C_HOT, C_GREEN);
}
static void logo_at(int x, int y) {
    static const unsigned char shade[5] = { C_GREEN, C_CREAM, C_GOLD, C_CREAM2, C_GOLD2 }; static unsigned char row[LOGO_W]; const unsigned char *p = logo; int n = 0;
    while (*p) { int k = *p & 31, c = shade[*p >> 5]; p++; while (k--) { row[n++] = (unsigned char)c; if (n == LOGO_W) { ui_row(x, y++, n, row); n = 0; } } }
}
static const char *row_name(int k) { return k == X_PRESET ? "Preset" : k == X_CARD ? "Look like" : options[k].name; }
static const char *row_value(int k, int *lock) {
    const set_t *s = CUR; set_t e; *lock = 0;
    if (k == X_PRESET) return preset_names[set_preset_of(s)];
    if (k == X_CARD) return card_names[set_card_of(s)];
    if (k == K_TMUS && (*lock = set_locked(s, k)) != 0) return "1, as Voodoo Rush";
    if ((*lock = set_locked(s, k)) == 2) return "Not needed";
    set_seen(s, &e); return options[k].c[e.v[k]].shown;
}
static int nrows(void) { int n = 0; while (pages[page].rows[n] != X_END) n++; return n; }
#define ROW (page == 5 ? 22 : page == 6 ? 58 : 26)   /* eight rows on 5, with their help below. Sliders on 6 */
#define BAR_X 350
#define BAR_W 240
static void slider(int i) {
    int k = pages[6].rows[i], v = CUR->v[k], y = 56 + i * 58, zone, on = i == sel, bg = on ? C_GOLD : C_BG, x, j; const short *z = speed_zone[k == K_GRAPHICS]; char s[60], *p; long all = z[3] - z[0];
    static const unsigned char colour[4] = { C_CREAM, C_OK, C_WARN, C_RISK };
    sprintf(s, "%d MHz, %s", z[0] + v * 25, speed_risk(k, v, &zone)); for (p = strchr(s, ','); *p; p++) *p = (char)(*p == ':' ? ',' : tolower(*p));
    fill(184, y, 432, 7, bg); text(&font_plain, 184, y + 7, 10, LEFT, "", C_BG, bg); text(&font_plain, 194, y + 7, 180, LEFT, row_name(k), on ? C_BG : C_CREAM, bg);
    text(&font_plain, 374, y + 7, 12, LEFT, on ? "<" : "", C_BG, bg); text(&font_bold, 386, y + 7, 206, CENTRE, s, on ? C_BG : colour[zone], bg); text(&font_plain, 592, y + 7, 24, LEFT, on ? ">" : "", C_BG, bg); fill(184, y + 7 + font_plain.height, 432, 17 - font_plain.height, bg);
    fill(BAR_X - 4, y + 27, BAR_W + 8, 16, C_BG);
    for (j = 0; j < 3; j++) { int a = (int)((z[j] - z[0]) * (long)BAR_W / all), b = (int)((z[j + 1] - z[0]) * (long)BAR_W / all); fill(BAR_X + a, y + 31, b - a, 8, C_OK + j); }
    x = BAR_X + (int)(v * 25L * BAR_W / all); fill(x - 4, y + 27, 8, 16, C_BG); fill(x - 3, y + 27, 6, 16, C_CREAM);
    for (j = 0; j < 4; j++) { sprintf(s, "%d", z[j]); text(&font_plain, BAR_X + (int)((z[j] - z[0]) * (long)BAR_W / all) - 18, y + 44, 36, CENTRE, s, C_SOFT, C_BG); }
}
static void draw_row(int i) {
    int k = pages[page].rows[i], h = ROW, y = 56 + i * h, up = h / 2 - 5, lock, on = i == sel, bg = on ? C_GOLD : C_BG, fg; const char *v = row_value(k, &lock);
    if (page == 6) { slider(i); return; }
    fg = on ? C_BG : lock ? C_DIM : C_CREAM;
    fill(184, y, 432, up, bg); y += up; text(&font_plain, 184, y, 10, LEFT, "", fg, bg); text(&font_plain, 194, y, 200, LEFT, row_name(k), fg, bg);
    text(&font_plain, 394, y, 12, LEFT, on && !lock ? "<" : "", fg, bg); text(&font_bold, 406, y, 186, CENTRE, v, fg, bg); text(&font_plain, 592, y, 24, LEFT, on && !lock ? ">" : "", fg, bg);
    fill(184, y + font_plain.height, 432, h - 1 - up - font_plain.height, bg); fill(184, y - up + h - 1, 432, 1, C_LINE);
}
static void rows(void) { int i, n = nrows(); for (i = 0; i < n; i++) draw_row(i); }
static int topic(void) { return pages[page].story[0] == X_END ? -1 : page == 5 ? (sel < 2 ? pages[page].story[sel] : -1) : pages[page].story[sel]; }
static int has_picture(void) { return page > 0 && page < 5; }
static void info(void) {
    static const char *const why[4] = { "", "Turned off by Authentic Voodoo mode, on the Colour page.", "Only for 16-bit colour.", "Set by the kind of card, above." }; int y, lock;
    if (page != 6 && page && nrows()) { row_value(pages[page].rows[sel], &lock); y = page == 5 ? 238 : 204; text(&font_plain, 194, y, 412, LEFT, why[lock], C_HOT, C_BG); }
    if (has_picture()) { const topic_t *t = &topics[topic()]; text(&font_bold, 424, 222, 200, LEFT, t->title, C_GOLD, C_BG); y = wrapped(&font_plain, 424, 238, 200, 14, t->how, C_CREAM, C_BG); fill(424, y, 200, 436 - y, C_BG); }
    if (page == 5) { y = wrapped(&font_plain, 194, 254, 412, 15, options[pages[page].rows[sel]].help, C_CREAM, C_BG); fill(194, y, 412, 300 - y, C_BG); }
}
static void picture_line(int y) {
    const unsigned char *p = scene_row(y); static unsigned char big[448 * 3]; int x, i, touch = 0;
    int px = full ? 96 : 184, py = full ? 60 : 222, w = full ? 448 : 224, k = full ? 2 : zoom ? 4 : 1, x0 = zoom && !full ? 100 : 0, y0 = zoom && !full ? 38 : 0, h = SCENE_H_ / (zoom && !full ? 4 : 1);
    if (!(full || (story < 0 ? has_picture() : 1)) || y < y0 || y >= y0 + h) return;
    if (story >= 0 && !full) { px = 368; py = 256; }
    p += x0 * 3;
    if (k > 1) { for (x = 0; x < w; x++) { big[x * 3] = p[x / k * 3]; big[x * 3 + 1] = p[x / k * 3 + 1]; big[x * 3 + 2] = p[x / k * 3 + 2]; } p = big; }
    py += (y - y0) * k;
    if (mouse_y < py + k && mouse_y + 19 > py && mouse_x < px + w && mouse_x + 12 > px) { mouse_hide(); touch = 1; }
    for (i = 0; i < k; i++) picture_row(px, py + i, w, p);
    if (touch) mouse_show();
}
static void picture(void) { int y; for (y = 0; y < SCENE_H_; y++) picture_line(y); }
static void show_scene(void) {
    set_t n; unsigned long l; int g; const set_t *s = CUR;
    if (full && plain) { set_default(&n); s = &n; }
    l = set_look(s) & ~(3ul << 20); g = s->v[K_GAMMA] ? 9 + s->v[K_GAMMA] : 0;
    scene_set(l, g);
}
static void keys_line(void) {
    static const char *const k[6] = { "Arrows change", "1-8 page", "F5 full screen", "F9 defaults", "F10 save", "F3 exit" }; int i, x = 184;
    fill(184, 446, 432, 1, C_LINE); for (i = 0; i < 6; i++) { text(&font_plain, x, 455, 74, LEFT, k[i], C_SOFT, C_BG); x += i == 1 ? 60 : i == 0 || i == 2 ? 82 : 72; }
}
static void game_list(void) {
    int i;
    text(&font_plain, 194, 52, 412, LEFT, ngames ? "Each game folder has its own settings." : "No games yet.", C_CREAM, C_BG);
    if (sel < top) top = sel; if (sel >= top + LIST) top = sel - LIST + 1;
    for (i = 0; i < LIST; i++) {
        int g = top + i, y = 74 + i * 22, on = g == sel, bg = on ? C_GOLD : C_BG, fg = on ? C_BG : C_CREAM; const game_t *p;
        if (g >= ngames) { fill(184, y, 440, 22, C_BG); continue; }
        p = games[g]; fill(184, y, 440, 6, bg); text(&font_bold, 184, y + 6, 10, LEFT, "", fg, bg); text(&font_bold, 194, y + 6, 100, LEFT, short_name(p->dir), fg, bg); text(&font_plain, 294, y + 6, 220, LEFT, p->dir, fg, bg);
        text(&font_plain, 514, y + 6, 100, RIGHT, g == game ? "Chosen" : p->driver == 1 ? "Ready" : p->driver ? "Another driver" : "No driver", fg, bg); fill(614, y, 10, 22, bg); fill(184, y + 6 + font_plain.height, 430, 15 - font_plain.height, bg); fill(184, y + 21, 440, 1, C_LINE);
    }
    fill(184, 344, 440, 96, C_BG);
    if (ngames && sel < ngames) wrapped(&font_plain, 194, 350, 412, 15, games[sel]->driver == 1 ? "This folder has our GLIDE2X.OVL. Press Enter to choose its settings." : games[sel]->driver ? "The GLIDE2X.OVL here is not ours, so the game will not use these settings. Copy ours over it, and keep the old one." : "There is no GLIDE2X.OVL here. The settings are for games that use our driver.", C_CREAM, C_BG);
    text(&font_bold, 194, 396, 200, LEFT, "F2  Find games on this PC", C_GOLD, C_BG); text(&font_bold, 194, 414, 200, LEFT, "F4  Add a folder", C_GOLD, C_BG); if (ngames) text(&font_bold, 404, 396, 210, LEFT, "Del  Take it off the list", C_GOLD, C_BG);
}
static void about(void) {
    static char l[KEYS][20], s[60]; int y, i, n; static const char *const c[4] = { "This program", "Works with driver", "Screen", "Mouse" };
    y = wrapped(&font_plain, 184, 56, 432, 15, "Glide ISA is a 3D card for PCs with only ISA slots. It speaks Glide, the language of the 3dfx Voodoo, and a Raspberry Pi draws the picture. This program sets how. It does not need the card.", C_CREAM, C_BG) + 10;
    for (i = 0; i < 4; i++, y += 16) {
        text(&font_plain, 184, y, 120, LEFT, c[i], C_SOFT, C_BG);
        if (i == 0) strcpy(s, "GlideMinder " VERSION); if (i == 1) strcpy(s, "0.19 and later, with glide_pi 0.16"); if (i == 2) sprintf(s, "640 x 480, %ld colours%s", video_bits == 4 ? 16L : video_bits == 8 ? 256L : video_bits < 24 ? (video_bits == 15 ? 32768L : 65536L) : 16777216L, video_bits < 24 ? ". The preview shows more on a better card" : ""); if (i == 3) strcpy(s, have_mouse ? "Yes" : "None found");
        text(&font_plain, 304, y, 312, LEFT, s, C_CREAM, C_BG);
    }
    y += 10; n = cfg_lines(CUR, l, KEYS); text(&font_bold, 184, y, 432, LEFT, game < 0 ? "GLIDEISA.CFG would hold" : join(games[game]->dir, "GLIDEISA.CFG"), C_GOLD, C_BG); y += 16;
    if (!n) { text(&font_plain, 184, y, 432, LEFT, "Nothing: everything is at its default.", C_CREAM, C_BG); y += 16; }
    for (i = 0; i < n; i++) text(&font_plain, 184 + i % 3 * 144, y + i / 3 * 15, 144, LEFT, l[i], C_CREAM, C_BG);
    wrapped(&font_plain, 184, 400, 432, 15, "Nostalgia by Peter Bridger. 3dfx, Voodoo and Glide were trademarks of 3dfx Interactive, Inc. This card was not made by or for them.", C_SOFT, C_BG);
}
static void body(void) {
    fill(160, 0, 480, 480, C_BG);
    text(&font_big, 184, 20, 432, LEFT, page ? pages[page].name : "Which game?", C_GOLD, C_BG);
    if (page == 0) game_list(); else if (page == 7) about(); else rows();
    if (page == 6) { int i, y = 180; for (i = 0; i < 3; i++) { text(&font_bold, 194, y, 412, LEFT, speed_text[i][0], C_GOLD, C_BG); y = wrapped(&font_plain, 194, y + 16, 412, 15, speed_text[i][1], C_CREAM, C_BG) + 8; } }
    info();
    if (has_picture()) { picture(); text(&font_plain, 184, 398, 100, LEFT, zoom ? "Z  Whole picture" : "Z  Zoom in", C_SOFT, C_BG); }
    if (topic() >= 0) text(&font_plain, 308, has_picture() ? 398 : 420, 100, RIGHT, "F1  History", C_SOFT, C_BG);
    if (strlen(message) >= 24) text(&font_plain, 184, 428, 432, LEFT, message, C_HOT, C_BG);
    keys_line();
}
static void draw_story(void) {
    const topic_t *t = &topics[story]; const int *l = pages[page].story; int y, n = 0, i = 0; char b[60];
    while (l[n] != X_END) { if (l[n] == story) i = n; n++; }
    fill(0, 0, 640, 60, C_GREEN); fill(0, 60, 640, 420, C_BG); text(&font_big, 48, 22, 540, LEFT, t->title, C_HOT, C_GREEN);
    text(&font_bold, 48, 88, 260, LEFT, "How it works", C_GOLD, C_BG); y = wrapped(&font_plain, 48, 104, 268, 15, t->how, C_CREAM, C_BG) + 16;
    text(&font_bold, 48, y, 260, LEFT, "On this card", C_GOLD, C_BG); wrapped(&font_plain, 48, y + 16, 268, 15, t->here, C_CREAM, C_BG);
    text(&font_bold, 342, 88, 250, LEFT, "History", C_GOLD, C_BG); wrapped(&font_plain, 342, 104, 268, 15, t->history, C_CREAM, C_BG);
    picture(); fill(48, 446, 544, 1, C_LINE);
    sprintf(b, "Left: %s", topics[l[(i + n - 1) % n]].title); text(&font_plain, 48, 455, 220, LEFT, b, C_SOFT, C_BG); text(&font_plain, 268, 455, 104, CENTRE, "F1 back", C_SOFT, C_BG); sprintf(b, "Right: %s", topics[l[(i + 1) % n]].title); text(&font_plain, 372, 455, 220, RIGHT, b, C_SOFT, C_BG);
}
static void draw_full(void) { fill(0, 0, 640, 456, C_BLACK); fill(0, 456, 640, 24, C_BG); text(&font_plain, 16, 462, 200, LEFT, "F5 back", C_SOFT, C_BG); text(&font_bold, 216, 462, 208, CENTRE, plain ? "Everything off" : "Your settings", C_HOT, C_BG); text(&font_plain, 424, 462, 200, RIGHT, "Space: compare", C_SOFT, C_BG); picture(); }
static void everything(void) {
    mouse_hide();
    if (full) draw_full(); else if (story >= 0) draw_story(); else { fill(0, 0, 160, 480, C_GREEN); logo_at(16, 20); nav(); status(); body(); }
    show_scene();
}

/* ------------------------------------------------------------------ doing things */
static int key(void) { int k = _bios_keybrd(_NKEYBRD_READ); int c = k & 255; if (c == 0 || c == 0xE0) return 0x100 | (k >> 8 & 255); return c; }
enum { UP = 0x148, DOWN = 0x150, LEFT_ = 0x14B, RIGHT_ = 0x14D, F1 = 0x13B, F2, F3, F4, F5, F6, F7, F8, F9, F10, DEL = 0x153, PGUP = 0x149, PGDN = 0x151 };
static void progress(void);
static void after_change(void) { message[0] = 0; mouse_hide(); if (nrows()) { rows(); info(); } status(); show_scene(); }
static void step(int d) {
    int k = pages[page].rows[sel], n, v; set_t *s = CUR;
    if (k == X_PRESET || k == X_CARD) {
        n = k == X_PRESET ? PRESETS : CARDS; v = k == X_PRESET ? set_preset_of(s) : set_card_of(s);
        v = v == n ? (d > 0 ? 0 : n - 1) : (v + d + n) % n; if (k == X_PRESET) set_preset(s, v); else set_card(s, v);
    } else { if (set_locked(s, k)) return; n = options[k].n; v = s->v[k] + d; if (page == 6) { if (v < 0 || v >= n) return; } else v = (v + n) % n; set_change(s, k, v); }      /* a slider stops at its ends */
    after_change();
}
static void go(int p) { page = p; sel = p ? 0 : game < 0 ? 0 : game; message[0] = 0; mouse_hide(); nav(); status(); body(); }
static void pick(int i) { int was = sel; sel = i; mouse_hide(); if (page == 0) game_list(); else { draw_row(was); draw_row(i); info(); } }
static void choose(void) { if (sel < ngames) { game = sel; go(1); show_scene(); } }
static int save(void) { int r; if (game < 0) { go(0); strcpy(message, "Choose a game first"); status(); return 0; } r = save_all(); mouse_hide(); status(); if (!r) body(); return r; }

static char path[90]; static int found, stopped; static unsigned looked;
static void search(int depth) {                      /* every folder below path[] */
    struct find_t f; size_t n = strlen(path);
    if (stopped || depth > 7) return;
    if (!(++looked & 3)) { static char s[70]; text(&font_plain, 220, 214, 200, LEFT, "", C_BG, C_CREAM); strcpy(s, path); while (text_width(&font_plain, s, -1) > 196) s[strlen(s) - 1] = 0; text(&font_plain, 220, 214, 200, LEFT, s, C_BG, C_CREAM); }
    if (_bios_keybrd(_NKEYBRD_READY) && key() == 27) { stopped = 1; return; }
    if (n + 13 > 78) return;
    strcpy(path + n, "GLIDE2X.OVL"); if (_dos_findfirst(path, _A_NORMAL | _A_RDONLY | _A_ARCH | _A_HIDDEN, &f) == 0) { int was = ngames; path[n] = 0; add_game(path); found += ngames > was; }
    strcpy(path + n, "*.*");
    if (_dos_findfirst(path, _A_SUBDIR | _A_HIDDEN | _A_SYSTEM, &f) == 0) do {
        if (!(f.attrib & _A_SUBDIR) || f.name[0] == '.') continue;
        strcpy(path + n, f.name); strcat(path, "\\"); search(depth + 1); path[n] = 0;
    } while (!stopped && _dos_findnext(&f) == 0);
    path[n] = 0;
}
static int fixed_disk(int d) {                       /* 3 = C. Leaves out floppies, CD-ROMs and network drives */
    union REGS r; r.w.ax = 0x4408; r.h.bl = (unsigned char)d; intdos(&r, &r); if (r.w.cflag & 1 || r.w.ax == 0) return 0;
    r.w.ax = 0x4409; r.h.bl = (unsigned char)d; intdos(&r, &r); return !(r.w.cflag & 1) && !(r.w.dx & 0x1000);
}
static void box(const char *title, int h) { mouse_hide(); fill(206, 156, 240, h, C_BLACK); fill(200, 150, 240, h, C_CREAM); text(&font_big, 220, 164, 210, LEFT, title, C_BG, C_CREAM); }
static void find_games(void) {
    int d; found = stopped = 0; looked = 0; box("Looking for games", 110); text(&font_plain, 220, 192, 210, LEFT, "Esc stops", C_BG, C_CREAM);
    for (d = 3; d <= 26 && !stopped; d++) if (fixed_disk(d)) { sprintf(path, "%c:\\", d + 64); search(0); }
    write_list(); body(); sprintf(message, stopped ? "Stopped. %d new" : "%d new found", found); status();
}
static void add_folder(void) {
    static char s[68]; int n = 0, k, i; box("Add a folder", 110); text(&font_plain, 220, 192, 210, LEFT, "Type its path, then Enter", C_BG, C_CREAM); s[0] = 0;
    for (;;) {
        fill(220, 214, 200, 18, C_WHITE); i = 0; while (text_width(&font_plain, s + i, -1) > 186) i++; strcpy(path, s + i); strcat(path, "_"); text(&font_plain, 224, 218, 192, LEFT, path, C_BG, C_WHITE);
        k = key(); if (k == 27) break;
        if (k == 8 && n) s[--n] = 0;
        if (k > 32 && k < 127 && n < 66) { s[n++] = (char)k; s[n] = 0; }
        if (k == 13 && n) {
            if (n > 3 && s[n - 1] == '\\') s[--n] = 0;
            if (!_fullpath(path, s, 68) || !is_dir(path)) { text(&font_plain, 220, 238, 200, LEFT, "There is no such folder", C_BRICK, C_CREAM); continue; }
            i = add_game(path); if (i >= 0) sel = i; write_list(); break;
        }
    }
    body(); status();
}
static void forget(void) { if (sel >= ngames) return; free(games[sel]); ngames--; memmove(&games[sel], &games[sel + 1], (size_t)(ngames - sel) * sizeof games[0]); if (game == sel) game = -1; else if (game > sel) game--; if (sel >= ngames && sel) sel--; write_list(); mouse_hide(); game_list(); status(); show_scene(); }
static int leave(void) {                             /* 1 = go */
    static const char *const a[3] = { "Save and exit", "Exit without saving", "Go back" }; int s = 0, i, k;
    if (!changed()) return 1;
    box("Save your changes?", 140);
    for (;;) {
        mouse_hide(); for (i = 0; i < 3; i++) { int bg = i == s ? C_GREEN : C_CREAM; fill(214, 194 + i * 24, 212, 24, bg); text(&font_bold, 224, 200 + i * 24, 190, LEFT, a[i], i == s ? C_WHITE : C_BG, bg); }
        while (!_bios_keybrd(_NKEYBRD_READY)) if (mouse_poll() && mouse_x >= 214 && mouse_x < 426 && mouse_y >= 194 && mouse_y < 266) { s = (mouse_y - 194) / 24; goto chosen; }
        k = key(); if (k == UP) s = (s + 2) % 3; if (k == DOWN) s = (s + 1) % 3; if (k == 27) { s = 2; goto chosen; }
        if (k == 'y' || k == 'Y') { s = 0; goto chosen; }
        if (k == 'n' || k == 'N') { s = 1; goto chosen; }
        if (k != 13) continue;
    chosen:
        if (s == 0) { if (save_all()) return 1; everything(); return 0; }
        if (s == 1) return 1;
        everything(); return 0;
    }
}
static int turn(int d) { const int *l = pages[page].story; int n = 0, i = 0; while (l[n] != X_END) { if (l[n] == story) i = n; n++; } return l[(i + d + n) % n]; }
static void defaults(void) { set_t *s = CUR, n = *s; int k; for (k = 0; k <= K_STATS; k++) n.v[k] = 0; n.v[K_SPEED] = n.v[K_GRAPHICS] = 0; *s = n; after_change(); if (page == 7) body(); }

/* 1 = the program ends */
static int press(int k) {
    int n;
    if (full) { if (k == F5 || k == 27) { full = 0; plain = 0; everything(); } if (k == ' ') { plain = !plain; mouse_hide(); text(&font_bold, 216, 462, 208, CENTRE, plain ? "Everything off" : "Your settings", C_HOT, C_BG); show_scene(); } return 0; }
    if (story >= 0) { if (k == F1 || k == 27) { story = -1; everything(); } if (k == LEFT_ || k == RIGHT_) { story = turn(k == LEFT_ ? -1 : 1); mouse_hide(); draw_story(); } return 0; }
    n = page ? nrows() : ngames;
    switch (k) {
    case F1: if (topic() >= 0) { story = topic(); everything(); } break;
    case F2: if (!page) find_games(); break;
    case F4: if (!page) add_folder(); break;
    case DEL: if (!page) forget(); break;
    case F5: full = 1; everything(); break;
    case F9: defaults(); break;
    case F10: save(); break;
    case F3: case 27: return leave();
    case PGDN: case 9: go((page + 1) % 8); break;
    case PGUP: go((page + 7) % 8); break;
    case UP: if (n) pick((sel + n - 1) % n); break;
    case DOWN: if (n) pick((sel + 1) % n); break;
    case LEFT_: if (page && n) step(-1); break;
    case RIGHT_: case ' ': if (page && n) step(1); break;
    case 13: if (page && n) step(1); else if (!page) choose(); break;
    case 'z': case 'Z': if (has_picture()) { zoom = !zoom; mouse_hide(); text(&font_plain, 184, 398, 100, LEFT, zoom ? "Z  Whole picture" : "Z  Zoom in", C_SOFT, C_BG); picture(); } break;
    default: if (k >= '1' && k <= '8') go(k - '1');
    }
    return 0;
}
static int in(int x, int y, int w, int h) { return mouse_x >= x && mouse_x < x + w && mouse_y >= y && mouse_y < y + h; }
static void drag(int i) {                            /* the bar follows the pointer until the button is let go */
    int k = pages[6].rows[i], n = options[k].n - 1, v; if (i != sel) pick(i);
    do {
        v = (int)((((long)mouse_x - BAR_X) * n * 2 + BAR_W) / (2 * BAR_W)); if (mouse_x < BAR_X || v < 0) v = 0; if (v > n) v = n;
        if (CUR->v[k] != v) { set_change(CUR, k, v); after_change(); }
        mouse_poll();
    } while (mouse_held());
}
static int click(void) {
    int i;
    if (full) return press(in(424, 456, 216, 24) ? ' ' : in(0, 456, 216, 24) ? F5 : 0);
    if (story >= 0) return in(0, 446, 640, 34) ? press(mouse_x < 268 ? LEFT_ : mouse_x < 372 ? F1 : RIGHT_) : 0;
    if (in(0, 81, 160, 224)) return press('1' + (mouse_y - 81) / 28);
    if (in(184, 446, 432, 34)) return press(mouse_x < 326 ? 0 : mouse_x < 408 ? F5 : mouse_x < 480 ? F9 : mouse_x < 552 ? F10 : F3);
    if (has_picture() && in(184, 392, 224, 24)) return press(mouse_x < 296 ? 'z' : F1);
    if (page && in(184, 56, 432, ROW * nrows())) { i = (mouse_y - 56) / ROW; if (page == 6 && (mouse_y - 56) % ROW >= 25) { if (in(BAR_X - 8, 56, BAR_W + 16, 400)) drag(i); return 0; } if (i != sel) pick(i); else step(mouse_x >= 394 && mouse_x < 440 ? -1 : 1); return 0; }
    if (!page && in(184, 74, 440, 22 * LIST)) { i = top + (mouse_y - 74) / 22; if (i < ngames) { if (i == sel) choose(); else pick(i); } return 0; }
    if (!page && in(184, 392, 200, 18)) return press(F2);
    if (!page && in(184, 410, 200, 18)) return press(F4);
    if (!page && in(400, 392, 200, 18)) return press(DEL);
    return 0;
}
static void progress(void) {                         /* a thin line under the picture while a slow PC works on it */
    static int last = 100; int p = scene_progress(), w = full ? 448 : 224, x = full ? 96 : story >= 0 ? 368 : 184, y = full ? 398 : story >= 0 ? 426 : 392;
    if (!(full || story >= 0 || has_picture())) { last = 100; return; }
    if (p == last || (p < 100 && p > last && p - last < 4)) return;
    if (mouse_y < y + 2 && mouse_y + 19 > y) mouse_hide();
    fill(x, y, (int)((long)w * p / 100), 2, p == 100 ? (full ? C_BLACK : C_BG) : C_GOLD); if (p < last && p < 100) fill(x + (int)((long)w * p / 100), y, w - (int)((long)w * p / 100), 2, full ? C_BLACK : C_LINE);
    last = p;
}

static void usage(void) { puts("GlideMinder " VERSION ": settings for the Glide ISA card.\n\nGLIDMIND [folder] [/16] [/8] [/4]\n\n  folder       a game's folder, to go straight to its settings\n  /16 /8 /4    use at most this many bits of colour, if the screen looks wrong"); }
int main(int argc, char **argv) {
    int i, most = 24, start = -1, done = 0; const char *want = NULL;
    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "/16")) most = 16; else if (!strcmp(argv[i], "/8")) most = 8; else if (!strcmp(argv[i], "/4")) most = 4;
        else if (argv[i][0] == '/') { usage(); return 0; } else want = argv[i];
    }
    strcpy(ini, argv[0]); { char *p = strrchr(ini, '\\'); strcpy(p ? p + 1 : ini, "GLIDMIND.INI"); }
    set_default(&nogame); read_list();
    if (want) { if (!_fullpath(path, want, 68) || !is_dir(path) || (start = add_game(path)) < 0) { printf("There is no folder %s\n", want); return 1; } write_list(); }
    if (!scene_open()) { puts("Not enough memory: this needs about 450 KB of the first 640."); return 1; }
    if (!video_open(most)) { puts("This needs a VGA."); return 1; }
    have_mouse = mouse_open();
    if (start >= 0) { game = sel = start; page = 1; sel = 0; } else page = 0;
    everything();
    while (!done) {
        int y, pressed = mouse_poll();
        if (pressed) done = click();
        else if (_bios_keybrd(_NKEYBRD_READY)) done = press(key());
        else if ((y = scene_work()) != -1) { if (y >= 0) picture_line(y); progress(); }
        else progress();
    }
    video_close();
    return 0;
}
