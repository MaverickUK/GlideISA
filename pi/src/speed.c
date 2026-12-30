// The raised speed, and every way back from it.
// setup.sh --fast gives the Pi's firmware a ceiling above the normal speed and makes the normal speed the lowest, so "powersave" is
// normal and "performance" is raised. Nothing is ever written to the SD card, and a start is always at the normal speed.
#include "speed.h"
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

#define HOT 80                           // degrees. The Pi itself slows down at 85
#define COOL 70
#define NO_PICTURE 30                    // seconds
#define NORMAL_KHZ 1000000L

const char *speed_files = "/sys/devices/system/cpu/cpufreq/policy0", *speed_heat = "/sys/class/thermal/thermal_zone0/temp";
const char *speed_mark = "/run/glide-fast";      // there while the speed is raised. In memory, so gone after a restart. glide-init watches it
static double clock_(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + (double)t.tv_nsec * 1e-9; }
double (*speed_time)(void) = clock_;
uint32_t (*speed_sum)(void);

// As "vcgencmd" does it
static bool ask(const char *what, uint32_t *answer) {
    union { uint32_t w[64]; char c[256]; } m; memset(&m, 0, sizeof m); int f = open("/dev/vcio", O_RDWR); if (f < 0) return false;
    m.w[0] = sizeof m; m.w[2] = 0x30080; m.w[3] = sizeof m - 24; snprintf(m.c + 24, sizeof m - 28, "%s", what);      // word 5 is the firmware's own result, 0 = understood
    bool good = ioctl(f, _IOWR(100, 0, char *), &m) >= 0 && m.w[1] == 0x80000000u && !m.w[5]; close(f);
    const char *e = good ? memchr(m.c + 24, '=', sizeof m - 24) : NULL; char *end; if (!e) return false;
    *answer = (uint32_t)strtoul(e + 1, &end, 16); return end != e + 1;
}
bool (*speed_ask)(const char *, uint32_t *) = ask;

static bool can, fast, wanted, locked, checked; static const char *why; static double opened, last, moved; static uint32_t seen; static unsigned beats;
static long number(const char *name) { char p[200]; long v = -1; if (*name == '/') snprintf(p, sizeof p, "%s", name); else snprintf(p, sizeof p, "%s/%s", speed_files, name); FILE *f = fopen(p, "r"); if (f) { if (fscanf(f, "%ld", &v) != 1) v = -1; fclose(f); } return v; }
static bool put(const char *path, const char *t) { FILE *f = fopen(path, "w"); if (!f) return false; bool good = fputs(t, f) >= 0; return !fclose(f) && good; }
static bool governor(const char *g) { char p[200]; snprintf(p, sizeof p, "%s/scaling_governor", speed_files); return put(p, g); }
static void beat(void) { char t[20]; snprintf(t, sizeof t, "%u\n", ++beats); put(speed_mark, t); }      // no longer changing = this program hangs
static void normal(const char *reason, bool for_good) {
    if (fast) fprintf(stderr, "speed: normal again%s%s\n", *reason ? ": " : "", reason);
    if (can) governor("powersave");
    if (fast) unlink(speed_mark);
    fast = false; why = reason; if (for_good) locked = true;
}
static int heat(void) { long t = number(speed_heat); return t < 0 ? 999 : (int)(t / 1000); }           // unknown counts as hot
static bool weak(void) { uint32_t v; return !speed_ask("get_throttled", &v) || v & 0x50005; }            // too little voltage or slowed down, now or since the start
static void raise_(void) {
    if (!can || locked || fast || !wanted) return;
    if (weak()) { normal("LOW 5V", true); return; }
    if (heat() >= COOL) { why = "TOO HOT"; return; }
    uint32_t right = speed_sum && !checked ? speed_sum() : 0;
    beat(); fast = true; why = "FAST";                                    // the mark comes first: whatever happens next, it was the raised speed
    if (!governor("performance")) { normal("", true); return; }
    if (speed_sum && !checked) for (int i = 0; i < 3; i++) if (speed_sum() != right) { normal("FAILED", true); return; }
    if (weak()) { normal("LOW 5V", true); return; }
    checked = true; moved = speed_time(); fprintf(stderr, "speed: raised to %ld MHz\n", number("scaling_max_freq") / 1000);
}
void speed_init(bool any_start) {
    long lo = number("cpuinfo_min_freq"), hi = number("cpuinfo_max_freq"); uint32_t v;
    can = lo == NORMAL_KHZ && hi > lo; fast = wanted = locked = checked = false; why = ""; beats = 0;
    if (!can) return;
    if (!access(speed_mark, F_OK)) { unlink(speed_mark); fast = true; normal("HUNG", true); }              // this program ended while it was raised
    else if (!any_start && (!speed_ask("get_rsts", &v) || !(v & 0x1000) || v & 0x70)) normal("HUNG", true);   // not a power-on, so the watchdog restarted the Pi
    else normal("", false);
    fprintf(stderr, "speed: %s\n", locked ? "stays normal until the power has been off: the Pi was restarted" : "normal. A game may raise it");
}
void speed_command(int what) {
    if (what < 0) { wanted = false; opened = speed_time(); return; }      // the same game again, or one that does not ask: speed_tick() decides
    wanted = what == 1; if (wanted) { moved = speed_time(); raise_(); }
}
void speed_tick(uint32_t pictures) {
    if (!can) return;
    double t = speed_time(); if (pictures != seen) { seen = pictures; moved = t; }
    if (t - last < 1 && t >= last) return;
    last = t;
    if (fast) {
        beat();
        if (weak()) normal("LOW 5V", true);
        else if (heat() >= HOT) normal("TOO HOT", false);
        else if ((!wanted && t - opened > 1) || t - moved > NO_PICTURE) normal("", false);
    } else if (wanted && t - moved <= NO_PICTURE) raise_();
}
void speed_end(void) { normal("", false); }
const char *speed_note(void) { return fast || wanted ? why : ""; }
