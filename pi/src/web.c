#define _GNU_SOURCE
#include "web.h"
#include <arpa/inet.h>
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>
#include "glide_stream.h"
#include "lab.h"
#include "render.h"
#include "web_page.h"

// Everything the page can change. The words are in the order of the values.
typedef struct { const char *name, *group, *title, *words; int shift, bits; int *lab; } item_t;
static const item_t items[] = {
    { "AA", "Smoothness", "Antialiasing", "Off|FXAA|4x multisample|4x T-Buffer", GS_LOOK_AA, NULL }, { "SCALE", "Smoothness", "Drawing size", "1x|2x", GS_LOOK_DOUBLE, NULL },
    { "FILTER", "Smoothness", "Texture filter", "Game's|Pixels|Bilinear|Trilinear", GS_LOOK_FILTER, NULL }, { "SHARP", "Smoothness", "Texture sharpness", "Normal|1|2|3", GS_LOOK_SHARP, NULL },
    { "COLOR", "Colour", "Colour depth", "32-bit|16-bit", GS_LOOK_16BIT, NULL }, { "DITHER", "Colour", "Dithering", "Off|On", GS_LOOK_DITHER, NULL }, { "OUTFILTER", "Colour", "Output filter", "None|Voodoo 1/2|Voodoo 3", GS_LOOK_OUT, NULL },
    { "VIBRANCE", "Colour", "Digital vibrance", "Off|Low|Medium|High", GS_LOOK_VIB, NULL }, { "STYLE", "Colour", "Picture style", "Normal|Mono|Green|Amber|Cel", GS_LOOK_STYLE, NULL },
    { "BLUR", "Effects", "Motion blur", "Off|Low|Medium|High", GS_LOOK_BLUR, NULL }, { "DOF", "Effects", "Depth of field", "Off|Low|Medium|High", GS_LOOK_DOF, NULL }, { "BLOOM", "Effects", "Bloom", "Off|Low|Medium|High", GS_LOOK_BLOOM, NULL }, { "STATS", "Effects", "Figures on the monitor", "Off|Frame rate|All", GS_LOOK_STATS, NULL },
    { "BUMP", "Experiments", "Bump mapping", "Off|Low|Medium|High", 0, 2, &lab.bump }, { "DETAIL", "Experiments", "Detail textures", "Off|Low|Medium|High", 0, 2, &lab.detail }, { "AO", "Experiments", "Ambient occlusion", "Off|Low|Medium|High", 0, 2, &lab.ao }, { "BETWEEN", "Experiments", "Frame generation", "Off|On", 0, 1, &lab.between } };
#define ITEMS (sizeof items / sizeof *items)

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER; static pthread_cond_t taken = PTHREAD_COND_INITIALIZER;
static bool changed, want_picture, back_to_game; static int wanted[ITEMS]; static bool touched[ITEMS];          // guarded by lock, as is everything below
static int now_[ITEMS]; static double fps, kbs, tris; static double last_frame;
#define SW 320
#define SH 240
static uint8_t shot[54 + SW * SH * 3]; static unsigned shot_no;
static double clock_now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }
static int value(uint32_t look, unsigned i) { return items[i].lab ? *items[i].lab : (int)(look >> items[i].shift & ((1u << items[i].bits) - 1)); }

bool web_set(const char *name, const char *v) {
    if (!strcasecmp(name, "GAME")) { pthread_mutex_lock(&lock); back_to_game = changed = true; pthread_mutex_unlock(&lock); return true; }
    for (unsigned i = 0; i < ITEMS; i++) if (!strcasecmp(items[i].name, name)) {
        int most = 0, n = atoi(v); for (const char *c = items[i].words; *c; c++) most += *c == '|';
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
        for (unsigned i = 0; i < ITEMS; i++) if (touched[i] && !back_to_game) { if (items[i].lab) *items[i].lab = wanted[i]; else l = (l & ~(((1u << items[i].bits) - 1) << items[i].shift)) | (uint32_t)wanted[i] << items[i].shift; }
        if (back_to_game) { lab.bump = lab.ao = lab.detail = lab.between = 0; }
        memset(touched, 0, sizeof touched); changed = false;
        render_change(l, !back_to_game, memcmp(&before, &lab, sizeof lab) != 0); back_to_game = false;
    }
    for (unsigned i = 0; i < ITEMS; i++) now_[i] = value(render_look(), i);
    if (want_picture) {
        static uint8_t px[1024 * 1024 * 4]; int w, h;
        if (render_read_front(px, &w, &h)) {
            static const uint8_t head[54] = { 'B', 'M', 0x36, 0x84, 3, 0, 0, 0, 0, 0, 54, 0, 0, 0, 40, 0, 0, 0, SW & 255, SW >> 8, 0, 0, SH & 255, SH >> 8, 0, 0, 1, 0, 24 };
            memcpy(shot, head, 54);
            for (int y = 0; y < SH; y++) for (int x = 0; x < SW; x++) { const uint8_t *p = px + ((SH - 1 - y) * h / SH * w + x * w / SW) * 4; uint8_t *o = shot + 54 + (y * SW + x) * 3; o[0] = p[2]; o[1] = p[1]; o[2] = p[0]; }
            shot_no++;
        }
        want_picture = false; pthread_cond_broadcast(&taken);
    }
    pthread_mutex_unlock(&lock);
}

static void reply(int s, const char *status, const char *type, const void *body, size_t n) {
    char h[300]; int k = snprintf(h, sizeof h, "HTTP/1.1 %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\nCache-Control: no-store\r\nConnection: close\r\nX-Content-Type-Options: nosniff\r\nX-Frame-Options: DENY\r\n\r\n", status, type, n);
    if (send(s, h, (size_t)k, MSG_NOSIGNAL) != k) return;
    for (const char *p = body; n;) { ssize_t did = send(s, p, n, MSG_NOSIGNAL); if (did <= 0) return; p += did; n -= (size_t)did; }
}
static void state(int s) {
    static char b[6000]; int n = 0, temp = 0; FILE *f = fopen("/sys/class/thermal/thermal_zone0/temp", "r"); if (f) { if (fscanf(f, "%d", &temp) != 1) temp = 0; fclose(f); }
    pthread_mutex_lock(&lock); bool live = clock_now() - last_frame < 2;
    n += snprintf(b + n, sizeof b - (size_t)n, "{\"playing\":%s,\"fps\":%.1f,\"kbs\":%.0f,\"tris\":%.0f,\"temp\":%d,\"items\":[", live ? "true" : "false", live ? fps : 0, live ? kbs : 0, live ? tris : 0, temp / 1000);
    for (unsigned i = 0; i < ITEMS; i++) n += snprintf(b + n, sizeof b - (size_t)n, "%s{\"name\":\"%s\",\"group\":\"%s\",\"title\":\"%s\",\"words\":\"%s\",\"value\":%d}", i ? "," : "", items[i].name, items[i].group, items[i].title, items[i].words, touched[i] ? wanted[i] : now_[i]);
    pthread_mutex_unlock(&lock);
    n += snprintf(b + n, sizeof b - (size_t)n, "]}"); reply(s, "200 OK", "application/json", b, (size_t)n);
}
static void picture(int s) {
    static uint8_t copy[sizeof shot]; struct timespec t; clock_gettime(CLOCK_REALTIME, &t); t.tv_sec += 2;
    pthread_mutex_lock(&lock); unsigned was = shot_no; want_picture = true; int late = 0; while (shot_no == was && !late) late = pthread_cond_timedwait(&taken, &lock, &t);
    want_picture = false; bool have = shot_no > 0; memcpy(copy, shot, sizeof copy); pthread_mutex_unlock(&lock);
    if (have) reply(s, "200 OK", "image/bmp", copy, sizeof copy); else reply(s, "503 Service Unavailable", "text/plain", "no picture yet", 14);
}
static void answer(int s) {
    char r[4096]; size_t n = 0; char *end = NULL;
    while (n < sizeof r - 1) { ssize_t k = recv(s, r + n, sizeof r - 1 - n, 0); if (k <= 0) return; n += (size_t)k; r[n] = 0; if ((end = strstr(r, "\r\n\r\n"))) break; }
    if (!end) { reply(s, "431 Request Header Fields Too Large", "text/plain", "", 0); return; }
    if (!strncmp(r, "GET / ", 6)) reply(s, "200 OK", "text/html; charset=utf-8", web_page, sizeof web_page - 1);
    else if (!strncmp(r, "GET /state ", 11)) state(s);
    else if (!strncmp(r, "GET /picture", 12)) picture(s);
    else if (!strncmp(r, "POST /set/", 10)) {          // /set/NAME/VALUE. The header can only come from our own page: other sites are not allowed to add it
        char name[20], v[8], tail; bool ok = strcasestr(r, "\r\nX-Glide: 1\r\n") && sscanf(r + 10, "%19[A-Za-z]/%7[0-9]%c", name, v, &tail) == 3 && tail == ' ' && web_set(name, v);
        reply(s, ok ? "200 OK" : "400 Bad Request", "text/plain", ok ? "ok" : "no", 2);
    } else reply(s, "404 Not Found", "text/plain", "not here", 8);
}
static void *serve(void *arg) {
    int l = (int)(intptr_t)arg; cpu_set_t c; CPU_ZERO(&c); for (int i = 0; i < 3; i++) CPU_SET(i, &c); pthread_setaffinity_np(pthread_self(), sizeof c, &c);       // core 3 reads the card
    setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 10);
    for (;;) {
        int s = accept(l, NULL, NULL); if (s < 0) { usleep(100000); continue; }
        struct timeval t = { 3, 0 }; setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &t, sizeof t); setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &t, sizeof t); answer(s); shutdown(s, SHUT_WR); close(s);
    }
    return NULL;
}
bool web_start(int port) {
    int l = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0), one = 1; struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons((uint16_t)port), .sin_addr.s_addr = htonl(INADDR_ANY) }; pthread_t t;
    if (l < 0) return false;
    setsockopt(l, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    if (bind(l, (struct sockaddr *)&a, sizeof a) || listen(l, 8) || pthread_create(&t, NULL, serve, (void *)(intptr_t)l)) { perror("web page"); close(l); return false; }
    pthread_detach(t); fprintf(stderr, "web page on port %d\n", port); return true;
}
