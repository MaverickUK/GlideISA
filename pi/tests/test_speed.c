// The raised speed: when it is used, every way back to normal, and that its check leaves the game's picture alone. With pretend files, clock and firmware.
#include <GLES2/gl2.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "../src/glide_stream.h"
#include "../src/output.h"
#include "../src/render.h"
#include "../src/speed.h"
#include "../tools/demo.h"
#include "../tools/gs_writer.h"
static int fails, checks; static const char *what = ""; static char dir[60], mark[90], heat[90], line[90], model[90], power[90], gov[90];
static void ok(bool c, const char *w) { checks++; if (!c) { fails++; printf("  %s: %s\n", what, w); } }
static double t = 100; static double clock_(void) { return t; }
static uint32_t rsts, weak, pictures; static bool answers = true; static int sums, wrong_from;
static bool ask(const char *q, uint32_t *a) { if (!answers) return false; *a = !strcmp(q, "get_rsts") ? rsts : weak; return true; }
static uint32_t work(void) { sums++; return wrong_from && sums >= wrong_from ? 7 : 5; }
static void file(const char *n, const char *v) { char p[200]; snprintf(p, sizeof p, "%s/%s", dir, n); FILE *f = fopen(p, "w"); if (f) { fputs(v, f); fclose(f); } }
static void do_work(int w_) { if (w_ == 1) speed_work(); }
static int mhz[6], sets; static bool refuses;
static int clock_mhz(int id, int v) { if (refuses && v) return -1; if (v) { mhz[id] = v; sets++; } return mhz[id]; }
static bool is(const char *n, const char *v) { char p[200], g[60] = ""; snprintf(p, sizeof p, "%s/%s", dir, n); FILE *f = fopen(p, "r"); if (f) { if (!fgets(g, sizeof g, f)) g[0] = 0; fclose(f); } return !strncmp(g, v, strlen(v)); }
static bool raised(void) { bool r = mhz[3] > 1000 || mhz[5] > 300; if (r != !access(mark, F_OK)) ok(false, "the mark says something else"); if (r != is("power", "on")) ok(false, "the graphics' power says something else"); return r; }
static bool at(int cpu, int graphics) { raised(); return mhz[3] == cpu && mhz[5] == graphics; }
static void start(const char *w) { what = w; rsts = 0x1000; weak = 0; answers = true; refuses = false; sums = wrong_from = 0; mhz[3] = 1000; mhz[5] = 300; unlink(mark); file("temp", "45000\n"); file("line", "quiet init=/usr/local/sbin/glide-init\n"); file("model", "Raspberry Pi Zero 2 W Rev 1.0"); file("power", "auto\n"); file("gov", "ondemand\n"); }
static void go(double s) { for (double e = t + s; t < e; t += 0.1) { pictures++; speed_tick(pictures); } }
static void wait_(double s) { for (double e = t + s; t < e; t += 0.1) speed_tick(pictures); }
static void game(int asks) { speed_command(-1); if (asks) speed_command(asks); go(3); }

int main(void) {
    strcpy(dir, "/tmp/speedXXXXXX"); if (!mkdtemp(dir)) return 2;
    snprintf(mark, sizeof mark, "%s/mark", dir); snprintf(heat, sizeof heat, "%s/temp", dir); snprintf(line, sizeof line, "%s/line", dir); snprintf(model, sizeof model, "%s/model", dir); snprintf(power, sizeof power, "%s/power", dir); snprintf(gov, sizeof gov, "%s/gov", dir);
    speed_mark = mark; speed_heat = heat; speed_line = line; speed_model = model; speed_power = power; speed_governor = gov; speed_clock = clock_mhz; speed_time = clock_; speed_ask = ask; speed_sum = work;
    start("a game asks"); speed_init(false); ok(!raised(), "normal at the start"); go(5); ok(!raised(), "and until asked"); game(1); ok(raised(), "raised"); ok(sums == 4, "checked before and after"); ok(!strcmp(speed_note(), "1100/300") && at(1100, 300), "says so"); ok(is("gov", "performance"), "Linux leaves it alone");
    game(1); ok(raised() && sums == 4, "the next game too, checked once"); game(0); ok(!raised() && !*speed_note(), "normal for a game that does not ask"); game(1); ok(raised(), "again"); speed_end(); ok(!raised(), "normal at the end");
    start("nothing happens"); speed_init(false); game(1); wait_(29); ok(raised(), "a short pause changes nothing"); wait_(5); ok(!raised(), "normal after half a minute without a picture"); go(3); ok(raised(), "and raised when it goes on");
    start("too hot"); speed_init(false); game(1); file("temp", "80000"); go(2); ok(!raised(), "normal"); ok(!strcmp(speed_note(), "TOO HOT"), "says so"); file("temp", "72000"); go(5); ok(!raised(), "until it is cooler"); file("temp", "69000"); go(2); ok(raised(), "then raised again");
    start("hot from the start"); file("temp", "75000"); speed_init(false); game(1); ok(!raised(), "not raised");
    start("no temperature"); unlink(heat); speed_init(false); game(1); ok(!raised(), "not raised");
    start("low voltage"); speed_init(false); game(1); weak = 0x10000; go(2); ok(!raised() && !strcmp(speed_note(), "LOW 5V"), "normal"); weak = 0; go(9); game(1); ok(!raised(), "for good");
    start("low voltage before"); weak = 0x50000; speed_init(false); game(1); ok(!raised() && !sums, "never raised");
    for (int i = 2; i < 5; i++) { start("a check fails"); wrong_from = i; speed_init(false); game(1); ok(!raised() && at(1000, 300) && !strcmp(speed_note(), "FAILED"), "normal"); wrong_from = 0; game(1); ok(!raised(), "for good"); }
    static const uint32_t not_on[] = { 0x20, 0x1020, 0, 0x40, 0x10 }; for (int i = 0; i < 5; i++) { start("restarted by the watchdog"); rsts = not_on[i]; speed_init(false); game(1); ok(!raised() && !strcmp(speed_note(), "HUNG"), "stays normal"); }
    start("a restart, while testing"); rsts = 0x20; speed_init(true); game(1); ok(raised(), "raised if told so");
    start("the program died"); speed_init(false); game(1); ok(raised(), "raised"); speed_init(false); ok(!raised(), "normal at once"); game(1); ok(!raised(), "for good"); 
    start("and with --any-start"); file("mark", "7\n"); speed_init(true); game(1); ok(!raised(), "stays normal");
    start("no answer from the firmware"); answers = false; speed_init(false); game(1); ok(!raised(), "stays normal"); start("later"); speed_init(false); game(1); answers = false; go(2); ok(!raised(), "normal");
    start("the firmware will not"); refuses = true; speed_init(false); game(1); ok(!raised(), "stays normal"); refuses = false; game(1); ok(!raised(), "for good");
    start("another Pi"); file("model", "Raspberry Pi 4 Model B Rev 1.1"); sets = 0; speed_init(false); game(1); ok(!raised() && !sets && is("gov", "ondemand") && !*speed_note(), "left alone");
    start("the normal system"); file("line", "quiet rw\n"); sets = 0; speed_init(false); game(1); ok(!raised() && !sets && is("gov", "ondemand"), "left alone"); speed_init(true); game(1); ok(raised(), "but not with --any-start"); speed_end(); ok(!raised(), "and normal at the end");
#define ASK(cpu, graphics) (int)GS_SPEED_PUT(cpu, graphics)
    start("any speed"); speed_init(false); game(ASK(1125, 0)); ok(at(1125, 300) && sums == 4, "raised to it"); ok(!strcmp(speed_note(), "1125/300"), "says so"); game(ASK(1200, 350)); ok(at(1200, 350) && sums == 8, "another has its own check"); ok(!strcmp(speed_note(), "1200/350"), "says so"); game(ASK(1125, 0)); ok(at(1125, 300) && sums == 8, "and back"); game(ASK(0, 325)); ok(at(1000, 325) && sums == 12, "the graphics alone");
    { static const int asks[][4] = { { 1174, 349, 1150, 325 }, { 1300, 400, 1300, 400 }, { 5000, 9999, 1300, 400 }, { 1000, 300, 1000, 300 }, { 1024, 324, 1000, 300 }, { 300, 10, 1000, 300 }, { 2, 0, 1000, 300 }, { 1, 0, 1100, 300 }, { 65535, 32767, 1300, 400 } }; for (int i = 0; i < 9; i++) { game(ASK(asks[i][0], asks[i][1])); ok(at(asks[i][2], asks[i][3]), "in steps of 25, and no more than the most"); } }
    for (int c = 1000; c <= 1300; c += 25) for (int g = 300; g <= 400; g += 25) { game(ASK(c, g)); ok(at(c, g), "each of them"); }
    start("something lowers them"); speed_init(false); game(ASK(1200, 350)); mhz[5] = 300; go(1.5); ok(at(1200, 350), "asked for again"); mhz[3] = 1000; go(1.5); ok(at(1200, 350), "the processor too");
    start("both, and too hot"); speed_init(false); game(ASK(1300, 400)); file("temp", "81000"); go(2); ok(at(1000, 300), "both normal"); start("both, and the program died"); speed_init(false); game(ASK(1300, 400)); speed_init(false); ok(at(1000, 300), "both normal at once");
    start("the mark counts"); char p[200]; FILE *f; speed_init(false); game(1); char a[20] = "", b[20] = ""; f = fopen(mark, "r"); if (f) { if (!fgets(a, 20, f)) a[0] = 0; fclose(f); } go(2.5); f = fopen(mark, "r"); if (f) { if (!fgets(b, 20, f)) b[0] = 0; fclose(f); } ok(*a && *b && strcmp(a, b), "while the program is alive");
    for (const char *const *n = (const char *const[]){ "mark", "temp", "line", "model", "power", "gov", NULL }; *n; n++) { snprintf(p, sizeof p, "%s/%s", dir, *n); unlink(p); } rmdir(dir);

    // the real work, in the middle of a real stream
    unsigned fbo; static uint8_t px[3][640 * 480 * 4]; int w, h; if (!offscreen_open(640, 480, &fbo) || !render_init(640, 480, fbo, NULL)) return 2;
    what = "the check's own work"; uint32_t first = speed_work(); int other = 0; for (int i = 0; i < 100; i++) other += speed_work() != first; ok(!other, "always the same result"); if (other) printf("  %d of 100 differ\n", other);
    double t0 = 0; { struct timespec c; clock_gettime(CLOCK_MONOTONIC, &c); t0 = (double)c.tv_sec + (double)c.tv_nsec * 1e-9; for (int i = 0; i < 4; i++) speed_work(); clock_gettime(CLOCK_MONOTONIC, &c); printf("  the check takes %.0f ms\n", ((double)c.tv_sec + (double)c.tv_nsec * 1e-9 - t0) * 1000); }
    for (int with = 0; with < 3; with++) {
        what = "a game with the check in the middle"; gs_t s = { 0 }; demo_setup(&s); size_t hello = 1 + (s.d[0] & 0xffff); render_reset(); render_speed = with == 1 ? do_work : NULL; render_feed(s.d, hello);
        gs_t c = { 0 }; gs_cmd(&c, GS_SPEED, 0, 1); gs_w(&c, 1); render_feed(c.d, c.n); render_feed(s.d + hello, s.n - hello); s.n = 0; for (int k = 0; k < 3; k++) { demo_frame(&s, k * 40); render_feed(s.d, s.n / 2 - 0); render_feed(s.d + s.n / 2, s.n - s.n / 2); s.n = 0; } render_read_front(px[with], &w, &h); free(s.d); free(c.d);
    }
    // A Pi's GPU gives a few values one shade out from run to run, without the check too (docs/status.md), and another alpha, which nobody sees, after any glFlush
    const char *gpu = (const char *)glGetString(GL_RENDERER); bool software = strstr(gpu, "llvmpipe") || strstr(gpu, "softpipe");
    int out[3] = { 0 }, most = 0; for (int k = 1; k < 3; k++) for (size_t i = 0; i < sizeof px[0]; i++) if (px[0][i] != px[k][i] && (software || i % 4 != 3)) { int d = abs(px[0][i] - px[k][i]); out[k]++; if (d > most) most = d; }
    if (out[1] || out[2]) printf("  %d values differ with the check, %d without, by up to %d\n", out[1], out[2], most);
    ok(software ? !out[1] : out[1] < 100 && most <= 1, "the same picture"); ok(!rstats.bad && !rstats.unknown, "understood"); ok(!glGetError(), "no GL errors");
    printf("raised speed: %s, %d checks, %d failed\n", fails ? "FAILED" : "ok", checks, fails); return fails != 0;
}
