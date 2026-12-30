/* Glide ISA Properties: the card's settings for Windows 95, 98 and Me, in the manner of a graphics driver of the time. No card needed. */
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "icons.h"
#include "logo.h"
#include "glide_stream.h"
#include "model.h"
#include "scene.h"
#include "topics.h"

#define VERSION "0.1"
#define APP "Glide ISA Properties"
#define WM_TRAY (WM_USER + 1)
enum { PG_QUALITY, PG_COLOUR, PG_FX, PG_OTHER, PG_BRIGHT, PG_STATS, PG_CARD, PG_OVER, PG_GAMES, PG_ABOUT, PAGES };
static const char *const page_name[PAGES] = { "3D Quality", "Colour", "Voodoo 5 Effects", "Other Cards", "Brightness", "Statistics", "Card Options", "Overclocking", "Game Profiles", "About" };
static const int learn[PAGES][6] = { { T_AA, T_SCALE, T_FILTER, T_SHARP, T_PRESET, -1 }, { T_COLOR, T_AUTH, T_DITHER, T_OUT, T_NVIDIA, -1 }, { T_TBUF, T_BLUR, T_DOF, T_V5, -1 }, { T_LOOK, T_VIB, T_BLOOM, T_STYLE, -1 }, { T_GAMMA, -1 }, { T_STATS, -1 }, { -1 }, { -1 }, { -1 }, { -1 } };
#define HAS_PICTURE(p) (learn[p][0] >= 0)

/* ------------------------------------------------------------------ what is on each page */
enum { LABEL, GROUP, RADIO, CHECK, COMBO, SLIDER, PUSH, SPEED };      /* SPEED: drawn here. val 0 = the speed and its risk, above a slider. 1 = the coloured bar below it */
enum { X_NONE = -1, X_PRESET = 100, X_CARD, X_OWNGAMMA, X_GAMMA, X_TRAY, X_ADD, X_REMOVE, X_SHARED, X_CURVE, X_TEXT };
typedef struct { signed char page, kind; short x, y, w, h, key, val; const char *text; } ctl_t;
#define A 10
#define B 176
static const ctl_t ctl[] = {
    { PG_QUALITY, LABEL, A, 0, 150, 13, X_NONE, 0, "Preset:" }, { PG_QUALITY, COMBO, A, 15, 154, 120, X_PRESET, 0, 0 }, { PG_QUALITY, LABEL, A, 45, 150, 13, K_FILTER, 0, "Texture filtering:" }, { PG_QUALITY, COMBO, A, 60, 154, 120, K_FILTER, 0, 0 },
    { PG_QUALITY, GROUP, A, 90, 154, 68, X_NONE, 0, "Texture sharpness" }, { PG_QUALITY, SLIDER, A + 6, 105, 142, 26, K_SHARP, 3, 0 }, { PG_QUALITY, LABEL, A + 10, 136, 50, 13, K_SHARP, 0, "Normal" }, { PG_QUALITY, LABEL, A + 92, 136, 52, 13, K_SHARP, 2, "Sharpest" },
    { PG_QUALITY, GROUP, B, 0, 154, 90, X_NONE, 0, "Antialiasing" }, { PG_QUALITY, RADIO, B + 10, 15, 138, 16, K_AA, 0, 0 }, { PG_QUALITY, RADIO, B + 10, 33, 138, 16, K_AA, 1, 0 }, { PG_QUALITY, RADIO, B + 10, 51, 138, 16, K_AA, 2, 0 }, { PG_QUALITY, RADIO, B + 10, 69, 138, 16, K_AA, 3, 0 },
    { PG_QUALITY, GROUP, B, 98, 154, 60, X_NONE, 0, "Drawing resolution" }, { PG_QUALITY, RADIO, B + 10, 115, 138, 16, K_SCALE, 0, 0 }, { PG_QUALITY, RADIO, B + 10, 134, 138, 16, K_SCALE, 1, 0 },
    { PG_COLOUR, GROUP, A, 0, 154, 42, X_NONE, 0, "Authentic Voodoo mode" }, { PG_COLOUR, CHECK, A + 10, 17, 138, 16, K_AUTH, 1, "Look like a real card" }, { PG_COLOUR, GROUP, A, 52, 154, 60, X_NONE, 0, "Colour depth" }, { PG_COLOUR, RADIO, A + 10, 69, 138, 16, K_COLOR, 0, 0 }, { PG_COLOUR, RADIO, A + 10, 88, 138, 16, K_COLOR, 1, 0 },
    { PG_COLOUR, CHECK, B, 4, 154, 16, K_DITHER, 1, "Dither 16-bit colour" }, { PG_COLOUR, GROUP, B, 32, 154, 80, X_NONE, 0, "Output filter" }, { PG_COLOUR, RADIO, B + 10, 49, 138, 16, K_OUT, 0, 0 }, { PG_COLOUR, RADIO, B + 10, 68, 138, 16, K_OUT, 1, 0 }, { PG_COLOUR, RADIO, B + 10, 87, 138, 16, K_OUT, 2, 0 },
    { PG_FX, GROUP, A, 0, 154, 68, X_NONE, 0, "Motion blur" }, { PG_FX, SLIDER, A + 6, 15, 142, 26, K_BLUR, 3, 0 }, { PG_FX, LABEL, A + 10, 46, 50, 13, K_BLUR, 0, "Off" }, { PG_FX, LABEL, A + 92, 46, 52, 13, K_BLUR, 2, "High" },
    { PG_FX, GROUP, B, 0, 154, 68, X_NONE, 0, "Depth of field" }, { PG_FX, SLIDER, B + 6, 15, 142, 26, K_DOF, 3, 0 }, { PG_FX, LABEL, B + 10, 46, 50, 13, K_DOF, 0, "Off" }, { PG_FX, LABEL, B + 92, 46, 52, 13, K_DOF, 2, "High" },
    { PG_OTHER, LABEL, A, 0, 150, 13, X_NONE, 0, "Look like this card:" }, { PG_OTHER, COMBO, A, 15, 154, 160, X_CARD, 0, 0 }, { PG_OTHER, GROUP, A, 47, 154, 68, X_NONE, 0, "NVIDIA: Digital Vibrance" }, { PG_OTHER, SLIDER, A + 6, 62, 142, 26, K_VIB, 3, 0 }, { PG_OTHER, LABEL, A + 10, 93, 50, 13, K_VIB, 0, "Off" }, { PG_OTHER, LABEL, A + 92, 93, 52, 13, K_VIB, 2, "High" },
    { PG_OTHER, LABEL, B, 0, 150, 13, K_STYLE, 0, "Picture style:" }, { PG_OTHER, COMBO, B, 15, 154, 120, K_STYLE, 0, 0 }, { PG_OTHER, GROUP, B, 47, 154, 68, X_NONE, 0, "Bloom" }, { PG_OTHER, SLIDER, B + 6, 62, 142, 26, K_BLOOM, 3, 0 }, { PG_OTHER, LABEL, B + 10, 93, 50, 13, K_BLOOM, 0, "Off" }, { PG_OTHER, LABEL, B + 92, 93, 52, 13, K_BLOOM, 2, "High" },
    { PG_BRIGHT, PUSH, A + 6, 4, 134, 134, X_CURVE, 0, 0 }, { PG_BRIGHT, CHECK, B, 4, 154, 16, X_OWNGAMMA, 1, "Use the game's brightness" }, { PG_BRIGHT, GROUP, B, 32, 154, 68, X_NONE, 0, "Gamma" }, { PG_BRIGHT, SLIDER, B + 6, 47, 142, 26, X_GAMMA, 10, 0 }, { PG_BRIGHT, LABEL, B + 10, 78, 50, 13, X_GAMMA, 0, "1.0" }, { PG_BRIGHT, LABEL, B + 92, 78, 52, 13, X_GAMMA, 2, "2.0" },
    { PG_STATS, GROUP, A, 0, 154, 80, X_NONE, 0, "Show while playing" }, { PG_STATS, RADIO, A + 10, 17, 138, 16, K_STATS, 0, 0 }, { PG_STATS, RADIO, A + 10, 36, 138, 16, K_STATS, 1, 0 }, { PG_STATS, RADIO, A + 10, 55, 138, 16, K_STATS, 2, 0 }, { PG_STATS, LABEL, B, 4, 154, 52, X_NONE, 0, "The figures appear in the top left corner of the game. They are not in this picture." },
    { PG_CARD, LABEL, A, 4, 126, 13, K_PORT, 0, "Port:" }, { PG_CARD, COMBO, A + 136, 0, 180, 120, K_PORT, 0, 0 }, { PG_CARD, LABEL, A, 34, 126, 13, K_BOARD, 0, "Tell games it is a:" }, { PG_CARD, COMBO, A + 136, 30, 180, 120, K_BOARD, 0, 0 }, { PG_CARD, LABEL, A, 64, 126, 13, K_TMUS, 0, "Texture units:" }, { PG_CARD, COMBO, A + 136, 60, 180, 120, K_TMUS, 0, 0 },
    { PG_CARD, LABEL, A, 94, 126, 13, K_WAIT, 0, "Wait for the Pi:" }, { PG_CARD, COMBO, A + 136, 90, 180, 120, K_WAIT, 0, 0 }, { PG_CARD, LABEL, A, 124, 126, 13, K_INTRO, 0, "Start-up animation:" }, { PG_CARD, COMBO, A + 136, 120, 180, 120, K_INTRO, 0, 0 }, { PG_CARD, CHECK, A, 152, 400, 16, K_READBACK, 0, "Let games read the picture back" }, { PG_CARD, CHECK, A, 172, 400, 16, K_LOG, 1, "Write speed figures to GLIDEISA.LOG when a game closes" }, { PG_CARD, CHECK, A, 192, 400, 16, X_TRAY, 1, "Show the Glide ISA icon on the taskbar, and start it with Windows" },
    { PG_CARD, LABEL, A, 222, 500, 52, X_NONE, 0, "The port must match the jumper on the card. Choose one texture unit, or stop games reading the picture back, only for a game that misbehaves or is slow." },
    { PG_OVER, GROUP, A, 0, 262, 92, X_NONE, 0, "The Raspberry Pi's processor" }, { PG_OVER, SPEED, A + 10, 15, 242, 14, K_SPEED, 0, 0 }, { PG_OVER, SLIDER, A + 6, 30, 250, 27, K_SPEED, 12, 0 }, { PG_OVER, SPEED, A + 6, 59, 250, 26, K_SPEED, 1, 0 },
    { PG_OVER, GROUP, A + 278, 0, 262, 92, X_NONE, 0, "The Raspberry Pi's graphics" }, { PG_OVER, SPEED, A + 278 + 10, 15, 242, 14, K_GRAPHICS, 0, 0 }, { PG_OVER, SLIDER, A + 278 + 6, 30, 250, 27, K_GRAPHICS, 4, 0 }, { PG_OVER, SPEED, A + 278 + 6, 59, 250, 26, K_GRAPHICS, 1, 0 },
    { PG_OVER, GROUP, A, 98, 540, 58, X_NONE, 0, 0 }, { PG_OVER, LABEL, A + 10, 114, 520, 39, X_TEXT, 0, 0 }, { PG_OVER, GROUP, A, 162, 540, 58, X_NONE, 1, 0 }, { PG_OVER, LABEL, A + 10, 178, 520, 39, X_TEXT, 1, 0 }, { PG_OVER, GROUP, A, 226, 540, 70, X_NONE, 2, 0 }, { PG_OVER, LABEL, A + 10, 242, 520, 52, X_TEXT, 3, 0 },
    { PG_GAMES, LABEL, A, 0, 540, 13, X_NONE, 0, "Choose what the other pages change. A game with settings of its own ignores the ones for all games." }, { PG_GAMES, PUSH, A, 212, 90, 23, X_ADD, 0, "&Add a Game..." }, { PG_GAMES, PUSH, A + 98, 212, 90, 23, X_REMOVE, 0, "&Remove" }, { PG_GAMES, PUSH, A + 196, 212, 160, 23, X_SHARED, 0, "&Use Settings for All Games" },
    { PG_GAMES, LABEL, A, 246, 540, 40, X_NONE, 0, "Settings for one game are saved in its folder as GLIDEISA.CFG, the same file the DOS program uses. The game's folder also needs our glide2x.dll." },
    { PG_ABOUT, LABEL, A, 130, 80, 13, X_NONE, 0, "Card:" }, { PG_ABOUT, LABEL, A + 84, 130, 190, 13, X_NONE, 0, "Glide ISA, rev A" }, { PG_ABOUT, LABEL, A, 148, 80, 13, X_NONE, 0, "This program:" }, { PG_ABOUT, LABEL, A + 84, 148, 190, 13, X_NONE, 0, VERSION }, { PG_ABOUT, LABEL, A, 166, 80, 13, X_NONE, 0, "Works with:" }, { PG_ABOUT, LABEL, A + 84, 166, 190, 26, X_NONE, 0, "Driver 0.19 and later, with glide_pi 0.16" },
    { PG_ABOUT, LABEL, 300, 130, 250, 52, X_NONE, 0, "A 3D card for PCs with only ISA slots. It speaks Glide, the language of the 3dfx Voodoo, and a Raspberry Pi draws the picture." }, { PG_ABOUT, LABEL, 300, 186, 250, 13, X_NONE, 0, "Nostalgia by Peter Bridger" },
    { PG_ABOUT, LABEL, A, 226, 540, 40, X_NONE, 0, "3dfx, Voodoo and Glide were trademarks of 3dfx Interactive, Inc. Other names belong to their owners. This card was not made by or for any of them." },
};
#define CTLS (int)(sizeof ctl / sizeof *ctl)
#define ID(i) (200 + (i))
enum { ID_TAB = 100, ID_LIST, ID_INFO, ID_PIC, ID_ZOOM, ID_GAMES, ID_LOGO, ID_APPLY, ID_RESTORE, ID_LEARN, ID_CAP, M_OPEN, M_STATS, M_EXIT, M_PRESET };

static HINSTANCE inst; static HWND win, home, tab, list, info, pic, zoom_btn, games_box, logo_wnd, apply_btn, restore_btn, learn_label, hw[CTLS]; static HFONT font, bold; static int dpi, page, topic[PAGES], zoom, tray, filling, scroll_at, scroll_max;
#define S(v) MulDiv(v, dpi, 96)

/* ------------------------------------------------------------------ games and files */
#define GAMES 60
typedef struct { char dir[MAX_PATH], name[40]; int own, own_saved; set_t now, saved; } game_t;      /* game 0 is "All games", in the Windows folder */
static game_t games[GAMES]; static int ngames = 1, game;
#define CUR (games[game].own ? &games[game].now : &games[0].now)
static char *file_in(const char *dir, const char *name) { static char p[MAX_PATH + 16]; int n = lstrlen(dir); lstrcpy(p, dir); if (n && p[n - 1] != '\\') lstrcat(p, "\\"); return lstrcat(p, name); }
static int read_file(const char *path, char *t) { DWORD n = 0; HANDLE h = CreateFile(path, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0); t[0] = 0; if (h == INVALID_HANDLE_VALUE) return 0; ReadFile(h, t, CFG_MAX, &n, 0); t[n] = 0; CloseHandle(h); return 1; }
static int write_file(const char *path, const char *t, int n) { DWORD did = 0; HANDLE h = CreateFile(path, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0); if (h == INVALID_HANDLE_VALUE) return 0; WriteFile(h, t, (DWORD)n, &did, 0); CloseHandle(h); return did == (DWORD)n; }
static int add_game(const char *dir) {
    game_t *g; int i, n; const char *p; char t[CFG_MAX + 1];
    for (i = 1; i < ngames; i++) if (!lstrcmpi(games[i].dir, dir)) return i;
    if (ngames == GAMES) return 0;
    g = &games[ngames]; memset(g, 0, sizeof *g); lstrcpyn(g->dir, dir, MAX_PATH); n = lstrlen(g->dir); if (n > 3 && g->dir[n - 1] == '\\') g->dir[n - 1] = 0;
    p = strrchr(g->dir, '\\'); lstrcpyn(g->name, p && p[1] ? p + 1 : g->dir, sizeof g->name);
    g->own = g->own_saved = read_file(file_in(g->dir, "GLIDEISA.CFG"), t); cfg_read(t, &g->now); g->saved = g->now;
    return ngames++;
}
static void load_games(void) {
    static char all[16000]; char *p, t[CFG_MAX + 1], *v;
    GetWindowsDirectory(games[0].dir, MAX_PATH); lstrcpy(games[0].name, "All games"); games[0].own = games[0].own_saved = 1;
    read_file(file_in(games[0].dir, "GLIDEISA.CFG"), t); cfg_read(t, &games[0].now); games[0].saved = games[0].now;
    GetPrivateProfileSection("Games", all, sizeof all, "GLIDEISA.INI");
    for (p = all; *p; p += lstrlen(p) + 1) if ((v = strchr(p, '=')) != 0 && v[1]) add_game(v + 1);
}
static void save_list(void) { char k[8]; int i; WritePrivateProfileString("Games", 0, 0, "GLIDEISA.INI"); for (i = 1; i < ngames; i++) { wsprintf(k, "%d", i); WritePrivateProfileString("Games", k, games[i].dir, "GLIDEISA.INI"); } }
static int dirty(void) { int i; for (i = 0; i < ngames; i++) if (games[i].own != games[i].own_saved || (games[i].own && memcmp(&games[i].now, &games[i].saved, sizeof(set_t)))) return 1; return 0; }
static int save_all(void) {
    char old[CFG_MAX + 1], out[CFG_MAX + 200], msg[MAX_PATH + 80]; int i, n, ok;
    for (i = 0; i < ngames; i++) {
        game_t *g = &games[i]; char *path;
        if (g->own == g->own_saved && (!g->own || !memcmp(&g->now, &g->saved, sizeof(set_t)))) continue;
        path = file_in(g->dir, "GLIDEISA.CFG"); read_file(path, old);
        if (g->own) { n = cfg_write(old, &g->now, out, sizeof out); ok = n >= 0 && write_file(path, out, n); }
        else {      /* the file has to go, or the game would still use it. Lines of the player's own are kept in GLIDEISA.OLD */
            set_t none; set_default(&none); n = cfg_write(old, &none, out, sizeof out); ok = 1;
            if (n > 0) { char keep[MAX_PATH + 16]; lstrcpy(keep, path); lstrcpy(keep + lstrlen(keep) - 3, "OLD"); ok = write_file(keep, old, lstrlen(old)); }
            if (ok) ok = DeleteFile(path);
        }
        if (!ok) { wsprintf(msg, "Could not save\n%s", path); MessageBox(win, msg, APP, MB_OK | MB_ICONEXCLAMATION); return 0; }
        g->saved = g->now; g->own_saved = g->own;
    }
    return 1;
}

/* ------------------------------------------------------------------ keeping the controls right */
static void show_scene(void) { const set_t *s = CUR; scene_set(set_look(s) & ~(3ul << 20), s->v[K_GAMMA] ? 9 + s->v[K_GAMMA] : 0); }
static void size_info(HWND h);
static void new_topic(void) { scroll_at = 0; size_info(info); InvalidateRect(info, 0, TRUE); }
static void set_topic(int t) { int i; for (i = 0; learn[page][i] >= 0; i++) if (learn[page][i] == t && topic[page] != i) { topic[page] = i; SendMessage(list, LB_SETCURSEL, (WPARAM)i, 0); new_topic(); } }
static void fill_games(void) {
    char t[MAX_PATH + 80]; int i; SendMessage(games_box, WM_SETREDRAW, FALSE, 0); SendMessage(games_box, LB_RESETCONTENT, 0, 0);
    for (i = 0; i < ngames; i++) { wsprintf(t, "%s\t%s\t%s", games[i].name, i ? games[i].dir : "Unless listed below", i ? games[i].own ? "Its own" : "As all games" : ""); SendMessage(games_box, LB_ADDSTRING, 0, (LPARAM)t); }
    SendMessage(games_box, LB_SETCURSEL, (WPARAM)game, 0); SendMessage(games_box, WM_SETREDRAW, TRUE, 0); InvalidateRect(games_box, 0, TRUE);
}
static void refresh(void) {
    const set_t *s = CUR; set_t e; int i; char t[MAX_PATH + 80];
    set_seen(s, &e); filling = 1;
    for (i = 0; i < CTLS; i++) {
        const ctl_t *c = &ctl[i]; int k = c->key, on = !(k >= 0 && k < KEYS && set_locked(s, k)), v = k >= 0 && k < KEYS ? e.v[k] : 0;
        if (k == X_GAMMA) on = s->v[K_GAMMA] != 0;
        if (k == X_REMOVE) on = game > 0;
        if (k == X_SHARED) on = game > 0 && games[game].own;
        if ((IsWindowEnabled(hw[i]) != 0) != on) EnableWindow(hw[i], on);
        if (c->kind == RADIO) SendMessage(hw[i], BM_SETCHECK, v == c->val, 0);
        if (c->kind == CHECK) SendMessage(hw[i], BM_SETCHECK, k == X_OWNGAMMA ? !s->v[K_GAMMA] : k == X_TRAY ? tray : v == c->val, 0);
        if (c->kind == COMBO) { int x = k == X_PRESET ? set_preset_of(s) : k == X_CARD ? set_card_of(s) : v; if (SendMessage(hw[i], CB_GETCURSEL, 0, 0) != x) SendMessage(hw[i], CB_SETCURSEL, (WPARAM)x, 0); }
        if (c->kind == SLIDER) SendMessage(hw[i], TBM_SETPOS, TRUE, k == X_GAMMA ? (s->v[K_GAMMA] ? s->v[K_GAMMA] - 1 : 3) : v);
        if (k == X_CURVE || (c->kind == SPEED && !c->val)) InvalidateRect(hw[i], 0, FALSE);
    }
    EnableWindow(apply_btn, dirty()); EnableWindow(restore_btn, page < PG_GAMES);
    wsprintf(t, "%s - %s", APP, games[game].name); SetWindowText(win, t);
    filling = 0; show_scene();
}
/* The settings about to be changed. A game that shared those for all games gets its own from here on. */
static set_t *mine(void) { game_t *g = &games[game]; if (!g->own) { g->now = games[0].now; g->own = 1; } return &g->now; }
static void changed(void) { refresh(); if (page == PG_GAMES) fill_games(); }
static void to_page(int p) {
    int i, has = HAS_PICTURE(p); page = p;
    for (i = 0; i < CTLS; i++) if (ctl[i].page != p) ShowWindow(hw[i], SW_HIDE);
    for (i = 0; i < CTLS; i++) if (ctl[i].page == p) ShowWindow(hw[i], SW_SHOWNA);
    ShowWindow(pic, has ? SW_SHOWNA : SW_HIDE); ShowWindow(zoom_btn, has ? SW_SHOWNA : SW_HIDE); ShowWindow(list, has ? SW_SHOWNA : SW_HIDE); ShowWindow(info, has ? SW_SHOWNA : SW_HIDE); ShowWindow(learn_label, has ? SW_SHOWNA : SW_HIDE);
    ShowWindow(games_box, p == PG_GAMES ? SW_SHOWNA : SW_HIDE); ShowWindow(logo_wnd, p == PG_ABOUT ? SW_SHOWNA : SW_HIDE);
    if (has) { SendMessage(list, LB_RESETCONTENT, 0, 0); for (i = 0; learn[p][i] >= 0; i++) SendMessage(list, LB_ADDSTRING, 0, (LPARAM)topics[learn[p][i]].title); SendMessage(list, LB_SETCURSEL, (WPARAM)topic[p], 0); new_topic(); }
    if (p == PG_GAMES) fill_games();
    refresh();
}

/* ------------------------------------------------------------------ the windows drawn here */
static int slider_from[2], slider_to[2];              /* where the middle of the thumb is at each end: the bar has to match */
static void paint_speed(const ctl_t *c, HDC dc, RECT r) {
    static const COLORREF ink[4] = { RGB(0, 0, 0), RGB(0, 112, 32), RGB(128, 96, 0), RGB(176, 32, 24) }, fill_[3] = { RGB(47, 168, 79), RGB(240, 192, 32), RGB(216, 58, 46) };
    int g = c->key == K_GRAPHICS, zone, i, a = slider_from[g], w = slider_to[g] - a; const short *z = speed_zone[g]; const char *risk = speed_risk(c->key, CUR->v[c->key], &zone); char t[20]; SIZE q; RECT b;
    FillRect(dc, &r, (HBRUSH)(COLOR_BTNFACE + 1)); SetBkMode(dc, TRANSPARENT); SelectObject(dc, c->val ? font : bold);
    if (!c->val) {
        wsprintf(t, "%d MHz", z[0] + CUR->v[c->key] * GS_SPEED_STEP); SetTextColor(dc, GetSysColor(COLOR_BTNTEXT)); TextOut(dc, 0, 0, t, lstrlen(t));
        GetTextExtentPoint32(dc, risk, lstrlen(risk), &q); SetTextColor(dc, ink[zone]); TextOut(dc, r.right - q.cx, 0, risk, lstrlen(risk)); return;
    }
    SetRect(&b, a - 1, 0, a + w + 1, S(9)); FrameRect(dc, &b, (HBRUSH)GetStockObject(GRAY_BRUSH)); SetTextColor(dc, GetSysColor(COLOR_BTNTEXT));
    for (i = 0; i < 4; i++) {
        int x = a + MulDiv(w, z[i] - z[0], z[3] - z[0]);
        if (i < 3) { HBRUSH h = CreateSolidBrush(fill_[i]); SetRect(&b, x, 1, a + MulDiv(w, z[i + 1] - z[0], z[3] - z[0]), S(9) - 1); FillRect(dc, &b, h); DeleteObject(h); }
        wsprintf(t, "%d", z[i]); GetTextExtentPoint32(dc, t, lstrlen(t), &q); TextOut(dc, x - q.cx / 2, S(12), t, lstrlen(t));
    }
}
static void show_dib(HDC dc, const unsigned char *bgr, int w, int h, int dw, int dh) {
    BITMAPINFO b; memset(&b, 0, sizeof b); b.bmiHeader.biSize = sizeof b.bmiHeader; b.bmiHeader.biWidth = w; b.bmiHeader.biHeight = h; b.bmiHeader.biPlanes = 1; b.bmiHeader.biBitCount = 24;
    SetStretchBltMode(dc, COLORONCOLOR); StretchDIBits(dc, 0, 0, dw, dh, 0, 0, w, h, bgr, &b, DIB_RGB_COLORS, SRCCOPY);
}
static unsigned char dib[SCENE_W * SCENE_H_ * 3];
static void paint_picture(HWND h, HDC dc) {
    int x, y, w = zoom ? SCENE_W / 4 : SCENE_W, n = zoom ? SCENE_H_ / 4 : SCENE_H_, x0 = zoom ? 100 : 0, y0 = zoom ? 38 : 0; RECT r; GetClientRect(h, &r);
    for (y = 0; y < n; y++) { const unsigned char *p = scene_row(y0 + n - 1 - y) + x0 * 3; unsigned char *d = dib + y * (w * 3); for (x = 0; x < w; x++, p += 3, d += 3) { d[0] = p[2]; d[1] = p[1]; d[2] = p[0]; } }
    show_dib(dc, dib, w, n, r.right, r.bottom);
}
static void paint_logo(HWND h, HDC dc) {
    static const unsigned char shade[5][3] = { { 51, 90, 11 }, { 234, 243, 244 }, { 74, 176, 224 }, { 143, 167, 128 }, { 63, 133, 118 } }; static unsigned char b[LOGO_W * LOGO_H * 3]; const unsigned char *p = logo; int n = 0, x, y; RECT r; HBRUSH g = CreateSolidBrush(RGB(11, 90, 51));
    while (*p) { int k = *p & 31, c = *p >> 5; p++; while (k-- && n < LOGO_W * LOGO_H) { int at = ((LOGO_H - 1 - n / LOGO_W) * LOGO_W + n % LOGO_W) * 3; b[at] = shade[c][0]; b[at + 1] = shade[c][1]; b[at + 2] = shade[c][2]; n++; } }
    GetClientRect(h, &r); FillRect(dc, &r, g); DeleteObject(g); x = (r.right - LOGO_W * 2) / 2; y = (r.bottom - LOGO_H * 2) / 2; SetViewportOrgEx(dc, x, y, 0); show_dib(dc, b, LOGO_W, LOGO_H, LOGO_W * 2, LOGO_H * 2); SetViewportOrgEx(dc, 0, 0, 0);
}
static void paint_curve(HDC dc, RECT r) {
    int w, h, i, g = CUR->v[K_GAMMA]; HPEN grid = CreatePen(PS_SOLID, 1, RGB(0, 85, 0)), line = CreatePen(PS_DOT, 1, RGB(128, 128, 128)), curve = CreatePen(PS_SOLID, 1, RGB(255, 255, 0)); HGDIOBJ old;
    DrawEdge(dc, &r, EDGE_SUNKEN, BF_RECT | BF_ADJUST); FillRect(dc, &r, (HBRUSH)GetStockObject(BLACK_BRUSH)); w = r.right - r.left - 1; h = r.bottom - r.top - 1; SetBkMode(dc, TRANSPARENT);
    old = SelectObject(dc, grid); for (i = 1; i < 4; i++) { MoveToEx(dc, r.left + w * i / 4, r.top, 0); LineTo(dc, r.left + w * i / 4, r.bottom); MoveToEx(dc, r.left, r.top + h * i / 4, 0); LineTo(dc, r.right, r.top + h * i / 4); }
    SelectObject(dc, line); MoveToEx(dc, r.left, r.top + h, 0); LineTo(dc, r.left + w, r.top);
    if (g) { SelectObject(dc, curve); MoveToEx(dc, r.left, r.top + h, 0); for (i = 1; i <= w; i++) LineTo(dc, r.left + i, r.top + h - (int)(h * pow((double)i / w, 10.0 / (9 + g)) + 0.5)); }
    SelectObject(dc, old); DeleteObject(grid); DeleteObject(line); DeleteObject(curve);
}
/* A paragraph with a bold word or two in front. Returns the y after it. dc may be measured only. */
static int paragraph(HDC dc, int x, int y, int w, const char *head, const char *s, int draw) {
    SIZE z; int at, step; TEXTMETRIC m;
    SelectObject(dc, bold); GetTextExtentPoint32(dc, head, lstrlen(head), &z); if (draw) TextOut(dc, x, y, head, lstrlen(head)); at = z.cx + S(5);
    SelectObject(dc, font); GetTextMetrics(dc, &m); step = m.tmHeight + m.tmExternalLeading;
    while (*s) {
        int n = 0, last = 0;
        for (; s[n]; n++) if (s[n + 1] == ' ' || !s[n + 1]) { GetTextExtentPoint32(dc, s, n + 1, &z); if (z.cx > w - at) break; last = n + 1; }
        if (!last && !at) last = lstrlen(s);
        if (draw && last) TextOut(dc, x + at, y, s, last);
        s += last; while (*s == ' ') s++; at = 0; y += step;
    }
    return y + S(5);
}
static int write_info(HWND h, HDC dc, int draw) {
    const topic_t *t = &topics[learn[page][topic[page]]]; RECT r; int y, w, x = S(8); GetClientRect(h, &r); w = r.right - 2 * x; y = S(5) - scroll_at;
    SetBkMode(dc, TRANSPARENT); SetTextColor(dc, GetSysColor(COLOR_WINDOWTEXT));
    y = paragraph(dc, x, y, w, "How it works", t->how, draw); y = paragraph(dc, x, y, w, "History", t->history, draw); y = paragraph(dc, x, y, w, "On this card", t->here, draw); return y + scroll_at;
}
static void size_info(HWND h) {
    HDC dc = GetDC(h); HGDIOBJ f = SelectObject(dc, font); RECT r; SCROLLINFO s; int tall = write_info(h, dc, 0); SelectObject(dc, f); ReleaseDC(h, dc);
    GetClientRect(h, &r); memset(&s, 0, sizeof s); s.cbSize = sizeof s; s.fMask = SIF_RANGE | SIF_PAGE | SIF_POS | 8 /* SIF_DISABLENOSCROLL */; s.nMax = tall - 1; s.nPage = (UINT)r.bottom; s.nPos = scroll_at; scroll_max = tall > r.bottom ? tall - r.bottom : 0; SetScrollInfo(h, SB_VERT, &s, TRUE);
}
static LRESULT CALLBACK own_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    PAINTSTRUCT p; HDC dc; HGDIOBJ f; int at;
    if (m == WM_PAINT) {
        dc = BeginPaint(h, &p); f = SelectObject(dc, font);
        if (h == pic) paint_picture(h, dc); else if (h == logo_wnd) paint_logo(h, dc); else if (h == info && HAS_PICTURE(page)) write_info(h, dc, 1);
        SelectObject(dc, f); EndPaint(h, &p); return 0;
    }
    if (m == WM_ERASEBKGND && h != info) return 1;
    if (m == WM_VSCROLL && h == info) {
        at = scroll_at; switch (LOWORD(w)) { case SB_LINEUP: at -= S(13); break; case SB_LINEDOWN: at += S(13); break; case SB_PAGEUP: at -= S(80); break; case SB_PAGEDOWN: at += S(80); break; case SB_THUMBTRACK: case SB_THUMBPOSITION: at = (short)HIWORD(w); break; }
        at = at < 0 ? 0 : at > scroll_max ? scroll_max : at; if (at != scroll_at) { ScrollWindow(h, 0, scroll_at - at, 0, 0); scroll_at = at; UpdateWindow(h); } return 0;
    }
    if (m == 0x020A /* WM_MOUSEWHEEL */ && h == info) { SendMessage(h, WM_VSCROLL, (short)HIWORD(w) > 0 ? SB_PAGEUP : SB_PAGEDOWN, 0); return 0; }
    return DefWindowProc(h, m, w, l);
}

/* ------------------------------------------------------------------ the icon by the clock */
static void tray_icon(int show) {
    NOTIFYICONDATA n; memset(&n, 0, sizeof n); n.cbSize = sizeof n; n.hWnd = win; n.uID = 1; n.uFlags = NIF_ICON | NIF_TIP | NIF_MESSAGE; n.uCallbackMessage = WM_TRAY; n.hIcon = (HICON)LoadImage(inst, MAKEINTRESOURCE(1), IMAGE_ICON, 16, 16, 0); lstrcpy(n.szTip, "Glide ISA");
    Shell_NotifyIcon(show ? NIM_ADD : NIM_DELETE, &n);
}
#define RUN "Software\\Microsoft\\Windows\\CurrentVersion\\Run"
static void set_tray(int on) {
    HKEY k; char p[MAX_PATH + 12];
    tray = on; tray_icon(on);
    if (RegOpenKeyEx(HKEY_CURRENT_USER, RUN, 0, KEY_SET_VALUE, &k)) return;
    if (on) { p[0] = '"'; GetModuleFileName(0, p + 1, MAX_PATH); lstrcat(p, "\" /tray"); RegSetValueEx(k, "Glide ISA", 0, REG_SZ, (BYTE *)p, (DWORD)lstrlen(p) + 1); } else RegDeleteValue(k, "Glide ISA");
    RegCloseKey(k);
}
static int tray_wanted(void) { HKEY k; int r; if (RegOpenKeyEx(HKEY_CURRENT_USER, RUN, 0, KEY_READ, &k)) return 0; r = RegQueryValueEx(k, "Glide ISA", 0, 0, 0, 0) == 0; RegCloseKey(k); return r; }
static void tray_menu(void) {
    HMENU m = CreatePopupMenu(); POINT p; int i, now = set_preset_of(&games[0].now);
    AppendMenu(m, MF_STRING, M_OPEN, "&Properties..."); SetMenuDefaultItem(m, M_OPEN, FALSE); AppendMenu(m, MF_SEPARATOR, 0, 0);
    for (i = 0; i < PRESETS; i++) AppendMenu(m, MF_STRING | (i == now ? MF_CHECKED : 0), (UINT)(M_PRESET + i), preset_names[i]);
    AppendMenu(m, MF_SEPARATOR, 0, 0); AppendMenu(m, MF_STRING | (games[0].now.v[K_STATS] ? MF_CHECKED : 0), M_STATS, "On-screen &statistics"); AppendMenu(m, MF_STRING, M_EXIT, "E&xit");
    GetCursorPos(&p); SetForegroundWindow(win); TrackPopupMenu(m, TPM_RIGHTBUTTON | TPM_RIGHTALIGN | TPM_BOTTOMALIGN, p.x, p.y, 0, win, 0); PostMessage(win, WM_NULL, 0, 0); DestroyMenu(m);
}

/* ------------------------------------------------------------------ doing things */
static void leave(int save) {
    int i;
    if (save) { if (!save_all()) return; } else for (i = 0; i < ngames; i++) { games[i].now = games[i].saved; games[i].own = games[i].own_saved; }
    if (tray) { ShowWindow(win, SW_HIDE); refresh(); } else DestroyWindow(win);
}
static void restore(void) {
    static const signed char of[PG_GAMES][9] = { { K_AUTH, K_AA, K_SCALE, K_FILTER, K_SHARP, -1 }, { K_AUTH, K_COLOR, K_DITHER, K_OUT, -1 }, { K_BLUR, K_DOF, -1 }, { K_VIB, K_BLOOM, K_STYLE, -1 }, { K_GAMMA, -1 }, { K_STATS, -1 }, { K_PORT, K_BOARD, K_TMUS, K_WAIT, K_READBACK, K_LOG, K_INTRO, -1 }, { K_SPEED, K_GRAPHICS, -1 } };
    set_t *s = mine(); int i, was = s->v[K_AUTH]; for (i = 0; of[page][i] >= 0; i++) s->v[of[page][i]] = 0;
    if (was && !s->v[K_AUTH]) set_change(s, K_AUTH, 0);
    changed();
}
static void add_dialog(void) {
    static char f[MAX_PATH]; OPENFILENAME o; char *p; memset(&o, 0, sizeof o); f[0] = 0; o.lStructSize = 76 /* as Windows 95 knows it */; o.hwndOwner = win; o.lpstrFilter = "Programs\0*.exe\0All files\0*.*\0"; o.lpstrFile = f; o.nMaxFile = sizeof f; o.lpstrTitle = "Choose the game's program"; o.Flags = OFN_FILEMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR | OFN_EXPLORER;
    if (!GetOpenFileName(&o)) return;
    p = strrchr(f, '\\'); if (!p) return; p[p == f + 2 ? 1 : 0] = 0; game = add_game(f); save_list(); fill_games(); refresh();
}
static void topic_for(int key) {
    static const signed char t[KEYS] = { T_AUTH, T_AA, T_SCALE, T_FILTER, T_SHARP, T_COLOR, T_DITHER, T_OUT, T_BLUR, T_DOF, T_BLOOM, T_VIB, T_STYLE, T_GAMMA, T_STATS, -1, -1, -1, -1, -1, -1, -1, -1, -1 };
    set_topic(key == X_PRESET ? T_PRESET : key == X_CARD ? T_LOOK : key >= 0 && key < KEYS ? t[key] : -1);
}
static void command(int id, int code, HWND from) {
    int i = id - ID(0), v; const ctl_t *c;
    if (id == IDOK) { leave(1); return; }
    if (id == IDCANCEL) { leave(0); return; }
    if (id == ID_APPLY) { save_all(); refresh(); return; }
    if (id == ID_RESTORE) { restore(); return; }
    if (id == ID_ZOOM) { zoom = !zoom; SetWindowText(zoom_btn, zoom ? "Whole" : "Zoom"); InvalidateRect(pic, 0, FALSE); return; }
    if (id == ID_LIST && code == LBN_SELCHANGE) { topic[page] = (int)SendMessage(list, LB_GETCURSEL, 0, 0); new_topic(); return; }
    if (id == ID_GAMES && code == LBN_SELCHANGE) { game = (int)SendMessage(games_box, LB_GETCURSEL, 0, 0); refresh(); return; }
    if (id == M_OPEN) { ShowWindow(win, SW_SHOWNORMAL); SetForegroundWindow(win); return; }
    if (id == M_EXIT) { tray_icon(0); DestroyWindow(win); return; }
    if (id == M_STATS || (id >= M_PRESET && id < M_PRESET + PRESETS)) { if (id == M_STATS) games[0].now.v[K_STATS] = (short)(games[0].now.v[K_STATS] ? 0 : 2); else set_preset(&games[0].now, id - M_PRESET); save_all(); refresh(); return; }
    if (i < 0 || i >= CTLS || filling) return;
    c = &ctl[i];
    if (c->kind == COMBO && code == CBN_SELCHANGE) {
        v = (int)SendMessage(from, CB_GETCURSEL, 0, 0);
        if (c->key == X_PRESET) { if (v < PRESETS) set_preset(mine(), v); } else if (c->key == X_CARD) { if (v < CARDS) set_card(mine(), v); } else set_change(mine(), c->key, v);
    } else if (c->kind == RADIO && code == BN_CLICKED) { if (CUR->v[c->key] == c->val && !(c->key == K_COLOR)) { topic_for(c->key); return; } if (CUR->v[c->key] != c->val) set_change(mine(), c->key, c->val); }
    else if (c->kind == CHECK && code == BN_CLICKED) { if (c->key == X_TRAY) set_tray(!tray); else if (c->key == X_OWNGAMMA) { set_t *s = mine(); s->v[K_GAMMA] = (short)(s->v[K_GAMMA] ? 0 : 4); } else { set_t *s = mine(); set_change(s, c->key, !s->v[c->key]); } }
    else if (c->kind == PUSH && code == BN_CLICKED) {
        if (c->key == X_ADD) add_dialog();
        if (c->key == X_REMOVE && game) { memmove(&games[game], &games[game + 1], (size_t)(ngames - game - 1) * sizeof games[0]); ngames--; game = 0; save_list(); }
        if (c->key == X_SHARED && game) games[game].own = 0;
    } else return;
    topic_for(c->key); changed();
}
static void slid(HWND h) {
    int i; for (i = 0; i < CTLS; i++) if (hw[i] == h && ctl[i].kind == SLIDER) {
        int v = (int)SendMessage(h, TBM_GETPOS, 0, 0), k = ctl[i].key; if (k == X_GAMMA) { k = K_GAMMA; v++; }
        if (CUR->v[k] != v) { set_change(mine(), k, v); topic_for(k); changed(); }
        return; }
}
static HWND make(const char *cls, const char *t, DWORD style, DWORD ex, int x, int y, int w, int h, int id) { HWND c = CreateWindowEx(ex, cls, t, style | WS_CHILD, S(x), S(y), S(w), S(h), home, (HMENU)id, inst, 0); SendMessage(c, WM_SETFONT, (WPARAM)font, 0); return c; }
static HIMAGELIST tab_icons(void) {
    HIMAGELIST l = ImageList_Create(16, 16, ILC_COLOR4 | ILC_MASK, PAGES, 0); HDC dc = GetDC(0), m = CreateCompatibleDC(dc); int i, x, y;
    for (i = 0; l && i < PAGES; i++) {
        HBITMAP b = CreateCompatibleBitmap(dc, 16, 16), was = (HBITMAP)SelectObject(m, b);
        for (y = 0; y < 16; y++) for (x = 0; x < 16; x++) { const char *c = strchr(icon_colours, icons[i][y][x]); const unsigned char *k = c ? icon_rgb[c - icon_colours] : 0; SetPixel(m, x, y, k ? RGB(k[0], k[1], k[2]) : RGB(255, 0, 255)); }
        SelectObject(m, was); ImageList_AddMasked(l, b, RGB(255, 0, 255)); DeleteObject(b);
    }
    DeleteDC(m); ReleaseDC(0, dc); return l;
}
static void create(void) {
    HWND pane;
    int i, j, top; RECT r; TC_ITEM t; static int stops[2]; LOGFONT f;
    font = (HFONT)GetStockObject(DEFAULT_GUI_FONT); GetObject(font, sizeof f, &f); f.lfWeight = FW_BOLD; bold = CreateFontIndirect(&f);
    home = win; tab = make(WC_TABCONTROL, "", WS_VISIBLE | WS_TABSTOP | WS_CLIPSIBLINGS | TCS_MULTILINE | TCS_RIGHTJUSTIFY, 0, 7, 7, 580, 382, ID_TAB);
    memset(&t, 0, sizeof t); t.mask = TCIF_TEXT | TCIF_IMAGE; SendMessage(tab, TCM_SETIMAGELIST, 0, (LPARAM)tab_icons()); for (i = 0; i < PAGES; i++) { t.iImage = i; t.pszText = (char *)page_name[i]; SendMessage(tab, TCM_INSERTITEM, (WPARAM)i, (LPARAM)&t); }
    SetRect(&r, 0, 0, S(580), S(382)); SendMessage(tab, TCM_ADJUSTRECT, FALSE, (LPARAM)&r); top = MulDiv(r.top, 96, dpi) + 7;
    /* The page: a plain window on the tabs, with all the controls in it. */
    pane = make("GlidePane", "", WS_VISIBLE, WS_EX_CONTROLPARENT, 7 + 2, top, 576, 382 + 7 - top - 3, 0); SetWindowPos(tab, pane, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE); home = pane; top = 8;
    for (i = 0; i < CTLS; i++) {
        const ctl_t *c = &ctl[i]; DWORD st = 0; const char *cls = "BUTTON", *tx = c->text;
        switch (c->kind) {
        case LABEL: cls = "STATIC"; st = c->val == 2 ? SS_RIGHT : SS_LEFT; break; case GROUP: st = BS_GROUPBOX; break;
        case RADIO: st = BS_RADIOBUTTON | (c->val == 0 ? WS_TABSTOP | WS_GROUP : 0); tx = options[c->key].c[c->val].shown; break; case CHECK: st = BS_CHECKBOX | WS_TABSTOP | WS_GROUP; break;
        case COMBO: cls = "COMBOBOX"; st = CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP | WS_GROUP; break; case SPEED: st = BS_OWNERDRAW; break; case SLIDER: cls = TRACKBAR_CLASS; st = TBS_AUTOTICKS | WS_TABSTOP | WS_GROUP; break; case PUSH: st = (c->key == X_CURVE ? BS_OWNERDRAW : BS_PUSHBUTTON | WS_TABSTOP) | WS_GROUP; break; }
        if (c->page == PG_OVER && !tx) tx = speed_text[c->val == 3 ? 2 : c->val][c->key == X_TEXT];      /* 3: not 2, which is on the right */
        hw[i] = make(cls, tx ? tx : "", st, 0, c->x, top + c->y, c->w, c->h, ID(i));
        if (c->kind == SLIDER) SendMessage(hw[i], TBM_SETRANGE, TRUE, MAKELONG(0, c->val));
        if (c->kind == SLIDER && c->page == PG_OVER) SendMessage(hw[i], TBM_SETPAGESIZE, 0, c->val / 3);      /* the processor by 100 MHz, the graphics by 25 */
        if (c->kind == SLIDER && c->page == PG_OVER) for (j = 0; j < 2; j++) { SendMessage(hw[i], TBM_SETPOS, TRUE, j * c->val); SendMessage(hw[i], TBM_GETTHUMBRECT, 0, (LPARAM)&r); (j ? slider_to : slider_from)[c->key == K_GRAPHICS] = (r.left + r.right) / 2; }
        if (c->kind == COMBO) { const char *const *names = c->key == X_PRESET ? preset_names : card_names; int n = c->key == X_PRESET ? PRESETS + 1 : c->key == X_CARD ? CARDS + 1 : options[c->key].n; for (j = 0; j < n; j++) SendMessage(hw[i], CB_ADDSTRING, 0, (LPARAM)(c->key < KEYS ? options[c->key].c[j].shown : names[j])); }
    }
    pic = make("GlideOwn", "", 0, WS_EX_CLIENTEDGE, 341, top, SCENE_W + 4, SCENE_H_ + 4, ID_PIC); SetWindowPos(pic, 0, 0, 0, SCENE_W + 2 * GetSystemMetrics(SM_CXEDGE), SCENE_H_ + 2 * GetSystemMetrics(SM_CYEDGE), SWP_NOMOVE | SWP_NOZORDER);
    zoom_btn = make("BUTTON", "Zoom", BS_PUSHBUTTON | WS_TABSTOP | WS_GROUP, 0, 517, top + 150, 46, 18, ID_ZOOM); SetWindowPos(zoom_btn, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE); SetWindowLong(pic, GWL_STYLE, GetWindowLong(pic, GWL_STYLE) | WS_CLIPSIBLINGS);
    learn_label = make("STATIC", "Learn about:", 0, 0, 10, top + 178, 140, 13, ID_LEARN); list = make("LISTBOX", "", LBS_NOTIFY | WS_VSCROLL | WS_TABSTOP | WS_GROUP, WS_EX_CLIENTEDGE, 10, top + 193, 150, 116, ID_LIST);
    info = make("GlideOwn", "", WS_VSCROLL, WS_EX_CLIENTEDGE, 168, top + 178, 401, 130, ID_INFO);
    games_box = make("LISTBOX", "", LBS_NOTIFY | LBS_USETABSTOPS | LBS_NOINTEGRALHEIGHT | WS_VSCROLL | WS_TABSTOP | WS_GROUP, WS_EX_CLIENTEDGE, 10, top + 20, 556, 184, ID_GAMES); stops[0] = 90; stops[1] = 280; SendMessage(games_box, LB_SETTABSTOPS, 2, (LPARAM)stops);
    logo_wnd = make("GlideOwn", "", 0, WS_EX_CLIENTEDGE, 10, top, 556, 112, ID_LOGO);
    home = win;
    restore_btn = make("BUTTON", "Restore &Defaults", BS_PUSHBUTTON | WS_VISIBLE | WS_TABSTOP | WS_GROUP, 0, 7, 396, 104, 23, ID_RESTORE); make("BUTTON", "OK", BS_DEFPUSHBUTTON | WS_VISIBLE | WS_TABSTOP, 0, 350, 396, 75, 23, IDOK); make("BUTTON", "Cancel", BS_PUSHBUTTON | WS_VISIBLE | WS_TABSTOP, 0, 431, 396, 75, 23, IDCANCEL); apply_btn = make("BUTTON", "&Apply", BS_PUSHBUTTON | WS_VISIBLE | WS_TABSTOP, 0, 512, 396, 75, 23, ID_APPLY);
}
static LRESULT CALLBACK pane_proc(HWND h, UINT m, WPARAM w, LPARAM l) { return m == WM_COMMAND || m == WM_HSCROLL || m == WM_DRAWITEM ? SendMessage(win, m, w, l) : DefWindowProc(h, m, w, l); }
static LRESULT CALLBACK main_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_COMMAND: command(LOWORD(w), HIWORD(w), (HWND)l); return 0;
    case WM_HSCROLL: slid((HWND)l); return 0;
    case WM_NOTIFY: if (((NMHDR *)l)->idFrom == ID_TAB && ((NMHDR *)l)->code == (UINT)TCN_SELCHANGE) to_page((int)SendMessage(tab, TCM_GETCURSEL, 0, 0)); return 0;
    case WM_DRAWITEM: { const DRAWITEMSTRUCT *d = (DRAWITEMSTRUCT *)l; const ctl_t *c = &ctl[d->CtlID - ID(0)]; if (c->kind == SPEED) paint_speed(c, d->hDC, d->rcItem); else paint_curve(d->hDC, d->rcItem); return TRUE; }
    case WM_TRAY: if (l == WM_LBUTTONDBLCLK) command(M_OPEN, 0, 0); if (l == WM_RBUTTONUP || l == WM_LBUTTONUP) tray_menu(); return 0;
    case WM_CLOSE: leave(0); return 0;
    case WM_DESTROY: if (tray) tray_icon(0); PostQuitMessage(0); return 0;
    }
    return DefWindowProc(h, m, w, l);
}
/* The preview: worked on when there is nothing else to do. It moves if the PC can draw it in a tenth of a second or so. */
static int idle(void) {                              /* 1 = more to do now */
    static DWORD began, worked; DWORD t = GetTickCount(); int r = 0, did = 0;
    if (!IsWindowVisible(win) || IsIconic(win) || !HAS_PICTURE(page)) return 0;
    while (GetTickCount() - t < 10 && (r = scene_work()) != -1) did = 1;
    if (did) worked += GetTickCount() - t + 1;
    if (r != -1) { if (scene_progress() < 90 && r >= 0) InvalidateRect(pic, 0, FALSE); return 1; }
    if (worked) { InvalidateRect(pic, 0, FALSE); UpdateWindow(pic); if (worked > 160) began = 0; else if (!began) began = t; worked = 0; }
    if (began && t - began >= 90) { began = t; scene_step(); return 1; }
    return 0;
}
int PASCAL WinMain(HINSTANCE h, HINSTANCE prev, LPSTR args, int show) {
    WNDCLASS c; MSG m; HDC dc; RECT r; HWND other; int hidden = strstr(args, "/tray") != 0, start = -1; const char *p;
    (void)prev; inst = h;
    if ((other = FindWindow("GlideSettings", 0)) != 0) { if (!hidden) PostMessage(other, WM_COMMAND, M_OPEN, 0); return 0; }
    if ((p = strstr(args, "/page:")) != 0) start = p[6] - '1';
    InitCommonControls(); if (!scene_open()) return 1;
    memset(&c, 0, sizeof c); c.lpfnWndProc = main_proc; c.hInstance = h; c.hIcon = LoadIcon(h, MAKEINTRESOURCE(1)); c.hCursor = LoadCursor(0, IDC_ARROW); c.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1); c.lpszClassName = "GlideSettings"; RegisterClass(&c);
    c.lpfnWndProc = pane_proc; c.hIcon = 0; c.lpszClassName = "GlidePane"; RegisterClass(&c);
    c.lpfnWndProc = own_proc; c.hIcon = 0; c.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1); c.lpszClassName = "GlideOwn"; RegisterClass(&c);
    dc = GetDC(0); dpi = GetDeviceCaps(dc, LOGPIXELSY); ReleaseDC(0, dc);
    SetRect(&r, 0, 0, S(594), S(426)); AdjustWindowRect(&r, WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, FALSE); r.right -= r.left; r.bottom -= r.top;
    { RECT a; SystemParametersInfo(SPI_GETWORKAREA, 0, &a, 0); r.left = a.left + (a.right - a.left - r.right) / 2; r.top = a.top + (a.bottom - a.top - r.bottom) / 2; if (r.left < 0) r.left = 0; if (r.top < 0) r.top = 0; }
    win = CreateWindow("GlideSettings", APP, WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN, r.left, r.top, r.right, r.bottom, 0, 0, h, 0);
    load_games(); create();
    if (start >= 0 && start < PAGES) SendMessage(tab, TCM_SETCURSEL, (WPARAM)start, 0); else start = 0;
    to_page(start); tray = tray_wanted(); refresh(); if (tray) tray_icon(1);
    if (!(hidden && tray)) ShowWindow(win, show);
    for (;;) {
        while (PeekMessage(&m, 0, 0, 0, PM_REMOVE)) { if (m.message == WM_QUIT) return (int)m.wParam; if (!IsDialogMessage(win, &m)) { TranslateMessage(&m); DispatchMessage(&m); } }
        if (!idle()) MsgWaitForMultipleObjects(0, 0, FALSE, IsWindowVisible(win) && HAS_PICTURE(page) ? 30 : INFINITE, QS_ALLINPUT);
    }
}
