/* GLIDEISA.CFG as the settings programs write it, read back by them and by the driver's own code. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define inw_ no_inw
#include "../../driver/dos/src/setup.c"
#include "model.h"
static char file[4096]; static int fails, checks;
u32 inw_(int p) { (void)p; return 0; } void outw_(int p, u32 v) { (void)p; (void)v; } void outsd_(int a, const void *p, u32 n) { (void)a; (void)p; (void)n; } void insw_(int a, void *p, u32 n) { (void)a; (void)p; (void)n; }
int hw_open(const char *n) { (void)n; return 1; } int hw_read(int f, void *p, u32 n) { u32 k = (u32)strlen(file); (void)f; if (k > n) k = n; memcpy(p, file, k); return (int)k; } void hw_close(int f) { (void)f; } void hw_log(const char *t) { (void)t; } int hw_may_use_ports(void) { return 1; }
static void ok(int c, const char *what) { checks++; if (!c && fails++ < 10) printf("FAIL %s, with:\n%s\n", what, file); }
static u32 asked(const set_t *s) { return GS_SPEED_PUT(s->v[K_SPEED] ? atoi(options[K_SPEED].c[s->v[K_SPEED]].saved) : 0, s->v[K_GRAPHICS] ? atoi(options[K_GRAPHICS].c[s->v[K_GRAPHICS]].saved) : 0); }
int main(void) {
    static const settings_t none = { 0, 0, 0, 20, 0.0f, 2, 1, 0, 1, 0 }; static const char keep[] = "; my own note\r\nFUTURE=7\r\naa=1\r\nPort = 340\r\nlast line without an end"; int i, k; set_t s, t, seen1, seen2;
    for (i = 0; i < 20000; i++) {
        set_default(&s);
        if (i < PRESETS) set_preset(&s, i); else if (i < PRESETS + CARDS) set_card(&s, i - PRESETS); else for (k = 0; k < 12; k++) { int o = rand() % KEYS; if (!set_locked(&s, o)) set_change(&s, o, rand() % options[o].n); }
        ok(cfg_write(i & 1 ? keep : "", &s, file, sizeof file) >= 0, "fits");
        if (i & 1) ok(strstr(file, "; my own note\r\nFUTURE=7\r\nlast line without an end\r\n") == file && !strstr(file, "aa=1") && !strstr(file, "Port ="), "other lines are kept, old settings are not");
        cfg_read(file, &t); set_seen(&s, &seen1); set_seen(&t, &seen2); if (seen1.v[K_BOARD]) seen1.v[K_TMUS] = seen2.v[K_TMUS] = 0;
        ok(!memcmp(&seen1, &seen2, sizeof seen1), "read back the same");
        settings = none; read_settings();
        ok(settings.look == set_look(&s), "the driver's picture settings"); ok(settings.intro == (u32)(s.v[K_INTRO] + 1) % 3, "the driver's start-up animation"); ok(settings.speed == asked(&s), "the driver's speed for the Pi");
        ok(settings.port == (int)strtol(options[K_PORT].c[s.v[K_PORT]].saved, 0, 16) && settings.rush == s.v[K_BOARD] && settings.log == s.v[K_LOG] && settings.readback == !s.v[K_READBACK], "the driver's port, board, log and reading back");
        ok(settings.wait == atoi(options[K_WAIT].c[s.v[K_WAIT]].saved) && settings.tmus == (s.v[K_BOARD] || s.v[K_TMUS] ? 1 : 2) && settings.gamma - (float)atof(options[K_GAMMA].c[s.v[K_GAMMA]].saved) < 0.001f && settings.gamma - (float)atof(options[K_GAMMA].c[s.v[K_GAMMA]].saved) > -0.001f, "the driver's wait, units and brightness");
    }
    /* Files written by hand: both readers must understand the same words. */
    for (k = K_SPEED; k <= K_GRAPHICS; k++) {
        const short *z = speed_zone[k == K_GRAPHICS]; int zone, mhz; file[0] = 0; ok(options[k].n == (z[3] - z[0]) / GS_SPEED_STEP + 1, "as many choices as there are steps");
        for (i = 0; i < options[k].n; i++) { mhz = z[0] + i * GS_SPEED_STEP; ok(atoi(strpbrk(options[k].c[i].shown, "0123456789")) == mhz && (!i || atoi(options[k].c[i].saved) == mhz), "each is its speed"); speed_risk(k, i, &zone); ok(zone == (mhz > z[2] ? 3 : mhz > z[1] ? 2 : mhz > z[0]), "and has its colour"); }
    }
    { static const char *const hand[] = { "AUTHENTIC=1", "authentic = on\nDITHER=off", "AA=4\nBLOOM=high\nDOF=low", "AA=TBUFFER\nSTYLE=cel\nVIBRANCE=medium", "COLOR=16\nOUTFILTER=voodoo3\nDITHER=on", "FILTER=2\nSHARP=3", "AA=2", "STATS=all\nSTYLE=2", "STYLE=vga", "STYLE = EGA\nCOLOR=16", "STYLE=7", "STYLE=8", "AA=rubbish\nFILTER=\nBLUR=2", "SCALE=2\r\nSCALE=1", "SCALE=2", "scale = 800", "SCALE=1024", "SCALE=3", "SCALE=640", "INTRO=0", "intro=first", "INTRO = On\nAA=2", "INTRO=2", "INTRO=off", "INTRO=7", "INTRO=no", "PISPEED=FAST", "pispeed = 1", "PISPEED=0", "PISPEED=1100", "pispeed = 1190", "PISPEED=1010", "PISPEED=1300", "PISPEED=1301", "PISPEED=99999", "PISPEED=normal", "PISPEED=", "PISPEED=faster", "PIGRAPHICS=325\nPISPEED=1150", "pigraphics = 399", "PIGRAPHICS=1", "PIGRAPHICS=fast", "PIGRAPHICS=4000", "PIGRAPHICS=normal", "GAMMA=1.3 \n\n\nWAIT=60\x1a" };
      for (i = 0; i < (int)(sizeof hand / sizeof *hand); i++) { strcpy(file, hand[i]); cfg_read(file, &s); settings = none; read_settings(); ok(settings.look == set_look(&s) && settings.intro == (u32)(s.v[K_INTRO] + 1) % 3 && settings.speed == asked(&s), "a file written by hand"); } }
    memset(file, 'x', 1010); file[1010] = 0; { static char out[2000], old[1100]; strcpy(old, file); set_preset(&s, P_MAXIMUM); ok(cfg_write(old, &s, out, sizeof out) == -1, "too long for the driver is refused"); }
    printf("settings: %s, %d checks, %d failed\n", fails ? "FAILED" : "ok", checks, fails); return fails != 0;
}
