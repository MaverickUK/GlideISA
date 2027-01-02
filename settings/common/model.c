#include "model.h"
#include "glide_stream.h"
#include <string.h>

static const choice_t onoff[] = { { "Off", "0" }, { "On", "1" } }, offon[] = { { "On", "1" }, { "Off", "0" } }, level[] = { { "Off", "0" }, { "Low", "1" }, { "Medium", "2" }, { "High", "3" } },
    aa[] = { { "Off", "0" }, { "FXAA filter", "FXAA" }, { "4x multisampling", "MSAA" }, { "4x T-Buffer", "TBUFFER" } }, scale[] = { { "The game's own", "1" }, { "800 x 600", "800" }, { "1024 x 768", "1024" }, { "Double", "2" } },
    filter[] = { { "Game's choice", "GAME" }, { "Sharp pixels", "POINT" }, { "Bilinear", "BILINEAR" }, { "Trilinear", "TRILINEAR" } }, sharp[] = { { "Normal", "0" }, { "Sharper", "1" }, { "Sharp", "2" }, { "Sharpest", "3" } },
    color[] = { { "32-bit", "32" }, { "16-bit", "16" } }, outf[] = { { "None", "0" }, { "Voodoo 1 and 2", "1" }, { "Voodoo 3 (22-bit)", "2" } },
    style[] = { { "Normal", "NORMAL" }, { "Black and white", "MONO" }, { "Green monitor", "GREEN" }, { "Amber monitor", "AMBER" }, { "Cel shaded", "CEL" }, { "VGA, 256 colours", "VGA" }, { "EGA, 16 colours", "EGA" }, { "CGA, 4 colours", "CGA" } },
    gamma_[] = { { "Game's choice", "0" }, { "1.0", "1.0" }, { "1.1", "1.1" }, { "1.2", "1.2" }, { "1.3", "1.3" }, { "1.4", "1.4" }, { "1.5", "1.5" }, { "1.6", "1.6" }, { "1.7", "1.7" }, { "1.8", "1.8" }, { "1.9", "1.9" }, { "2.0", "2.0" } },
    stats[] = { { "Nothing", "0" }, { "Frame rate", "1" }, { "Everything", "2" } }, port[] = { { "Find it", "0" }, { "300", "300" }, { "320", "320" }, { "340", "340" }, { "240", "240" } },
    board[] = { { "Voodoo Graphics", "SST1" }, { "Voodoo Rush", "RUSH" } }, tmus[] = { { "2, as Voodoo 2", "2" }, { "1, as Voodoo 1", "1" } },
    wait_[] = { { "20 seconds", "20" }, { "10 seconds", "10" }, { "30 seconds", "30" }, { "60 seconds", "60" } },
    intro[] = { { "For every game", "ON" }, { "For the first game only", "FIRST" }, { "Off", "OFF" } },
    speed[] = { { "Normal (1000 MHz)", "NORMAL" }, { "1025 MHz", "1025" }, { "1050 MHz", "1050" }, { "1075 MHz", "1075" }, { "1100 MHz", "1100" }, { "1125 MHz", "1125" }, { "1150 MHz", "1150" }, { "1175 MHz", "1175" }, { "1200 MHz", "1200" }, { "1225 MHz", "1225" }, { "1250 MHz", "1250" }, { "1275 MHz", "1275" }, { "1300 MHz", "1300" } },
    graphics[] = { { "Normal (300 MHz)", "NORMAL" }, { "325 MHz", "325" }, { "350 MHz", "350" }, { "375 MHz", "375" }, { "400 MHz", "400" } };
#define C(x) (int)(sizeof x / sizeof *x), x
/* The first choice is the default, and is not written to the file. */
const option_t options[KEYS] = {
    { "Authentic Voodoo mode", "AUTHENTIC", C(onoff), 0 }, { "Antialiasing", "AA", C(aa), 0 }, { "Drawing resolution", "SCALE", C(scale), 0 }, { "Texture filtering", "FILTER", C(filter), 0 }, { "Texture sharpness", "SHARP", C(sharp), 0 },
    { "Colour depth", "COLOR", C(color), 0 }, { "Dithering", "DITHER", C(onoff), 0 }, { "Output filter", "OUTFILTER", C(outf), 0 }, { "Motion blur", "BLUR", C(level), 0 }, { "Depth of field", "DOF", C(level), 0 },
    { "Bloom", "BLOOM", C(level), 0 }, { "Digital vibrance", "VIBRANCE", C(level), 0 }, { "Picture style", "STYLE", C(style), 0 },
    { "Brightness", "GAMMA", C(gamma_), "Used instead of the brightness the game asks for. 1.0 is as it is, higher is brighter." },
    { "Statistics", "STATS", C(stats), "Shows figures in the corner while you play. \"Everything\" adds the ISA bus, triangles, and how busy and how warm the Pi is." },
    { "Port", "PORT", C(port), "Where the card is. It must match the jumper on the card. \"Find it\" tries all four." },
    { "Tell games it is a", "BOARD", C(board), "What the game is told it has found. Tomb Raider's later patch needs Voodoo Rush." },
    { "Texture units", "TMUS", C(tmus), "Choose 1 only for a game that misbehaves with two. A Voodoo Rush always has one." },
    { "Wait for the Pi", "WAIT", C(wait_), "How long a game waits for the Pi to start up." },
    { "Read picture back", "READBACK", C(offon), "Turn off for a game that keeps reading the screen and becomes slow. Those reads are then black." },
    { "Speed log", "LOG", C(onoff), "Writes speed figures to GLIDEISA.LOG when the game closes. Errors are always written." },
    { "Start-up animation", "INTRO", C(intro), "The Glide ISA logo, drawn by the Pi when a game starts. The game's first picture waits for it, about 3 seconds. \"First game\" means once each time the PC is switched on." },
    { "Pi's processor", "PISPEED", C(speed), 0 }, { "Pi's graphics", "PIGRAPHICS", C(graphics), 0 } };
const char *const speed_text[3][2] = {
    { "What it does", "The processor helps busy scenes most: in Quake, 3 to 9 percent at 1100 MHz and 11 to 16 at 1200. The graphics help when several effects are on. The ISA bus and the PC itself are not changed." },
    { "Side effects", "The Pi runs warmer and takes more power from the PC. An overclocked part can freeze or draw wrongly, so a game may stop. Not every Pi can run in the yellow or red." },
    { "Protection built in", "The Pi always starts at normal speed, so this cannot stop the card from working. It checks itself before a game runs fast, and slows down when hot. If the voltage drops, a check fails or it freezes, it goes back to normal until the PC has been switched off and on." } };
const short speed_zone[2][4] = { { GS_CPU_NORMAL, 1100, 1200, GS_CPU_MAX }, { GS_GRAPHICS_NORMAL, 325, 350, GS_GRAPHICS_MAX } };
static const char *const risks[4] = { "Normal", "Low risk", "Some risk", "High risk: may freeze" };
const char *speed_risk(int k, int v, int *zone) {
    const short *z = speed_zone[k == K_GRAPHICS]; int mhz = z[0] + v * GS_SPEED_STEP, i = 0;
    while (i < 3 && mhz > z[i]) i++;
    *zone = i; return risks[i];
}

const char *const preset_names[PRESETS + 1] = { "Standard", "Authentic", "Enhanced", "Maximum", "Custom" };
const char *const card_names[CARDS + 1] = { "This card", "Voodoo Graphics, 1996", "Matrox Mystique, 1996", "Voodoo 3, 1999", "RIVA TNT2 in 32-bit, 1999", "Voodoo 5 5500, 2000", "GeForce3, 2001", "Custom" };
/*                                                        auth aa scale filter sharp color dither out, and the rest off */
static const signed char presets[PRESETS][8] = { { 0 }, { 1, 0, 0, 0, 0, 1, 1, 1 }, { 0, 2, 0, 3 }, { 0, 2, 2, 3 } };
static const signed char cards[CARDS][8] = { { 0 }, { 1, 0, 0, 0, 0, 1, 1, 1 }, { 0, 0, 0, 1, 0, 1, 1, 0 }, { 0, 0, 0, 0, 0, 1, 1, 2 }, { 0, 0, 0, 3 }, { 0, 3 }, { 0, 2, 0, 3 } };

static int enhancement(int k) { return (k >= K_AA && k <= K_SHARP) || (k >= K_BLUR && k <= K_STYLE); }
void set_default(set_t *s) { memset(s, 0, sizeof *s); }
int  set_locked(const set_t *s, int k) {
    if (s->v[K_AUTH] && enhancement(k)) return 1;
    if ((k == K_DITHER || k == K_OUT) && !s->v[K_COLOR]) return 2;
    return k == K_TMUS && s->v[K_BOARD] ? 3 : 0;
}
void set_change(set_t *s, int k, int v) {
    s->v[k] = (short)v;
    if (k == K_AUTH) s->v[K_COLOR] = s->v[K_DITHER] = s->v[K_OUT] = (short)v;
    if (k == K_COLOR) s->v[K_DITHER] = s->v[K_OUT] = (short)v;
}
void set_seen(const set_t *s, set_t *o) {
    int k;
    *o = *s;
    if (s->v[K_AUTH]) for (k = 0; k < KEYS; k++) if (enhancement(k)) o->v[k] = 0;
    if (!s->v[K_COLOR]) o->v[K_DITHER] = o->v[K_OUT] = 0;
}
static void use(set_t *s, const signed char *p) { int k; for (k = 0; k < K_LOOK_END; k++) s->v[k] = (short)(k < 8 ? p[k] : 0); }
static int same(const set_t *s, const signed char *p) { set_t o; int k; set_seen(s, &o); for (k = 0; k < K_LOOK_END; k++) if (o.v[k] != (k < 8 ? p[k] : 0)) return 0; return 1; }
void set_preset(set_t *s, int i) { use(s, presets[i]); }
void set_card(set_t *s, int i) { use(s, cards[i]); }
int  set_preset_of(const set_t *s) { int i = 0; while (i < PRESETS && !same(s, presets[i])) i++; return i; }
int  set_card_of(const set_t *s) { int i = 0; while (i < CARDS && !same(s, cards[i])) i++; return i; }
unsigned long set_look(const set_t *s0) {
    set_t s; set_seen(s0, &s);
    return GS_LOOK_PUT(s.v[K_AA], GS_LOOK_AA) | GS_LOOK_PUT(s.v[K_SCALE], GS_LOOK_SIZE) | GS_LOOK_PUT(s.v[K_FILTER], GS_LOOK_FILTER) | GS_LOOK_PUT(s.v[K_SHARP], GS_LOOK_SHARP) | GS_LOOK_PUT(s.v[K_COLOR], GS_LOOK_16BIT)
        | GS_LOOK_PUT(s.v[K_DITHER], GS_LOOK_DITHER) | GS_LOOK_PUT(s.v[K_OUT], GS_LOOK_OUT) | GS_LOOK_PUT(s.v[K_BLUR], GS_LOOK_BLUR) | GS_LOOK_PUT(s.v[K_DOF], GS_LOOK_DOF) | GS_LOOK_PUT(s.v[K_BLOOM], GS_LOOK_BLOOM)
        | GS_LOOK_PUT(s.v[K_VIB], GS_LOOK_VIB) | GS_LOOK_PUT(s.v[K_STYLE], GS_LOOK_STYLE) | GS_LOOK_PUT(s.v[K_STATS], GS_LOOK_STATS);
}

/* ------------------------------------------------------------------ GLIDEISA.CFG */
static int up(int c) { return c >= 'a' && c <= 'z' ? c - 32 : c; }
/* Is this line a setting of ours? Then its number, and where its value starts. */
static int which(const char *line, const char **value) {
    int k;
    for (k = 0; k < KEYS; k++) {
        const char *a = line, *b = options[k].key;
        while (*b && up(*a) == *b) { a++; b++; }
        while (*a == ' ') a++;
        if (!*b && *a == '=') { a++; while (*a == ' ') a++; *value = a; return k; }
    }
    return -1;
}
static int word_is(const char *a, const char *w) {      /* a whole word or number, in any case */
    while (*w && up(*a) == *w) { a++; w++; }
    return !*w && !((up(*a) >= 'A' && up(*a) <= 'Z') || (*a >= '0' && *a <= '9') || *a == '.');
}
static int choice_of(int k, const char *v) {            /* -1 = none of them */
    static const char *const words[4] = { "OFF", "LOW", "MEDIUM", "HIGH" };
    const option_t *o = &options[k]; int i;
    for (i = 0; i < o->n; i++) if (word_is(v, o->c[i].saved)) return i;
    if (k == K_AA && word_is(v, "4")) return 2;
    if (o->c == level || k == K_AA || k == K_SHARP) for (i = 0; i < 4; i++) if (word_is(v, words[i]) && (i == 0 || k != K_AA)) return i;
    if (o->c == onoff || o->c == offon) { if (word_is(v, "ON")) return o->c == offon ? 0 : 1; if (word_is(v, "OFF")) return o->c == offon ? 1 : 0; }
    if (k == K_AA || k == K_FILTER || k == K_STYLE) if (*v >= '0' && *v < '0' + o->n && !(v[1] >= '0' && v[1] <= '9')) return *v - '0';
    if (k == K_OUT) { if (word_is(v, "OFF")) return 0; if (word_is(v, "VOODOO1")) return 1; if (word_is(v, "VOODOO3")) return 2; }
    if (k == K_STATS) { if (word_is(v, "OFF")) return 0; if (word_is(v, "FPS")) return 1; if (word_is(v, "ALL")) return 2; }
    if (k == K_INTRO) { if (word_is(v, "1")) return 0; if (word_is(v, "2")) return 1; if (word_is(v, "0")) return 2; }
    if (k == K_SPEED || k == K_GRAPHICS) {              /* any number, as the driver takes it */
        int mhz = 0, normal = speed_zone[k == K_GRAPHICS][0];
        if (k == K_SPEED && (word_is(v, "FAST") || word_is(v, "1"))) return 4;      /* from version 0.18 */
        while (*v >= '0' && *v <= '9' && mhz < 3000) mhz = mhz * 10 + *v++ - '0';
        return mhz < normal ? 0 : mhz > speed_zone[k == K_GRAPHICS][3] ? o->n - 1 : (mhz - normal) / GS_SPEED_STEP;
    }
    if (k == K_BOARD) return up(*v) == 'R';
    return -1;
}
static const char *next(const char *p) { while (*p && *p != '\n') p++; return *p ? p + 1 : p; }
void cfg_read(const char *t, set_t *s) {
    int got[KEYS], k, c; const char *p, *v;
    set_default(s);
    for (k = 0; k < KEYS; k++) got[k] = -1;
    for (p = t; *p; p = next(p)) if ((k = which(p, &v)) >= 0 && got[k] < 0 && (c = choice_of(k, v)) >= 0) got[k] = c;      /* the first one counts, as in the driver */
    if (got[K_AUTH] > 0) set_change(s, K_AUTH, 1);      /* brings its own colours, which the file may still change */
    for (k = 0; k < KEYS; k++) if (got[k] >= 0 && k != K_AUTH) s->v[k] = (short)got[k];
}
static int base(const set_t *s, int k) { return s->v[K_AUTH] && (k == K_COLOR || k == K_DITHER || k == K_OUT); }      /* the value a missing line stands for */
static int wanted(const set_t *s, int k) {
    if (set_locked(s, k)) return 0;
    return k == K_AUTH ? s->v[k] : s->v[k] != base(s, k);
}
int cfg_lines(const set_t *s, char l[][20], int max) {
    int k, n = 0;
    for (k = 0; k < KEYS && n < max; k++) if (wanted(s, k)) { strcpy(l[n], options[k].key); strcat(l[n], "="); strcat(l[n], options[k].c[s->v[k]].saved); n++; }
    return n;
}
int cfg_write(const char *old, const set_t *s, char *out, int size) {
    char l[KEYS][20]; int n = 0, i, k, m; const char *p, *e, *v;
    for (p = old; *p && *p != 26; p = e) {              /* 26: an old editor's end-of-file mark */
        e = next(p);
        if ((k = which(p, &v)) >= 0) continue;
        m = (int)(e - p);
        while (m && (p[m - 1] == '\n' || p[m - 1] == '\r' || p[m - 1] == 26)) m--;
        if (n + m + 3 > size) return -1;
        memcpy(out + n, p, (size_t)m); n += m; out[n++] = '\r'; out[n++] = '\n';
    }
    m = cfg_lines(s, l, KEYS);
    for (i = 0; i < m; i++) {
        k = (int)strlen(l[i]);
        if (n + k + 3 > size) return -1;
        memcpy(out + n, l[i], (size_t)k); n += k; out[n++] = '\r'; out[n++] = '\n';
    }
    out[n] = 0;
    return n > CFG_MAX ? -1 : n;
}
