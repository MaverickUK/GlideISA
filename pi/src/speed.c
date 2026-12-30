// The raised speed, and every way back from it.
// The Pi's start-up files say nothing about it, so a start is always at the normal speed, and nothing is ever written to the SD card.
// The Pi's firmware sets the exact speeds when asked, without its own ceiling. The graphics keep theirs only while they have power, so that
// stays on meanwhile. The voltage is not changed: the firmware uses the same one at 1000 MHz.
// Only in the quick start, on a Zero 2 W: glide-init there ends this program if it hangs at a raised speed.
#include "speed.h"
#include "glide_stream.h"
#include <fcntl.h>
#include <glob.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

#define HOT 80                           // degrees. The Pi itself slows down at 85
#define COOL 70
#define NO_PICTURE 30                    // seconds

const char *speed_governor = "/sys/devices/system/cpu/cpufreq/policy0/scaling_governor", *speed_heat = "/sys/class/thermal/thermal_zone0/temp";
const char *speed_line = "/proc/cmdline", *speed_model = "/proc/device-tree/model", *speed_power = "/sys/bus/platform/devices/*.v3d/power/control";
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

enum { CPU = 3, GRAPHICS = 5 };          // the firmware's numbers for them
static int clock_mhz(int id, int mhz) {  // sets it, unless 0. Gives what it is then, measured, or -1
    int f = open("/dev/vcio", O_RDWR), now = -1; if (f < 0) return -1;
    uint32_t set[9] = { sizeof set, 0, 0x38002, 12, 8, (uint32_t)id, (uint32_t)mhz * 1000000u, 1, 0 }, get[8] = { sizeof get, 0, 0x30047, 8, 4, (uint32_t)id, 0, 0 };      // the 1: not the others with it
    if (!mhz || (ioctl(f, _IOWR(100, 0, char *), set) >= 0 && set[1] == 0x80000000u))
        if (ioctl(f, _IOWR(100, 0, char *), get) >= 0 && get[1] == 0x80000000u) now = (int)((get[6] + 500000) / 1000000);
    close(f); return now;
}
int (*speed_clock)(int, int) = clock_mhz;

static bool can, fast, locked; static int wanted, cpu, graphics; static uint32_t checked[13]; static char said[28], power[200]; static const char *why; static double opened, last, moved; static uint32_t seen; static unsigned beats;
static long number(const char *path) { long v = -1; FILE *f = fopen(path, "r"); if (f) { if (fscanf(f, "%ld", &v) != 1) v = -1; fclose(f); } return v; }
static bool has(const char *path, const char *word) { char t[2000]; FILE *f = fopen(path, "r"); if (!f) return false; size_t n = fread(t, 1, sizeof t - 1, f); fclose(f); t[n] = 0; return strstr(t, word) != NULL; }
static int step(unsigned long mhz, int normal, int most) { int v = mhz > (unsigned long)most ? most : (int)mhz / GS_SPEED_STEP * GS_SPEED_STEP; return v < normal ? normal : v; }
static bool put(const char *path, const char *t) { FILE *f = fopen(path, "w"); if (!f) return false; bool good = fputs(t, f) >= 0; return !fclose(f) && good; }
static void beat(void) { char t[20]; snprintf(t, sizeof t, "%u\n", ++beats); put(speed_mark, t); }      // no longer changing = this program hangs
static void normal(const char *reason, bool for_good) {
    if (fast) fprintf(stderr, "speed: normal again%s%s\n", *reason ? ": " : "", reason);
    if (can) { speed_clock(CPU, GS_CPU_NORMAL); speed_clock(GRAPHICS, GS_GRAPHICS_NORMAL); if (*power) put(power, "auto"); }
    if (fast) unlink(speed_mark);
    fast = false; why = reason; if (for_good) locked = true;
}
static int heat(void) { long t = number(speed_heat); return t < 0 ? 999 : (int)(t / 1000); }           // unknown counts as hot
static bool weak(void) { uint32_t v; return !speed_ask("get_throttled", &v) || v & 0x50005; }            // too little voltage or slowed down, now or since the start
static void raise_(void) {
    if (!can || locked || fast || (cpu == GS_CPU_NORMAL && graphics == GS_GRAPHICS_NORMAL)) return;
    if (weak()) { normal("LOW 5V", true); return; }
    if (heat() >= COOL) { why = "TOO HOT"; return; }
    uint32_t *done = &checked[(cpu - GS_CPU_NORMAL) / GS_SPEED_STEP], bit = 1u << (graphics - GS_GRAPHICS_NORMAL) / GS_SPEED_STEP;
    bool test = speed_sum && !(*done & bit); uint32_t right = test ? speed_sum() : 0;
    beat(); fast = true;                                                  // the mark comes first: whatever happens next, it was a raised speed
    put(speed_governor, "performance"); if (*power) put(power, "on");      // so that Linux leaves them alone
    int c = speed_clock(CPU, cpu), g = speed_clock(GRAPHICS, graphics); if (c < 0 || g < 0) { normal("", true); return; }
    if (test) for (int i = 0; i < 3; i++) if (speed_sum() != right) { normal("FAILED", true); return; }
    if (weak()) { normal("LOW 5V", true); return; }
    snprintf(said, sizeof said, "%d/%d", c, g); why = said; *done |= bit; moved = speed_time(); fprintf(stderr, "speed: processor/graphics %s MHz\n", said);
}
static void keep(int id, int mhz) { int now = speed_clock(id, 0); if (now >= 0 && now < mhz - 2) speed_clock(id, mhz); }
void speed_init(bool any_start) {
    uint32_t v; glob_t g; power[0] = 0; if (!glob(speed_power, 0, NULL, &g)) { snprintf(power, sizeof power, "%s", g.gl_pathv[0]); globfree(&g); }
    can = has(speed_model, "Zero 2") && (any_start || has(speed_line, "/glide-init")) && speed_clock(CPU, 0) > 0;
    fast = locked = false; wanted = 0; cpu = GS_CPU_NORMAL; graphics = GS_GRAPHICS_NORMAL; memset(checked, 0, sizeof checked); why = ""; beats = 0;
    if (!can) return;
    if (!access(speed_mark, F_OK)) { unlink(speed_mark); fast = true; normal("HUNG", true); }              // this program ended while it was raised
    else if (!any_start && (!speed_ask("get_rsts", &v) || !(v & 0x1000) || v & 0x70)) normal("HUNG", true);   // not a power-on, so the watchdog restarted the Pi
    else normal("", false);
    fprintf(stderr, "speed: %s\n", locked ? "stays normal until the power has been off: the Pi was restarted" : "normal. A game may raise it");
}
void speed_command(int what) {
    if (what < 0) { wanted = 0; opened = speed_time(); return; }      // the same game again, or one that does not ask: speed_tick() decides
    int c = what == 1 ? 1100 : step(GS_SPEED_CPU((unsigned long)what), GS_CPU_NORMAL, GS_CPU_MAX), g = step(GS_SPEED_GRAPHICS((unsigned long)what), GS_GRAPHICS_NORMAL, GS_GRAPHICS_MAX);
    if (fast && (c != cpu || g != graphics)) normal("", false);      // the check begins at the normal speed
    cpu = c; graphics = g; wanted = c != GS_CPU_NORMAL || g != GS_GRAPHICS_NORMAL; if (wanted) { moved = speed_time(); raise_(); }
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
        else { keep(CPU, cpu); keep(GRAPHICS, graphics); }
    } else if (wanted && t - moved <= NO_PICTURE) raise_();
}
void speed_end(void) { normal("", false); }
const char *speed_note(void) { return fast || wanted ? why : ""; }
