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
static int fails, checks; static const char *what = ""; static char dir[60], mark[90], heat[90];
static void ok(bool c, const char *w) { checks++; if (!c) { fails++; printf("  %s: %s\n", what, w); } }
static double t = 100; static double clock_(void) { return t; }
static uint32_t rsts, weak, pictures; static bool answers = true; static int sums, wrong_from;
static bool ask(const char *q, uint32_t *a) { if (!answers) return false; *a = !strcmp(q, "get_rsts") ? rsts : weak; return true; }
static uint32_t work(void) { sums++; return wrong_from && sums >= wrong_from ? 7 : 5; }
static void file(const char *n, const char *v) { char p[200]; snprintf(p, sizeof p, "%s/%s", dir, n); FILE *f = fopen(p, "w"); if (f) { fputs(v, f); fclose(f); } }
static void do_work(int w_) { if (w_ == 1) speed_work(); }
static bool raised(void) { char p[200], g[40] = ""; snprintf(p, sizeof p, "%s/scaling_governor", dir); FILE *f = fopen(p, "r"); if (f) { if (!fgets(g, sizeof g, f)) g[0] = 0; fclose(f); }
    bool r = !strncmp(g, "performance", 11); if (r != !access(mark, F_OK)) ok(false, "the mark says something else"); return r; }
static void start(const char *w) { what = w; rsts = 0x1000; weak = 0; answers = true; sums = wrong_from = 0; unlink(mark); file("cpuinfo_min_freq", "1000000\n"); file("cpuinfo_max_freq", "1100000\n"); file("scaling_max_freq", "1100000\n"); file("scaling_governor", "ondemand\n"); file("temp", "45000\n"); }
static void go(double s) { for (double e = t + s; t < e; t += 0.1) { pictures++; speed_tick(pictures); } }
static void wait_(double s) { for (double e = t + s; t < e; t += 0.1) speed_tick(pictures); }
static void game(int asks) { speed_command(-1); if (asks) speed_command(1); go(3); }

int main(void) {
    strcpy(dir, "/tmp/speedXXXXXX"); if (!mkdtemp(dir)) return 2;
    snprintf(mark, sizeof mark, "%s/mark", dir); snprintf(heat, sizeof heat, "%s/temp", dir); speed_files = dir; speed_mark = mark; speed_heat = heat; speed_time = clock_; speed_ask = ask; speed_sum = work;
    start("a game asks"); speed_init(false); ok(!raised(), "normal at the start"); go(5); ok(!raised(), "and until asked"); game(1); ok(raised(), "raised"); ok(sums == 4, "checked before and after"); ok(!strcmp(speed_note(), "FAST"), "says so");
    game(1); ok(raised() && sums == 4, "the next game too, checked once"); game(0); ok(!raised() && !*speed_note(), "normal for a game that does not ask"); game(1); ok(raised(), "again"); speed_end(); ok(!raised(), "normal at the end");
    start("nothing happens"); speed_init(false); game(1); wait_(29); ok(raised(), "a short pause changes nothing"); wait_(5); ok(!raised(), "normal after half a minute without a picture"); go(3); ok(raised(), "and raised when it goes on");
    start("too hot"); speed_init(false); game(1); file("temp", "80000"); go(2); ok(!raised(), "normal"); ok(!strcmp(speed_note(), "TOO HOT"), "says so"); file("temp", "72000"); go(5); ok(!raised(), "until it is cooler"); file("temp", "69000"); go(2); ok(raised(), "then raised again");
    start("hot from the start"); file("temp", "75000"); speed_init(false); game(1); ok(!raised(), "not raised");
    start("no temperature"); unlink(heat); speed_init(false); game(1); ok(!raised(), "not raised");
    start("low voltage"); speed_init(false); game(1); weak = 0x10000; go(2); ok(!raised() && !strcmp(speed_note(), "LOW 5V"), "normal"); weak = 0; go(9); game(1); ok(!raised(), "for good");
    start("low voltage before"); weak = 0x50000; speed_init(false); game(1); ok(!raised() && !sums, "never raised");
    for (int i = 2; i < 5; i++) { start("a check fails"); wrong_from = i; speed_init(false); game(1); ok(!raised() && !strcmp(speed_note(), "FAILED"), "normal"); wrong_from = 0; game(1); ok(!raised(), "for good"); }
    static const uint32_t not_on[] = { 0x20, 0x1020, 0, 0x40, 0x10 }; for (int i = 0; i < 5; i++) { start("restarted by the watchdog"); rsts = not_on[i]; speed_init(false); game(1); ok(!raised() && !strcmp(speed_note(), "HUNG"), "stays normal"); }
    start("a restart, while testing"); rsts = 0x20; speed_init(true); game(1); ok(raised(), "raised if told so");
    start("the program died"); speed_init(false); game(1); ok(raised(), "raised"); speed_init(false); ok(!raised(), "normal at once"); game(1); ok(!raised(), "for good"); 
    start("and with --any-start"); file("mark", "7\n"); speed_init(true); game(1); ok(!raised(), "stays normal");
    start("no answer from the firmware"); answers = false; speed_init(false); game(1); ok(!raised(), "stays normal"); start("later"); speed_init(false); game(1); answers = false; go(2); ok(!raised(), "normal");
    start("a Pi without a ceiling"); file("cpuinfo_max_freq", "1000000"); speed_init(false); game(1); char p[200], g[20] = ""; snprintf(p, sizeof p, "%s/scaling_governor", dir); FILE *f = fopen(p, "r"); if (f) { if (!fgets(g, 20, f)) g[0] = 0; fclose(f); } ok(!strcmp(g, "ondemand\n") && access(mark, F_OK) && !*speed_note(), "left alone");
    start("the normal system's speeds"); file("cpuinfo_min_freq", "600000"); speed_init(false); game(1); ok(access(mark, F_OK) != 0, "left alone");
    start("the mark counts"); speed_init(false); game(1); char a[20] = "", b[20] = ""; f = fopen(mark, "r"); if (f) { if (!fgets(a, 20, f)) a[0] = 0; fclose(f); } go(2.5); f = fopen(mark, "r"); if (f) { if (!fgets(b, 20, f)) b[0] = 0; fclose(f); } ok(*a && *b && strcmp(a, b), "while the program is alive");
    for (const char *const *n = (const char *const[]){ "mark", "temp", "cpuinfo_min_freq", "cpuinfo_max_freq", "scaling_max_freq", "scaling_governor", NULL }; *n; n++) { snprintf(p, sizeof p, "%s/%s", dir, *n); unlink(p); } rmdir(dir);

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
