// The start-up animation: when it plays, when it does not, and that the game's pictures are the same with it as without.
#include <GLES2/gl2.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/glide_stream.h"
#include "../src/intro.h"
#include "../src/output.h"
#include "../src/render.h"
#include "../tools/demo.h"
#include "../tools/gs_writer.h"

static int fails, checks; static const char *what = "";
static void ok(bool c, const char *w) { checks++; if (!c) { fails++; printf("  %s: %s\n", what, w); } }
static double t = 100; static double clock_(void) { return t; }
// Its pictures take a 20th of a second here, as a software GPU needs a while for each
static unsigned own, games; static double shown_at;
static void present(int v, bool counted) { (void)v; if (counted) { games++; if (!shown_at) shown_at = t; } else { own++; t += 1 / 20.0; } }
static uint8_t px[2][640 * 480 * 4], out[640 * 480 * 4]; static int w, h;

static gs_t opening(uint32_t look, int intro) {
    gs_t s = { 0 }, d = { 0 }; demo_setup(&d); size_t n = 1 + (d.d[0] & 0xffff);        // HELLO, then the settings, as the driver sends them
    memcpy(gs_room(&s, n), d.d, n * 4); if (look) { gs_cmd(&s, GS_LOOK, 0, 1); gs_w(&s, look); } if (intro) { gs_cmd(&s, GS_INTRO, 0, 1); gs_w(&s, (uint32_t)intro); }
    memcpy(gs_room(&s, d.n - n), d.d + n, (d.n - n) * 4); free(d.d); return s;
}
// A game's start, in small pieces with the animation in between. Gives how many pictures of its own that showed.
static size_t piece = 997;                     // how much of the game's data arrives between two pictures, in dwords
static unsigned play(uint32_t look, int intro, int frames, int into) {
    gs_t s = opening(look, intro); for (int f = 0; f < frames; f++) demo_frame(&s, f * 40);
    own = games = 0; shown_at = 0; render_reset();
    for (size_t i = 0; i < s.n; i += piece) { render_feed(s.d + i, s.n - i < piece ? s.n - i : piece); intro_tick(); t += 0.001; }
    if (frames) render_read_front(px[into], &w, &h);
    free(s.d); return own;
}

int main(void) {
    unsigned fbo; setvbuf(stdout, NULL, _IONBF, 0);
    if (!offscreen_open(640, 480, &fbo) || !render_init(640, 480, fbo, present)) return 2;
    const char *gpu = (const char *)glGetString(GL_RENDERER); bool software = strstr(gpu, "llvmpipe") || strstr(gpu, "softpipe");
    intro_time = clock_; render_intro = intro_command;
    static const struct { const char *name; uint32_t look; } looks[] = { { "plain", 0 }, { "T-buffer and bloom", (uint32_t)(GS_LOOK_PUT(3, GS_LOOK_AA) | GS_LOOK_PUT(2, GS_LOOK_BLOOM)) }, { "motion blur", (uint32_t)GS_LOOK_PUT(2, GS_LOOK_BLUR) },
        { "16-bit colour", (uint32_t)(GS_LOOK_PUT(1, GS_LOOK_16BIT) | GS_LOOK_PUT(1, GS_LOOK_DITHER) | GS_LOOK_PUT(1, GS_LOOK_OUT)) }, { "cel shading", (uint32_t)GS_LOOK_PUT(4, GS_LOOK_STYLE) }, { "VGA", (uint32_t)GS_LOOK_PUT(5, GS_LOOK_STYLE) }, { "4 samples", (uint32_t)GS_LOOK_PUT(2, GS_LOOK_AA) } };
    for (unsigned i = 0; i < sizeof looks / sizeof *looks; i++) for (int frames = 1; frames < 4; frames += 2) {
        what = looks[i].name; t += 100; ok(play(looks[i].look, 0, frames, 0) == 0, "played without being asked");
        t += 100; double from = t; unsigned n = play(looks[i].look, 1, frames, 1);
        ok(n > 45 && n < 75, "it did not play"); ok(shown_at - from > 2.9 && shown_at - from < 3.3, "not 3 seconds"); if (fails) printf("    %u pictures, %.2f s\n", n, shown_at - from); ok(games == (unsigned)frames, "the game's pictures were not all shown");
        int bad = 0, most = 0; for (int k = 0; k < w * h * 4; k++) if (k % 4 < 3) { int d = abs(px[0][k] - px[1][k]); bad += d > 0; if (d > most) most = d; }     // the fourth is not shown
        // The Pi's GPU can give a few pixels one shade more or less for the same commands, with or without the animation: docs/status.md
        ok(!bad || (!software && most == 1 && bad < 100), "the game's picture is not the same as without it"); if (bad) printf("    %d values, by up to %d\n", bad, most);
        ok(glGetError() == GL_NO_ERROR, "a GL error"); ok(!rstats.bad && !rstats.unknown, "a command was refused");
    }
    what = "opened again at once"; t += 100; ok(play(0, 1, 2, 0) > 40, "the first time"); ok(play(0, 1, 2, 0) == 0, "it played twice"); t += 5; ok(play(0, 1, 2, 0) == 0, "it played twice after 5 seconds"); t += 30; ok(play(0, 1, 2, 0) > 40, "not for the next game");
    what = "opened again while it plays"; t += 100; piece = 5000; double from = t; unsigned a = play(0, 1, 0, 0); ok(a > 0 && a < 40 && intro_on(), "still playing"); if (fails) printf("    %u pictures\n", a); a += play(0, 1, 1, 0); ok(a > 45 && a < 75 && shown_at - from < 3.3, "carries on, 3 seconds in all");
    piece = 997; what = "opened again without it"; t += 100; play(0, 1, 0, 0); ok(intro_on(), "playing"); ok(play(0, 0, 1, 0) == 0 && !intro_on(), "stops at once"); ok(shown_at > 0, "the game's picture is shown");
    what = "a game that takes long"; t += 100; from = t; play(0, 1, 0, 0); while (t < from + 5) { double was = t; intro_tick(); if (t == was) t += 0.002; } ok(intro_on(), "plays on"); { gs_t s = { 0 }; gs_swap(&s, 1); shown_at = 0; from = t; render_feed(s.d, s.n); free(s.d); } ok(shown_at - from > 0.2 && shown_at - from < 0.5, "then ends quickly");
    what = "a game that shows nothing"; t += 100; from = t; play(0, 1, 0, 0); while (t < from + 60 && intro_on()) { double was = t; intro_tick(); if (t == was) t += 0.002; } ok(!intro_on() && t < from + 40, "stops by itself");
    what = "first game only"; t += 100; ok(play(0, 2, 1, 0) == 0, "it has played already");
    what = "bad value"; { gs_t s = opening(0, 7); uint32_t b = rstats.bad; render_reset(); render_feed(s.d, s.n); ok(rstats.bad == b + 1 && !intro_on(), "refused"); free(s.d); rstats.bad = b; }
    // What is on the display half-way: the logo, bright on dark, with gold in it.
    what = "the picture"; t += 100; intro_command(-1); intro_command(1); from = t; while (t < from + 2.2) { double was = t; intro_tick(); if (t == was) t += 0.002; }
    glBindFramebuffer(GL_FRAMEBUFFER, render_out_fbo()); glReadPixels(0, 0, 640, 480, GL_RGBA, GL_UNSIGNED_BYTE, out); int white = 0, gold = 0, green = 0;
    for (int i = 0; i < 640 * 480 * 4; i += 4) { int r = out[i], g = out[i + 1], b = out[i + 2]; white += r > 150 && g > 150 && b > 140; gold += r > 150 && b < 110; green += g > r + 15 && g > b; }
    ok(white > 8000 && white < 60000, "white letters"); ok(gold > 3000 && gold < 30000, "gold"); ok(green > 15000, "a green board"); ok(out[(479 * 640 + 320) * 4 + 1] < 60, "dark above"); if (fails) printf("    white %d, gold %d, green %d\n", white, gold, green);
    printf("start-up animation: %s, %d checks, %d failed\n", fails ? "FAILED" : "ok", checks, fails); return fails != 0;
}
