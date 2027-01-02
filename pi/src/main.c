// glide_pi: draws the Glide card's command stream on the Pi's HDMI output.
#define _GNU_SOURCE
#include <GLES2/gl2.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <unistd.h>
#include "../tools/demo.h"
#include "../src/glide_stream.h"
#include "gpio.h"
#include "intro.h"
#include "lab.h"
#include "version.h"
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include "link.h"
#include "output.h"
#include "post.h"
#include "render.h"
#include "speed.h"
#include "trace.h"
#include "view.h"
#include "web.h"

static volatile bool stop; static bool any_start;
static bool screen, card; static int web_port, view_port; static double pace;
static FILE *record; static int out_w, out_h;
static void on_signal(int s) { (void)s; stop = true; }
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }

static const char *every;
static bool save_ppm(const char *path);
static double steady = 1; static double steady_time(void) { return steady; }      // for saving the animation: 60 frames are a second, however long they take
static void save_output(void) {                        // the start-up animation is not the game's picture, so read what goes to the display
    static uint8_t px[1024 * 1024 * 4]; static unsigned n; char name[300]; if (out_w * out_h > 1024 * 1024) return;
    glReadPixels(0, 0, out_w, out_h, GL_RGBA, GL_UNSIGNED_BYTE, px); snprintf(name, sizeof name, "%sintro%04u.ppm", every, ++n); FILE *f = fopen(name, "wb"); if (!f) return;
    fprintf(f, "P6\n%d %d\n255\n", out_w, out_h); for (int y = out_h; y--;) for (int x = 0; x < out_w; x++) fwrite(px + (y * out_w + x) * 4, 1, 3, f);
    fclose(f);
}
static void present(int vsyncs, bool counted) {
    if (every && !counted && intro_on()) { save_output(); steady += 1 / 60.0; }
    if (every && counted) { char n[300]; snprintf(n, sizeof n, "%s%04u.ppm", every, rstats.swaps); save_ppm(n); }
    if (screen) kms_present(vsyncs);
    if (counted && card) link_sync();
}
static void save_middle(uint32_t swap) {              // named after the frame it stands in for
    static uint8_t px[1024 * 1024 * 4]; int w, h; GLint was; char n[300]; if (!every || !render_read_front(px, &w, &h)) return;      // for the size
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &was); glBindFramebuffer(GL_FRAMEBUFFER, lab_middle_fbo); glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px); glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)was);
    snprintf(n, sizeof n, "%smid%04u.ppm", every, lab.between == 2 ? swap - 1 : swap); FILE *f = fopen(n, "wb"); if (!f) return; fprintf(f, "P6\n%d %d\n255\n", w, h); for (int i = 0; i < w * h; i++) fwrite(px + i * 4, 1, 3, f); fclose(f);
}
// Experiments, such as "ENLARGE=4,BUMP=2,AO=2,BETWEEN=1,PACK=folder"
static bool set_lab(const char *t) {
    char *copy = strdup(t), *save = NULL;                 // kept: the folders' names stay in it
    for (char *w = strtok_r(copy, ",", &save); w; w = strtok_r(NULL, ",", &save)) {
        char *v = strchr(w, '='); if (!v) return false;
        *v++ = 0; int n = atoi(v);
        if (!strcasecmp(w, "ENLARGE") && (n == 0 || n == 2 || n == 4)) lab.enlarge = n; else if (!strcasecmp(w, "BUMP") && n >= 0 && n < 4) lab.bump = n; else if (!strcasecmp(w, "AO") && n >= 0 && n < 4) lab.ao = n; else if (!strcasecmp(w, "DETAIL") && n >= 0 && n < 4) lab.detail = n;
        else if (!strcasecmp(w, "BETWEEN") && n >= 0 && n < 3) lab.between = n; else if (!strcasecmp(w, "NIGHT") && n >= 0 && n < 2) lab.night = n; else if (!strcasecmp(w, "TORCH") && n >= 0 && n < 3) lab.torch = n; else if (!strcasecmp(w, "PACK")) lab.pack = v; else if (!strcasecmp(w, "DUMP")) lab.dump = v; else return false;
    }
    lab_middle = save_middle; return true;
}
// The monitor's size follows the setting. A monitor is dark for a second or two while it changes, so only when it has to
static int start_w, start_h;
static void follow_size(void) {
    int w = start_w, h = start_h; static int had_w, had_h; if (!screen) return;
    render_wants(&w, &h); if (w == had_w && h == had_h) return;
    had_w = w; had_h = h; if (kms_size(w, h, &w, &h)) { out_w = w; out_h = h; render_out(w, h); }
}
static void frame_over(void) { follow_size(); static double due; trace_frame(lstats.resent); if (web_port) web_frame(); if (view_port) view_frame(); if (pace) { double t = now(); if (due > t) usleep((useconds_t)((due - t) * 1e6)); due = (due > t - pace ? due : t) + pace; } }
// Before the first game: what this is, and where the settings are. Drawn again only when a line changes, such as once Wi-Fi is there.
static void waiting_screen(void) {
    static char l[4][64], last[4][64]; static double next; double t = now(); if (t < next) return;
    next = t + 2; int n = 0; memset(l, 0, sizeof l);
    snprintf(l[n++], 64, "Waiting for a game"); snprintf(l[n++], 64, "Glide ISA renderer %s  Build %s", GLIDE_PI_VERSION, BUILD);
    FILE *f = fopen("/proc/device-tree/model", "r"); if (f) { if (fgets(l[n], 53, f)) n++; fclose(f); }
    struct ifaddrs *all, *a; const struct sockaddr_in *best = NULL;
    if (web_port && !getifaddrs(&all)) {
        for (a = all; a; a = a->ifa_next) if (a->ifa_addr && a->ifa_addr->sa_family == AF_INET && !(a->ifa_flags & IFF_LOOPBACK)) { const struct sockaddr_in *s = (const struct sockaddr_in *)a->ifa_addr; if ((ntohl(s->sin_addr.s_addr) >> 16) != 0xa9fe && (!best || !strncmp(a->ifa_name, "wlan", 4))) best = s; }
        char ip[INET_ADDRSTRLEN]; if (best && inet_ntop(AF_INET, &best->sin_addr, ip, sizeof ip)) { if (web_port == 80) snprintf(l[n++], 64, "Settings: http://%s", ip); else snprintf(l[n++], 64, "Settings: http://%s:%d", ip, web_port); }
        freeifaddrs(all);
    }
    if (!memcmp(l, last, sizeof l)) return;
    memcpy(last, l, sizeof l); const char *say[4] = { l[0], l[1], l[2], l[3] }; intro_wait(say, n);
}
static FILE *answers;
static void answer_file(const uint32_t *p, uint32_t n) { fwrite(p, 4, n, answers); fflush(answers); }

static void *link_thread(void *arg) {
    (void)arg;
    cpu_set_t c; CPU_ZERO(&c); CPU_SET(3, &c);
    pthread_setaffinity_np(pthread_self(), sizeof c, &c);
    link_run(&stop);
    return NULL;
}

static bool save_ppm(const char *path) {
    static uint8_t px[1024 * 1024 * 4]; int w, h;
    if (!render_read_front(px, &w, &h)) return false;
    FILE *f = fopen(path, "wb");
    if (!f) { perror(path); return false; }
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (int i = 0; i < w * h; i++) fwrite(px + i * 4, 1, 3, f);
    return !fclose(f);
}

static void report(void) {
    static double last; static render_stats_t r; static link_stats_t l;
    double t = now();
    if (!last) last = t;
    if (t - last < 1) return;
    double d = t - last;
    fprintf(stderr, "%5.1f fps  %6.0f tris/s  %5.0f KB/s  draws %u  uploads %u", (rstats.swaps - r.swaps) / d, (rstats.tris - r.tris) / d,
            (double)(rstats.dwords - r.dwords) / 256 / d, rstats.draws - r.draws, rstats.tex_uploads - r.tex_uploads);
    if (rstats.bad || rstats.unknown) fprintf(stderr, "  bad %u unknown %u", rstats.bad, rstats.unknown);
    if (card) fprintf(stderr, "  blocks %llu resent %u errors %u resets %u", (unsigned long long)(lstats.blocks - l.blocks), lstats.resent, lstats.errors, lstats.resets);
    fputc('\n', stderr);
    r = rstats; l = lstats; last = t;
}

static void bench(void) {
    static const struct { int kind, amount; const char *name; } b[] = {
        { BENCH_TRIS, 500, "500 triangles, textured, fogged (a busy ISA frame)" },
        { BENCH_TRIS, 3000, "3,000 triangles (a PCI-class frame)" },
        { BENCH_TRIS, 10000, "10,000 triangles" },
        { BENCH_FILL, 2, "2 full-screen blended layers" },
        { BENCH_FILL, 8, "8 full-screen blended layers" },
        { BENCH_UPLOAD, 1, "one 256x256 texture changed each frame" } };
    printf("renderer: %s\n%-52s %8s %8s %10s\n", glGetString(GL_RENDERER), "640x480", "frames/s", "ms", "CPU ms");
    gs_t g = { 0 };
    demo_setup(&g); render_reset(); render_feed(g.d, g.n);
    for (unsigned i = 0; i < sizeof b / sizeof *b && !stop; i++) {
        double cpu = 0, t0 = 0; int n = 0;
        for (int f = 0; !stop; f++) {
            if (f == 20) { glFinish(); t0 = now(); cpu = 0; n = 0; } // the first frames compile shaders
            g.n = 0; bench_frame(&g, b[i].kind, b[i].amount, f);
            struct timespec a, z; clock_gettime(CLOCK_THREAD_CPUTIME_ID, &a);
            render_feed(g.d, g.n);
            clock_gettime(CLOCK_THREAD_CPUTIME_ID, &z);
            cpu += (z.tv_sec - a.tv_sec) + (z.tv_nsec - a.tv_nsec) * 1e-9; n++;
            if (f % 4 == 3) glFinish();              // stay a few frames ahead, as a driver would
            if (f > 20 && now() - t0 > 3) break;
        }
        glFinish();
        double t = now() - t0;
        printf("%-52s %8.1f %8.2f %10.2f\n", b[i].name, n / t, t / n * 1000, cpu / n * 1000);
        fflush(stdout);
    }
    free(g.d);
}

// The same names and values as GLIDEISA.CFG on the PC. Several in one go: "AA=4,BLOOM=2".
static bool set_look(const char *t) {
    static const struct { const char *name; int shift, bits; } n[] = { { "AA", GS_LOOK_AA }, { "SCALE", GS_LOOK_DOUBLE }, { "SIZE", GS_LOOK_SIZE }, { "FILTER", GS_LOOK_FILTER }, { "SHARP", GS_LOOK_SHARP }, { "COLOR", GS_LOOK_16BIT },
        { "DITHER", GS_LOOK_DITHER }, { "OUTFILTER", GS_LOOK_OUT }, { "BLUR", GS_LOOK_BLUR }, { "DOF", GS_LOOK_DOF }, { "BLOOM", GS_LOOK_BLOOM }, { "VIBRANCE", GS_LOOK_VIB }, { "STATS", GS_LOOK_STATS }, { "STYLE", GS_LOOK_STYLE } };
    static const struct { const char *word; int v; } words[] = { { "FXAA", 1 }, { "MSAA", 2 }, { "4", 2 }, { "TBUFFER", 3 }, { "GAME", 0 }, { "POINT", 1 }, { "BILINEAR", 2 }, { "TRILINEAR", 3 }, { "16", 1 }, { "32", 0 }, { "MONO", 1 }, { "GREEN", 2 }, { "AMBER", 3 }, { "CEL", 4 }, { "VGA", 5 }, { "EGA", 6 }, { "CGA", 7 } };
    char copy[300], *save = NULL; snprintf(copy, sizeof copy, "%s", t);
    for (char *w = strtok_r(copy, ", ", &save); w; w = strtok_r(NULL, ", ", &save)) {
        char *v = strchr(w, '='); if (!v) return false;
        *v++ = 0; int x = atoi(v); bool known = false;
        if (!strcasecmp(w, "SCALE")) x = x == 2;
        else for (unsigned i = 0; i < sizeof words / sizeof *words; i++) if (!strcasecmp(v, words[i].word)) x = words[i].v;
        if (!strcasecmp(w, "AUTHENTIC") && x) { set_look("COLOR=16,DITHER=1,OUTFILTER=1"); known = true; }
        for (unsigned i = 0; i < sizeof n / sizeof *n; i++) if (!strcasecmp(w, n[i].name)) {
            uint32_t mask = ((1u << n[i].bits) - 1) << n[i].shift; known = true;
            render_default_look = (render_default_look & ~mask) | ((uint32_t)x << n[i].shift & mask);
        }
        if (!known) return false;
    }
    return true;
}
// What each setting costs on this GPU: a busy frame, drawn over and over with one thing changed at a time.
static void bench_looks(void) {
    static const char *const l[] = { "STATS=0", "AUTHENTIC=1", "COLOR=16,DITHER=1,OUTFILTER=2", "AA=FXAA", "AA=MSAA", "AA=TBUFFER", "SCALE=2", "FILTER=TRILINEAR", "BLOOM=2", "BLUR=2", "DOF=2", "VIBRANCE=2", "STYLE=MONO", "STYLE=CEL", "STYLE=VGA", "STYLE=CGA", "STATS=2",
        "AA=MSAA,FILTER=TRILINEAR,BLOOM=1,VIBRANCE=1", "SCALE=2,FILTER=TRILINEAR" };
    printf("renderer: %s\n%-46s %10s %10s\n", glGetString(GL_RENDERER), "the demo scene at 640x480", "frames/s", "ms");
    gs_t g = { 0 };
    for (unsigned i = 0; i < sizeof l / sizeof *l && !stop; i++) {
        render_default_look = 0; set_look(l[i]);
        g.n = 0; demo_setup(&g); render_reset(); render_feed(g.d, g.n);
        double t0 = 0; int n = 0;
        for (int f = 0; !stop; f++) {
            if (f == 20) { glFinish(); t0 = now(); n = 0; }
            g.n = 0; demo_frame(&g, f); render_feed(g.d, g.n); n++;
            if (f % 4 == 3) glFinish();
            if (f > 20 && now() - t0 > 3) break;
        }
        glFinish(); double t = now() - t0;
        printf("%-46s %10.1f %10.2f\n", i ? l[i] : "nothing added", n / t, t / n * 1000); fflush(stdout);
    }
    free(g.d);
}

static void usage(void) {
    puts("glide_pi [mode] [options]\n"
         "modes:   --card            draw what the card sends (default)\n"
         "         --demo            built-in test scene\n"
         "         --play FILE       a recorded stream (- for standard input)\n"
         "         --loop            with --play: start again at the end\n"
         "         --follow          with --play: wait for more at the end of the file\n"
         "         --answers FILE    with --play: write what goes back to the PC to a file\n"
         "         --intro           the start-up animation\n"
         "         --waiting         the screen before the first game, for 10 seconds\n"
         "         --bench           measure the GPU, nothing shown\n"
         "         --looks           measure what each picture setting costs, nothing shown\n"
         "         --link-speed      measure how fast the pins can be read, no card needed\n"
         "options: --mode WxH        HDMI mode (default 640x480 if the display has it)\n"
         "         --offscreen       no display\n"
         "         --frames N        stop after N frames\n"
         "         --shot FILE.ppm   save the last frame\n"
         "         --shots PREFIX    save every frame, as PREFIX0001.ppm and so on\n"
         "         --record FILE     also write the stream to a file\n"
         "         --web PORT        a page to change the picture from a phone while a game runs. Try --play FILE --loop --web 8080 --pace 30\n"
         "         --recordings DIR  where the page's Record button puts its files (default with --card --web: /var/lib/glide_pi)\n"
         "         --view PORT       send the pictures over the network, for tools/dosbox\n"
         "         --pace N          with --play: N frames a second, as a game would\n"
         "         --lab A=B,C=D     experiments: BUMP, DETAIL, AO (0 to 3), BETWEEN=1, NIGHT=1, TORCH=1 or 2, ENLARGE=2 or 4, PACK=folder, DUMP=folder\n"
         "         --set A=B,C=D     picture settings, as in GLIDEISA.CFG, for games that send none:\n"
         "                           AUTHENTIC AA SCALE SIZE FILTER SHARP COLOR DITHER OUTFILTER BLUR DOF BLOOM VIBRANCE STYLE STATS\n"
         "         --link-delay N    slow the card link down\n"
         "         --link-pins       read the card's pins one at a time, not with the SMI hardware\n"
         "         --no-sheet       every texture by itself, as before 0.38. To compare\n"
         "         --any-start       let a game raise the Pi's speed after a restart too, and in the normal system. For testing\n"
         "         --stats           print speeds once a second");
}

int main(int argc, char **argv) {
    enum { CARD, DEMO, PLAY, BENCH, LOOKS, INTRO, WAITING } mode = CARD;
    const char *file = NULL, *shot = NULL, *keep = NULL; int want_w = 0, want_h = 0, w = 640, h = 480; unsigned frames = 0, fbo = 0;
    bool offscreen = false, stats = false, follow = false, loop = false, link_pins = false;
    for (int i = 1; i < argc; i++) {
        const char *a = argv[i], *v = i + 1 < argc ? argv[i + 1] : NULL;
        if (!strcmp(a, "--version")) { puts("Renderer " GLIDE_PI_VERSION "   Build " BUILD); return 0; }
        if (!strcmp(a, "--card")) mode = CARD;
        else if (!strcmp(a, "--demo")) mode = DEMO;
        else if (!strcmp(a, "--bench")) mode = BENCH;
        else if (!strcmp(a, "--looks")) mode = LOOKS;
        else if (!strcmp(a, "--intro")) mode = INTRO;
        else if (!strcmp(a, "--waiting")) mode = WAITING;
        else if (v && !strcmp(a, "--lab")) { if (!set_lab(v)) { fprintf(stderr, "not understood: %s\n", v); return 2; } i++; }
        else if (v && !strcmp(a, "--set")) { if (!set_look(v)) { fprintf(stderr, "not understood: %s\n", v); return 2; } i++; }
        else if (!strcmp(a, "--link-speed")) {
            if (!gpio_open()) return 1;
            printf("card link: up to %.1f MB/s, reading the pins one at a time\n", link_speed());
            if (smi_open()) { link_smi = 0; printf("card link: up to %.1f MB/s with the Pi's SMI hardware, as the card uses it\n", link_speed()); }
            else puts("card link: no SMI hardware. It needs root: try sudo");
            gpio_close(); return 0; }
        else if (v && !strcmp(a, "--web")) { web_port = atoi(v); i++; }
        else if (v && !strcmp(a, "--view")) { view_port = atoi(v); i++; }
        else if (v && !strcmp(a, "--pace")) { pace = 1 / atof(v); i++; }
        else if (v && !strcmp(a, "--recordings")) { keep = v; i++; }
        else if (!strcmp(a, "--link-pins")) link_pins = true;
        else if (!strcmp(a, "--no-sheet")) render_sheet = 0;
        else if (!strcmp(a, "--any-start")) any_start = true;
        else if (!strcmp(a, "--offscreen")) offscreen = true;
        else if (!strcmp(a, "--stats")) stats = true;
        else if (!strcmp(a, "--follow")) follow = true;
        else if (!strcmp(a, "--loop")) loop = true;
        else if (v && !strcmp(a, "--answers")) { if (!(answers = fopen(v, "wb"))) { perror(v); return 1; } render_answer = answer_file; i++; }
        else if (v && !strcmp(a, "--play")) { mode = PLAY; file = v; i++; }
        else if (v && !strcmp(a, "--mode") && sscanf(v, "%dx%d", &want_w, &want_h) == 2) i++;
        else if (v && !strcmp(a, "--frames")) { frames = (unsigned)atoi(v); i++; }
        else if (v && !strcmp(a, "--shot")) { shot = v; i++; }
        else if (v && !strcmp(a, "--shots")) { every = v; i++; }
        else if (v && !strcmp(a, "--record")) { if (!(record = fopen(v, "wb"))) { perror(v); return 1; } i++; }
        else if (v && !strcmp(a, "--link-delay")) { link_extra_reads = atoi(v); i++; }
        else { usage(); return strcmp(a, "--help") ? 2 : 0; }
    }
    lab.now = offscreen && !web_port;
    signal(SIGINT, on_signal); signal(SIGTERM, on_signal);
    screen = !offscreen && mode != BENCH && mode != LOOKS;
    if (screen ? !kms_open(want_w, want_h, &w, &h) : !offscreen_open(want_w ? want_w : w, want_h ? want_h : h, &fbo)) { if (screen) kms_close(); return 1; }
    if (!screen && want_w) { w = want_w; h = want_h; }
    if (!render_init(w, h, fbo, present)) { fprintf(stderr, "the renderer did not start\n"); kms_close(); return 1; }

    out_w = start_w = w; out_h = start_h = h;
    if (!keep && web_port && mode == CARD) keep = "/var/lib/glide_pi";
    if (keep && !trace_open(keep)) fprintf(stderr, "recordings: cannot write to %s\n", keep);
    if (web_port && !web_start(web_port)) return 1;
    if (view_port && !view_start(view_port)) return 1;
    int rc = 0; pthread_t th;
    if (mode == BENCH) bench();
    else if (mode == LOOKS) bench_looks();
    else if (mode == INTRO) {
        if (every) intro_time = steady_time;
        double t0 = now(), from = intro_time();
        for (intro_command(1); !stop && intro_on() && intro_time() - from < 2.6 && (!frames || intro_shown() < frames);) intro_tick();
        if (!stop) intro_command(0);
        glFinish(); printf("%u frames in %.2f s\n", intro_shown(), now() - t0);
    } else if (mode == WAITING) { waiting_screen(); if (every) save_output(); for (unsigned i = 0; screen && !stop && i < 100; i++) usleep(100000);
    } else if (mode == DEMO) {
        gs_t g = { 0 }; demo_setup(&g);
        for (int f = 0; !stop && (!frames || rstats.swaps < frames); f++) {
            demo_frame(&g, f);
            render_feed(g.d, g.n); frame_over();
            if (record) fwrite(g.d, 4, g.n, record);
            g.n = 0;
            if (stats) report();
        }
        free(g.d);
    } else if (mode == PLAY) {
        FILE *f = strcmp(file, "-") ? fopen(file, "rb") : stdin;
        static uint32_t buf[1024]; size_t n; double t0 = 0; unsigned s0 = 0; uint64_t d0 = 0, done = 0;      // timed from the first frame on, after the textures
        if (!f) { perror(file); rc = 1; }
        while (f && !stop && (!frames || rstats.swaps < frames)) {
            if (follow) {                        // only whole dwords, as the file may end anywhere
                long at = ftell(f); n = fread(buf, 1, sizeof buf, f) / 4;
                if (!n) { fseek(f, at, SEEK_SET); clearerr(f); usleep(200); continue; }
                fseek(f, at + (long)n * 4, SEEK_SET);
            } else if (!(n = fread(buf, 4, (frames && rstats.swaps + 1 >= frames) || web_port ? 64 : 1024, f))) {
                if (!loop || !done) break;
                rewind(f); continue;
            }
            uint32_t before = rstats.swaps; trace_feed(buf, n, false); render_feed(buf, n); done += n; if (stats) report(); if (rstats.swaps != before) frame_over();
            if (!t0 && rstats.swaps) { t0 = now(); s0 = rstats.swaps; d0 = done; }
        }
        if (f && !follow && !shot && !every && rstats.swaps > s0) {
            glFinish(); double d = now() - t0;
            printf("%u frames in %.1f s: %.1f frames/s, %.0f KB a frame%s\n", rstats.swaps - s0, d, (rstats.swaps - s0) / d, (double)(done - d0) / 256 / (rstats.swaps - s0), screen ? ", held to the monitor's speed" : "");
        }
    } else if (!gpio_open()) rc = 1;
    else {
        card = true; render_answer = link_answer; render_intro = intro_command; render_speed = speed_command; speed_sum = speed_work; speed_init(any_start);
        if (!link_pins && smi_open()) link_smi = 0;
        fprintf(stderr, "card link: %s\n", link_smi < 0 ? "reading the pins one at a time" : "SMI");
        if (pthread_create(&th, NULL, link_thread, NULL)) { perror("thread"); gpio_close(); kms_close(); return 1; }
        for (unsigned quiet = 0; !stop && (!frames || rstats.swaps < frames);) {
            uint32_t n; bool reset; intro_tick(); speed_tick(rstats.swaps); post_note = speed_note(); const uint32_t *d = link_peek(&n, &reset);
            trace_wait(!d); if (!d) { if (++quiet == 50) render_pause(); if (screen && !*render_name() && !rstats.swaps && quiet > 500 && !intro_on()) waiting_screen(); usleep(quiet > 10000 ? 1000 : 100); if (stats) report(); continue; }
            quiet = 0; trace_feed(d, n, reset);
            if (reset) render_reset();
            uint32_t before = rstats.swaps; render_feed(d, n); if (rstats.swaps != before) frame_over();
            if (record) fwrite(d, 4, n, record);
            link_pop();
            if (stats) report();
        }
        speed_end(); stop = true; pthread_join(th, NULL); gpio_close();
    }
    if (shot && !save_ppm(shot)) rc = 1;
    if (record) fclose(record);
    trace_close();
    if (rstats.bad || rstats.unknown) fprintf(stderr, "%u damaged and %u unknown commands were skipped\n", rstats.bad, rstats.unknown);
    kms_close();
    return rc;
}
