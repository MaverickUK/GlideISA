#define _GNU_SOURCE
#include "web.h"
#include <arpa/inet.h>
#include <dirent.h>
#include <fcntl.h>
#include <math.h>
#include <poll.h>
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/mount.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>
#include "glide_stream.h"
#include "lab.h"
#include "names.h"
#include "post.h"
#include "render.h"
#include "trace.h"
#include "web_page.h"

// Everything the page can change. The words are in the order of the values.
// bits 0: any number of the words at once, each a bit of the value
typedef struct { const char *name, *group, *title, *words; int shift, bits; int *lab; } item_t;
static const item_t items[] = {
    { "AA", "Smoothness", "Antialiasing", "Off|FXAA|4x multisample|4x T-Buffer", GS_LOOK_AA, NULL }, { "SIZE", "Smoothness", "Resolution", "Game's|800 x 600|1024 x 768|Double", GS_LOOK_SIZE, NULL },
    { "FILTER", "Smoothness", "Texture filter", "Game's|Pixels|Bilinear|Trilinear", GS_LOOK_FILTER, NULL }, { "SHARP", "Smoothness", "Texture sharpness", "Normal|1|2|3", GS_LOOK_SHARP, NULL },
    { "COLOR", "Colour", "Colour depth", "32-bit|16-bit", GS_LOOK_16BIT, NULL }, { "DITHER", "Colour", "Dithering", "Off|On", GS_LOOK_DITHER, NULL }, { "OUTFILTER", "Colour", "Output filter", "None|Voodoo 1/2|Voodoo 3", GS_LOOK_OUT, NULL },
    { "VIBRANCE", "Colour", "Digital vibrance", "Off|Low|Medium|High", GS_LOOK_VIB, NULL }, { "STYLE", "Colour", "Picture style", "Normal|Mono|Green|Amber|Cel|VGA|EGA|CGA", GS_LOOK_STYLE, NULL },
    { "BLUR", "Effects", "Motion blur", "Off|Low|Medium|High", GS_LOOK_BLUR, NULL }, { "DOF", "Effects", "Depth of field", "Off|Low|Medium|High", GS_LOOK_DOF, NULL }, { "BLOOM", "Effects", "Bloom", "Off|Low|Medium|High", GS_LOOK_BLOOM, NULL },
    { "BUMP", "Experiments", "Bump mapping", "Off|Low|Medium|High", 0, 2, &lab.bump }, { "DETAIL", "Experiments", "Detail textures", "Off|Low|Medium|High", 0, 2, &lab.detail }, { "AO", "Experiments", "Ambient occlusion", "Off|Low|Medium|High", 0, 2, &lab.ao }, { "BETWEEN", "Experiments", "Frame generation", "Off|On", 0, 1, &lab.between },
    { "NIGHT", "Game-specific", "Grand Theft Auto (night and headlights)", "Off|On", 0, 1, &lab.night }, { "TORCH", "Game-specific", "Tomb Raider (torch, shadows and lit gunfire)", "Off|On|With shadows", 0, 2, &lab.torch },
    { "STATS", "Debug", "Figures on the monitor", "Frame rate|ISA bus|Triangles|Pi processor|Pi graphics|Pi temperature|Active effects", 0, 0, &lab.show }, { "BADGE", "Debug", "Glide ISA badge on the monitor", "Off|Bottom left|Top right", 0, 2, &lab.badge } };
#define ITEMS (sizeof items / sizeof *items)

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER; static pthread_cond_t taken = PTHREAD_COND_INITIALIZER;
static bool changed, want_picture, back_to_game; static int wanted[ITEMS]; static bool touched[ITEMS];          // guarded by lock, as is everything below
static int now_[ITEMS]; static double fps, kbs, tris; static double last_frame;
#define SW 320
#define SH 240
static uint8_t shot[54 + SW * SH * 3]; static unsigned shot_no;
#define BIG 1024                                         // a screenshot: every pixel, up to this many each way
static uint8_t full[54 + BIG * BIG * 3]; static size_t full_n; static unsigned full_no; static bool want_full; static char game[40];
static size_t bmp(uint8_t *o, const uint8_t *px, int w, int h, int W, int H, const uint8_t *light) {      // px: w x h, top row first. o: W x H
    size_t row = ((size_t)W * 3 + 3) & ~(size_t)3, n = 54 + row * (size_t)H; memset(o, 0, 54); o[0] = 'B'; o[1] = 'M'; o[10] = 54; o[14] = 40; o[26] = 1; o[28] = 24;
    for (int i = 0; i < 4; i++) { o[2 + i] = (uint8_t)(n >> 8 * i); o[18 + i] = (uint8_t)(W >> 8 * i); o[22 + i] = (uint8_t)(H >> 8 * i); }
    for (int y = 0; y < H; y++) { uint8_t *q = o + 54 + row * (size_t)y; for (int x = 0; x < W; x++, q += 3) { const uint8_t *p = px + ((H - 1 - y) * h / H * w + x * w / W) * 4; q[0] = light[p[2]]; q[1] = light[p[1]]; q[2] = light[p[0]]; } }
    return n;
}
void web_title(const char *program, char *to, size_t room) {      // DEMOFX.EXE: Grand Theft Auto. One we do not know: Carnage for CARNAGE.EXE
    size_t n = strlen(program); if (n > 4 && program[n - 4] == '.') n -= 4;
    for (size_t i = 0; i < sizeof names / sizeof *names; i++) if (strlen(names[i].program) == n && !strncasecmp(names[i].program, program, n)) { snprintf(to, room, "%s", names[i].title); return; }
    snprintf(to, room, "%.*s", (int)n, program); bool shouts = true; for (const char *c = to; *c; c++) shouts &= !(*c >= 'a' && *c <= 'z');
    if (shouts) for (char *c = to; *c && *++c;) if (*c >= 'A' && *c <= 'Z') *c = (char)(*c + 32);
}
static double clock_now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }
static bool is_size(unsigned i) { return !strcmp(items[i].name, "SIZE"); }
static int value(uint32_t look, unsigned i) { return is_size(i) && !GS_LOOK_GET(look, GS_LOOK_SIZE) && GS_LOOK_GET(look, GS_LOOK_DOUBLE) ? 3 :      // SCALE=2 in the game's settings
     items[i].lab == &lab.show ? post_show(look) : items[i].lab ? *items[i].lab : (int)(look >> items[i].shift & ((1u << items[i].bits) - 1)); }

bool web_set(const char *name, const char *v) {
    if (!strcasecmp(name, "GAME")) { pthread_mutex_lock(&lock); back_to_game = changed = true; pthread_mutex_unlock(&lock); return true; }
    for (unsigned i = 0; i < ITEMS; i++) if (!strcasecmp(items[i].name, name)) {
        int most = 0, n = atoi(v); for (const char *c = items[i].words; *c; c++) most += *c == '|';
        if (!items[i].bits) most = (2 << most) - 1;
        if (*v < '0' || *v > '9' || n > most) return false;
        pthread_mutex_lock(&lock); wanted[i] = n; touched[i] = changed = true; pthread_mutex_unlock(&lock); return true;
    }
    return false;
}

void web_frame(void) {
    static double t0; static uint32_t s0, n0; static uint64_t d0; double t = clock_now();
    if (pthread_mutex_trylock(&lock)) return;            // never wait for the page
    last_frame = t;
    if (t - t0 >= 1) { double d = t - t0; if (t0 && rstats.swaps > s0) { fps = (rstats.swaps - s0) / d; kbs = (double)(rstats.dwords - d0) / 256 / d; tris = (double)(rstats.tris - n0) / (rstats.swaps - s0); } t0 = t; s0 = rstats.swaps; n0 = rstats.tris; d0 = rstats.dwords; }
    if (changed) {
        lab_t before = lab; uint32_t l = render_look();
        for (unsigned i = 0; i < ITEMS; i++) if (touched[i] && !back_to_game) { if (items[i].lab) *items[i].lab = wanted[i]; else l = (l & ~(((1u << items[i].bits) - 1) << items[i].shift)) | (uint32_t)wanted[i] << items[i].shift; if (touched[i] && is_size(i)) l &= ~(uint32_t)GS_LOOK_PUT(1, GS_LOOK_DOUBLE); }
        if (back_to_game) { lab.bump = lab.ao = lab.detail = lab.between = lab.night = lab.torch = 0; }
        memset(touched, 0, sizeof touched); changed = false;
        render_change(l, !back_to_game, memcmp(&before, &lab, sizeof lab) != 0); back_to_game = false;
    }
    for (unsigned i = 0; i < ITEMS; i++) now_[i] = value(render_look(), i);
    web_title(render_name(), game, sizeof game);
    if (want_picture || want_full) {
        static uint8_t light[256]; render_light(light);
        static uint8_t px[1024 * 1024 * 4]; int w, h;
        if (render_read_front(px, &w, &h)) {
            if (want_picture) { bmp(shot, px, w, h, SW, SH, light); shot_no++; }
            if (want_full) { full_n = bmp(full, px, w, h, w, h, light); full_no++; }
        }
        want_picture = want_full = false; pthread_cond_broadcast(&taken);
    }
    pthread_mutex_unlock(&lock);
}

static void reply(int s, const char *status, const char *type, const void *body, size_t n) {
    char h[300]; int k = snprintf(h, sizeof h, "HTTP/1.1 %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\nCache-Control: no-store\r\nConnection: close\r\nX-Content-Type-Options: nosniff\r\nX-Frame-Options: DENY\r\n\r\n", status, type, n);
    if (send(s, h, (size_t)k, MSG_NOSIGNAL) != k) return;
    for (const char *p = body; n;) { ssize_t did = send(s, p, n, MSG_NOSIGNAL); if (did <= 0) return; p += did; n -= (size_t)did; }
}
// How busy the Pi is, in percent, -1 = not known. Only worked out while somebody has the page open, or a game shows it on the monitor.
// Processor: our busiest thread, since one thread cannot use more than one core. Not the one that reads the card: it has core 3 to itself, and counts as busy while it waits.
// Graphics: this GPU counts nothing by itself, but the kernel shows its registers, and one of them says whether it is binning or drawing now. So: look 50 times
// a second, at uneven times, or the looks fall in step with the frames. The figure is smoothed over about 3 seconds.
static int cpu_busy = -1, gpu_busy = -1; static double asked;      // guarded by lock
static bool reads_card(int tid) { cpu_set_t c; CPU_ZERO(&c); return !sched_getaffinity(tid, sizeof c, &c) && CPU_COUNT(&c) == 1 && CPU_ISSET(3, &c); }
static int busiest(double seconds) {
    enum { MOST = 32 }; static struct { int tid; unsigned long used; } was[MOST], is[MOST]; int n = 0, best = 0; DIR *d = opendir("/proc/self/task"); if (!d) return -1;
    for (struct dirent *e; (e = readdir(d)) && n < MOST;) {
        char p[300], b[512]; int tid = atoi(e->d_name); unsigned long u, k; if (!tid || reads_card(tid)) continue;
        snprintf(p, sizeof p, "/proc/self/task/%d/stat", tid); FILE *f = fopen(p, "r"); if (!f) continue;
        size_t got = fread(b, 1, sizeof b - 1, f); fclose(f); b[got] = 0; char *q = strrchr(b, ')');
        if (!q || sscanf(q + 1, " %*c %*d %*d %*d %*d %*d %*u %*u %*u %*u %*u %lu %lu", &u, &k) != 2) continue;
        is[n].tid = tid; is[n].used = u + k;
        for (int i = 0; i < MOST; i++) if (was[i].tid == tid) { int v = (int)((double)(u + k - was[i].used) * 100 / (double)sysconf(_SC_CLK_TCK) / seconds + 0.5); if (v > best) best = v; }
        n++;
    }
    closedir(d); memset(was, 0, sizeof was); memcpy(was, is, (size_t)n * sizeof *is); return best > 100 ? 100 : best;
}
static int drawing_now(void) {                          // 1, 0, or -1: cannot tell
    static const char path[] = "/sys/kernel/debug/dri/0/v3d_regs"; static bool tried; char b[4096]; int f = open(path, O_RDONLY | O_CLOEXEC);
    if (f < 0 && !tried) { tried = true; if (!mount("debugfs", "/sys/kernel/debug", "debugfs", 0, NULL)) f = open(path, O_RDONLY | O_CLOEXEC); }
    if (f < 0) return -1;
    ssize_t n = read(f, b, sizeof b - 1); close(f); if (n <= 0) return -1;
    b[n] = 0; char *p = strstr(b, "V3D_PCS = "); return p ? (strtoul(p + 10, NULL, 16) & 15) != 0 : -1;
}
static void *watch(void *arg) {
    (void)arg; cpu_set_t c; CPU_ZERO(&c); for (int i = 0; i < 3; i++) CPU_SET(i, &c); pthread_setaffinity_np(pthread_self(), sizeof c, &c); setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 10);
    unsigned seed = 1; double smooth = -1;
    for (bool fresh = true;;) {
        pthread_mutex_lock(&lock); double at = clock_now(); bool idle = (!asked || at - asked > 5) && !(post_busy && at - last_frame < 2); if (idle) cpu_busy = gpu_busy = post_cpu = post_gpu = -1; pthread_mutex_unlock(&lock);
        if (idle) { fresh = true; smooth = -1; sleep(1); continue; }
        if (fresh) busiest(1);
        double t = clock_now(); int looks = 0, yes = 0, now = 0;
        while (clock_now() - t < 1) { if (now >= 0 && (now = drawing_now()) >= 0) { looks++; yes += now; } usleep(10000 + (useconds_t)rand_r(&seed) % 20000); }
        int cpu = busiest(clock_now() - t); fresh = false;
        pthread_mutex_lock(&lock); cpu_busy = cpu; smooth = !looks ? -1 : smooth < 0 ? yes * 100.0 / looks : smooth * 0.6 + yes * 40.0 / looks; gpu_busy = smooth < 0 ? -1 : (int)(smooth + 0.5); post_cpu = cpu_busy; post_gpu = gpu_busy; pthread_mutex_unlock(&lock);
    }
    return NULL;
}
static void state(int s) {
    static char b[9000]; int n = 0, temp = 0; FILE *f = fopen("/sys/class/thermal/thermal_zone0/temp", "r"); if (f) { if (fscanf(f, "%d", &temp) != 1) temp = 0; fclose(f); }
    pthread_mutex_lock(&lock); asked = clock_now(); bool live = asked - last_frame < 2;
    n += snprintf(b + n, sizeof b - (size_t)n, "{\"playing\":%s,\"game\":\"%s\",\"fps\":%.1f,\"kbs\":%.0f,\"tris\":%.0f,\"temp\":%d,\"cpu\":%d,\"gpu\":%d,\"items\":[", live ? "true" : "false", live ? game : "", live ? fps : 0, live ? kbs : 0, live ? tris : 0, temp / 1000, cpu_busy, gpu_busy);
    for (unsigned i = 0; i < ITEMS; i++) n += snprintf(b + n, sizeof b - (size_t)n, "%s{\"name\":\"%s\",\"group\":\"%s\",\"title\":\"%s\",\"words\":\"%s\",\"many\":%s,\"value\":%d}", i ? "," : "", items[i].name, items[i].group, items[i].title, items[i].words, items[i].bits ? "false" : "true", touched[i] ? wanted[i] : now_[i]);
    pthread_mutex_unlock(&lock);
    static const char *const doing[] = { "none", "off", "armed", "on" }; char why[80]; uint64_t bytes; trace_state_t rec = trace_state(&bytes, why, sizeof why);
    n += snprintf(b + n, sizeof b - (size_t)n, "],\"record\":{\"state\":\"%s\",\"bytes\":%llu,\"why\":\"%s\"}}", doing[rec], (unsigned long long)bytes, why); reply(s, "200 OK", "application/json", b, (size_t)n);
}
static void picture(int s) {
    static uint8_t copy[sizeof shot]; struct timespec t; clock_gettime(CLOCK_REALTIME, &t); t.tv_sec += 2;
    pthread_mutex_lock(&lock); unsigned was = shot_no; want_picture = true; int late = 0; while (shot_no == was && !late) late = pthread_cond_timedwait(&taken, &lock, &t);
    want_picture = false; bool have = shot_no > 0; memcpy(copy, shot, sizeof copy); pthread_mutex_unlock(&lock);
    if (have) reply(s, "200 OK", "image/bmp", copy, sizeof copy); else reply(s, "503 Service Unavailable", "text/plain", "no picture yet", 14);
}
static void screenshot(int s) {                         // never an old one, unlike the small picture
    static uint8_t copy[sizeof full]; size_t n = 0; struct timespec t; clock_gettime(CLOCK_REALTIME, &t); t.tv_sec += 2;
    pthread_mutex_lock(&lock); unsigned was = full_no; want_full = true; int late = 0; while (full_no == was && !late) late = pthread_cond_timedwait(&taken, &lock, &t);
    want_full = false; if (full_no != was) memcpy(copy, full, n = full_n); pthread_mutex_unlock(&lock);
    if (n) reply(s, "200 OK", "image/bmp", copy, n); else reply(s, "503 Service Unavailable", "text/plain", "no game is drawing", 18);
}
// A recording can be hundreds of MB: a thread of its own, so that the page goes on working.
typedef struct { int s, f; uint64_t n; char name[62]; } file_t;
static void *send_file(void *arg) {
    file_t *t = arg; static __thread char b[65536]; setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 10); cpu_set_t c; CPU_ZERO(&c); for (int i = 0; i < 3; i++) CPU_SET(i, &c); pthread_setaffinity_np(pthread_self(), sizeof c, &c);
    struct timeval w = { 30, 0 }; setsockopt(t->s, SOL_SOCKET, SO_SNDTIMEO, &w, sizeof w);
    int k = snprintf(b, sizeof b, "HTTP/1.1 200 OK\r\nContent-Type: application/octet-stream\r\nContent-Disposition: attachment; filename=\"%s\"\r\nContent-Length: %llu\r\nCache-Control: no-store\r\nConnection: close\r\nX-Content-Type-Options: nosniff\r\n\r\n", t->name, (unsigned long long)t->n);
    bool ok = send(t->s, b, (size_t)k, MSG_NOSIGNAL) == k;
    while (ok && t->n) { ssize_t n = read(t->f, b, t->n < sizeof b ? (size_t)t->n : sizeof b); if (n <= 0) break; for (ssize_t d = 0; ok && d < n;) { ssize_t g = send(t->s, b + d, (size_t)(n - d), MSG_NOSIGNAL); ok = g > 0; d += g; } t->n -= (uint64_t)n; }
    shutdown(t->s, SHUT_WR); close(t->s); close(t->f); free(t); return NULL;
}
static bool sends(int s, const char *name) {             // true: the thread has the connection now
    uint64_t n; int f = trace_read(name, &n); file_t *t = f < 0 ? NULL : malloc(sizeof *t); pthread_t th;
    if (t) { *t = (file_t){ .s = dup(s), .f = f, .n = n }; snprintf(t->name, sizeof t->name, "%.61s", name); if (t->s >= 0 && !pthread_create(&th, NULL, send_file, t)) { pthread_detach(th); return true; } if (t->s >= 0) close(t->s); free(t); }
    if (f >= 0) close(f);
    return false;
}
static void give(int s, const char *type, char *b, size_t n) { if (b) reply(s, "200 OK", type, b, n); else reply(s, "503 Service Unavailable", "text/plain", "no memory", 9); free(b); }
static bool answer(int s) {                              // true: leave the connection open, a thread is using it
    char r[4096]; size_t n = 0; char *end = NULL;
    while (n < sizeof r - 1) { ssize_t k = recv(s, r + n, sizeof r - 1 - n, 0); if (k <= 0) return false; n += (size_t)k; r[n] = 0; if ((end = strstr(r, "\r\n\r\n"))) break; }
    if (!end) { reply(s, "431 Request Header Fields Too Large", "text/plain", "", 0); return false; }
    char file[62], tail; bool ours = strcasestr(r, "\r\nX-Glide: 1\r\n");      // the header can only come from our own page: other sites are not allowed to add it
    if (!strncmp(r, "GET / ", 6)) reply(s, "200 OK", "text/html; charset=utf-8", web_page, sizeof web_page - 1);
    else if (!strncmp(r, "GET /favicon.ico ", 17)) reply(s, "200 OK", "image/png", web_icon, sizeof web_icon);
    else if (!strncmp(r, "GET /apple-touch-icon", 21)) reply(s, "200 OK", "image/png", web_icon_big, sizeof web_icon_big);
    else if (!strncmp(r, "GET /state ", 11)) state(s);
    else if (!strncmp(r, "GET /screenshot", 15)) screenshot(s);
    else if (!strncmp(r, "GET /picture", 12)) picture(s);
    else if (!strncmp(r, "GET /log.csv", 12) && (r[12] == ' ' || r[12] == '?')) { unsigned after = 0; size_t k = 0; sscanf(r + 12, "?after=%u", &after); char *b = trace_log(after, &k); give(s, "text/csv", b, k); }
    else if (!strncmp(r, "GET /recordings ", 16)) { size_t k = 0; char *b = trace_list(&k); give(s, "application/json", b, k); }
    else if (sscanf(r, "GET /recording/%61[A-Za-z0-9_.-]%c", file, &tail) == 2 && tail == ' ') { if (sends(s, file)) return true; reply(s, "404 Not Found", "text/plain", "not here", 8); }
    else if (!strncmp(r, "POST /record/", 13)) { bool ok = ours && (r[13] == '0' || r[13] == '1') && r[14] == ' ' && trace_record(r[13] == '1'); reply(s, ok ? "200 OK" : "400 Bad Request", "text/plain", ok ? "ok" : "no", 2); }
    else if (sscanf(r, "POST /forget/%61[A-Za-z0-9_.-]%c", file, &tail) == 2 && tail == ' ') { bool ok = ours && trace_forget(file); reply(s, ok ? "200 OK" : "400 Bad Request", "text/plain", ok ? "ok" : "no", 2); }
    else if (!strncmp(r, "POST /set/", 10)) {          // /set/NAME/VALUE
        char name[20], v[8]; bool ok = ours && sscanf(r + 10, "%19[A-Za-z]/%7[0-9]%c", name, v, &tail) == 3 && tail == ' ' && web_set(name, v);
        reply(s, ok ? "200 OK" : "400 Bad Request", "text/plain", ok ? "ok" : "no", 2);
    } else reply(s, "404 Not Found", "text/plain", "not here", 8);
    return false;
}
static void *serve(void *arg) {
    int l = (int)(intptr_t)arg; cpu_set_t c; CPU_ZERO(&c); for (int i = 0; i < 3; i++) CPU_SET(i, &c); pthread_setaffinity_np(pthread_self(), sizeof c, &c);       // core 3 reads the card
    setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 10);
    // Browsers open spare connections and say nothing on them. Those wait here, and hold nobody up.
    enum { WAIT = 16 }; struct pollfd q[1 + WAIT] = {{ .fd = l, .events = POLLIN }}; double since[1 + WAIT]; int n = 1;
    for (;;) {
        if (poll(q, (nfds_t)n, n > 1 ? 1000 : -1) < 0) { usleep(100000); continue; }
        bool more = q[0].revents != 0; int kept = 1;
        for (int i = 1; i < n; i++) {
            if (q[i].revents) { if (!answer(q[i].fd)) shutdown(q[i].fd, SHUT_WR); close(q[i].fd); }
            else if (clock_now() - since[i] > 20) close(q[i].fd);
            else { q[kept] = q[i]; since[kept++] = since[i]; }
        }
        n = kept; if (!more) continue;
        int s = accept(l, NULL, NULL); if (s < 0) { usleep(100000); continue; }
        struct timeval t = { 3, 0 }; setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &t, sizeof t); setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &t, sizeof t);
        if (n > WAIT) { close(q[1].fd); n--; memmove(q + 1, q + 2, (size_t)(n - 1) * sizeof *q); memmove(since + 1, since + 2, (size_t)(n - 1) * sizeof *since); }       // full: the oldest goes
        q[n] = (struct pollfd){ .fd = s, .events = POLLIN }; since[n++] = clock_now();
    }
    return NULL;
}
bool web_start(int port) {
    int l = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0), one = 1; struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons((uint16_t)port), .sin_addr.s_addr = htonl(INADDR_ANY) }; pthread_t t;
    if (l < 0) return false;
    setsockopt(l, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    if (bind(l, (struct sockaddr *)&a, sizeof a) || listen(l, 8) || pthread_create(&t, NULL, serve, (void *)(intptr_t)l)) { perror("web page"); close(l); return false; }
    pthread_detach(t); if (!pthread_create(&t, NULL, watch, NULL)) pthread_detach(t);
    fprintf(stderr, "web page on port %d\n", port); return true;
}
