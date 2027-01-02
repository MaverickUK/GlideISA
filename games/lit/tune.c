// A small web page for the mock-ups: one thread, no libraries. Modelled on pi/src/web.c. GPL-2.0-or-later, as the rest of this folder.
#define _GNU_SOURCE
#include "tune.h"
#include <arpa/inet.h>
#include <poll.h>
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>
#include "page.h"

// how: 's' a slider in percent, 'w' one of the words, 'm' any of the words, each a bit
static const struct { const char *name, *group, *title; char how; int most, usual; const char *words; } item[T_COUNT] = {
    [T_LIT] = { "LIT", "Lights", "Lighting", 'w', 1, 1, "" },
    [T_BRIGHT] = { "BRIGHT", "Lights", "Strength of the lights", 's', 300, 100, "" },
    [T_ROOM] = { "ROOM", "Lights", "Light in the room without them", 's', 300, 100, "" },
    [T_COLOUR] = { "COLOUR", "Lights", "Strength of their colours", 's', 300, 100, "" },
    [T_KINDS] = { "KINDS", "Lights", "What gives light", 'm', 63, 63, "" },
    [T_SHADOWS] = { "SHADOWS", "Lights", "Shadows", 'w', 1, 1, "Off|On" },
    [T_MOST] = { "MOST", "Lights", "Lights on one surface, at most. More is slower", 'w', 5, 2, "1|2|3|4|5|6" },
    [T_BUMP] = { "BUMP", "Surfaces", "Bumps in walls and floors", 's', 300, 100, "" },
    [T_SHINE] = { "SHINE", "Surfaces", "Shine", 's', 300, 100, "" },
    [T_BLOOM] = { "BLOOM", "Picture", "Glow around bright things", 's', 300, 100, "" },
    [T_SIZE] = { "SIZE", "Picture", "Drawn at", 'w', 1, 0, "640 x 480|320 x 240" },
    [T_SMOOTH] = { "SMOOTH", "Picture", "Textures", 'w', 1, 0, "Blocky|Smooth" },
    [T_STYLE] = { "STYLE", "Picture", "Picture style", 'w', 3, 0, "Normal|Black and white|Green|Amber" },
    [T_FLOORS] = { "FLOORS", "Surfaces", "Floors and ceilings", 'w', 1, 1, "Plain|Tiled" },       // only for a game whose floors are plain
    [T_SPEED] = { "SPEED", "Game", "Speed", 'w', 3, 3, "Paused|Quarter|Half|Normal" },
    [T_REPEAT] = { "REPEAT", "Game", "When a demo ends", 'w', 1, 0, "Play the next|Play it again" } };
volatile int tune[T_COUNT] = { 1, 100, 100, 100, 63, 1, 2, 100, 100, 100, 0, 0, 0, 1, 3, 0 }, tune_jump;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER; static pthread_cond_t taken = PTHREAD_COND_INITIALIZER;
static int wanted; static unsigned shots; static unsigned char pic[640 * 480 * 3]; static double fps_, at_; static char playing_[40];      // guarded by lock
static const char *file_;

static int hidden(int i) { return i == T_FLOORS && !tune_game.floors; }
static double clock_now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + (double)t.tv_nsec * 1e-9; }
static int set(const char *name, int v) { for (int i = 0; i < T_COUNT; i++) if (!strcmp(item[i].name, name)) { if (v < 0 || v > item[i].most) return 0; tune[i] = v; return 1; } return 0; }
static void keep(void) {                                // in a new file first, so that a power cut leaves the old one or the new one
    char tmp[300]; snprintf(tmp, sizeof tmp, "%s.new", file_); FILE *f = fopen(tmp, "w"); if (!f) return;
    for (int i = 0; i < T_COUNT; i++) if (i != T_SPEED && i != T_REPEAT) fprintf(f, "%s=%d\n", item[i].name, tune[i]);
    if (fflush(f) || fsync(fileno(f))) { fclose(f); return; }
    if (!fclose(f)) rename(tmp, file_);
}
static void load(void) { FILE *f = fopen(file_, "r"); if (!f) return; char l[80], n[40]; int v; while (fgets(l, sizeof l, f)) if (sscanf(l, "%39[A-Z]=%d", n, &v) == 2) set(n, v); fclose(f); }

int tune_wants_picture(void) { int w = 0; if (!pthread_mutex_trylock(&lock)) { w = wanted; pthread_mutex_unlock(&lock); } return w; }
void tune_picture(const unsigned char *px, int w, int h) {
    if (w * h * 3 > (int)sizeof pic) return;
    pthread_mutex_lock(&lock); for (int i = 0; i < w * h; i++) { pic[i * 3] = px[i * 4 + 2]; pic[i * 3 + 1] = px[i * 4 + 1]; pic[i * 3 + 2] = px[i * 4]; } shots++; wanted = 0; pthread_cond_broadcast(&taken); pthread_mutex_unlock(&lock);
}
void tune_now(double fps, const char *playing) { pthread_mutex_lock(&lock); fps_ = fps; at_ = clock_now(); snprintf(playing_, sizeof playing_, "%s", playing); pthread_mutex_unlock(&lock); }

static void reply(int s, const char *status, const char *type, const void *body, size_t n) {
    char h[300]; int k = snprintf(h, sizeof h, "HTTP/1.1 %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\nCache-Control: no-store\r\nConnection: close\r\nX-Content-Type-Options: nosniff\r\nX-Frame-Options: DENY\r\n\r\n", status, type, n);
    if (send(s, h, (size_t)k, MSG_NOSIGNAL) != k) return;
    for (const char *p = body; n;) { ssize_t did = send(s, p, n, MSG_NOSIGNAL); if (did <= 0) return; p += did; n -= (size_t)did; }
}
static void state(int s) {
    static char b[6000]; char words[60]; snprintf(words, sizeof words, "%s|New", tune_game.before); int n = 0, temp = 0; FILE *f = fopen("/sys/class/thermal/thermal_zone0/temp", "r"); if (f) { if (fscanf(f, "%d", &temp) != 1) temp = 0; fclose(f); }
    pthread_mutex_lock(&lock); int live = clock_now() - at_ < 3; n += snprintf(b + n, sizeof b - (size_t)n, "{\"title\":\"%s\",\"demos\":%d,\"fps\":%.1f,\"playing\":\"%s\",\"temp\":%d,\"items\":[", tune_game.title, tune_game.demos, live ? fps_ : 0, live ? playing_ : "", temp / 1000); pthread_mutex_unlock(&lock);
    for (int i = 0, k = 0; i < T_COUNT; i++) if (!hidden(i)) n += snprintf(b + n, sizeof b - (size_t)n, "%s{\"name\":\"%s\",\"group\":\"%s\",\"title\":\"%s\",\"how\":\"%c\",\"most\":%d,\"usual\":%d,\"words\":\"%s\",\"value\":%d}", k++ ? "," : "", item[i].name, item[i].group, item[i].title, item[i].how, item[i].most, item[i].usual, i == T_LIT ? words : i == T_KINDS ? tune_game.kinds : item[i].words, tune[i]);
    n += snprintf(b + n, sizeof b - (size_t)n, "]}"); reply(s, "200 OK", "application/json", b, (size_t)n);
}
static void picture(int s, int small) {                 // a BMP: its rows go from the bottom up too
    static unsigned char o[54 + sizeof pic]; int d = small ? 2 : 1, w = 640 / d, h = 480 / d; size_t n = 54 + (size_t)(w * h * 3); struct timespec t; clock_gettime(CLOCK_REALTIME, &t); t.tv_sec += 2;
    pthread_mutex_lock(&lock); unsigned was = shots; wanted = 1; int late = 0; while (shots == was && !late) late = pthread_cond_timedwait(&taken, &lock, &t);
    int have = shots != was; wanted = 0; memset(o, 0, 54); o[0] = 'B'; o[1] = 'M'; o[10] = 54; o[14] = 40; o[26] = 1; o[28] = 24; for (int i = 0; i < 4; i++) { o[2 + i] = (unsigned char)(n >> 8 * i); o[18 + i] = (unsigned char)(w >> 8 * i); o[22 + i] = (unsigned char)(h >> 8 * i); }
    if (d == 1) memcpy(o + 54, pic, sizeof pic); else for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) memcpy(o + 54 + (y * w + x) * 3, pic + (y * 2 * 640 + x * 2) * 3, 3);
    pthread_mutex_unlock(&lock);
    if (have) reply(s, "200 OK", "image/bmp", o, n); else reply(s, "503 Service Unavailable", "text/plain", "no picture yet", 14);
}
static void answer(int s) {
    char r[4096]; size_t n = 0; char *end = NULL;
    while (n < sizeof r - 1) { ssize_t k = recv(s, r + n, sizeof r - 1 - n, 0); if (k <= 0) return; n += (size_t)k; r[n] = 0; if ((end = strstr(r, "\r\n\r\n"))) break; }
    if (!end) { reply(s, "431 Request Header Fields Too Large", "text/plain", "", 0); return; }
    int ours = strcasestr(r, "\r\nX-Glide: 1\r\n") != NULL, v; char name[20], tail;       // the header can only come from our own page: other sites are not allowed to add it
    if (!strncmp(r, "GET / ", 6)) reply(s, "200 OK", "text/html; charset=utf-8", web_page, sizeof web_page - 1);
    else if (!strncmp(r, "GET /favicon.ico ", 17)) reply(s, "200 OK", "image/png", web_icon, sizeof web_icon);
    else if (!strncmp(r, "GET /state ", 11)) state(s);
    else if (!strncmp(r, "GET /picture", 12)) picture(s, 1);
    else if (!strncmp(r, "GET /screenshot", 15)) picture(s, 0);
    else if (!strncmp(r, "POST /", 6)) {
        int ok = 0;
        if (ours && !strncmp(r + 6, "reset ", 6)) { for (int i = 0; i < T_COUNT; i++) if (i != T_SPEED && i != T_REPEAT) tune[i] = item[i].usual; keep(); ok = 1; }
        else if (ours && sscanf(r + 6, "demo/%d%c", &v, &tail) == 2 && tail == ' ' && v >= 1 && v <= tune_game.demos) { tune_jump = v; ok = 1; }
        else if (ours && sscanf(r + 6, "set/%19[A-Z]/%4d%c", name, &v, &tail) == 3 && tail == ' ' && set(name, v)) { keep(); ok = 1; }
        reply(s, ok ? "200 OK" : "400 Bad Request", "text/plain", ok ? "ok" : "no", 2);
    } else reply(s, "404 Not Found", "text/plain", "not here", 8);
}
static void *serve(void *arg) {
    int l = (int)(long)arg; cpu_set_t c; CPU_ZERO(&c); for (int i = 0; i < 3; i++) CPU_SET(i, &c); pthread_setaffinity_np(pthread_self(), sizeof c, &c);       // the game has core 3
    setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 10);
    enum { WAIT = 16 }; struct pollfd q[1 + WAIT] = {{ .fd = l, .events = POLLIN }}; double since[1 + WAIT]; int n = 1;      // browsers open spare connections and say nothing on them: those wait here
    for (;;) {
        if (poll(q, (nfds_t)n, n > 1 ? 1000 : -1) < 0) { usleep(100000); continue; }
        int more = q[0].revents != 0, kept = 1;
        for (int i = 1; i < n; i++) { if (q[i].revents) { answer(q[i].fd); shutdown(q[i].fd, SHUT_WR); close(q[i].fd); } else if (clock_now() - since[i] > 20) close(q[i].fd); else { q[kept] = q[i]; since[kept++] = since[i]; } }
        n = kept; if (!more) continue;
        int s = accept(l, NULL, NULL); if (s < 0) { usleep(100000); continue; }
        struct timeval t = { 3, 0 }; setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &t, sizeof t); setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &t, sizeof t);
        if (n > WAIT) { close(q[1].fd); n--; memmove(q + 1, q + 2, (size_t)(n - 1) * sizeof *q); memmove(since + 1, since + 2, (size_t)(n - 1) * sizeof *since); }
        q[n] = (struct pollfd){ .fd = s, .events = POLLIN }; since[n++] = clock_now();
    }
    return NULL;
}
int tune_start(int port, const char *saved) {
    file_ = saved; load(); int l = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0), one = 1; struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons((unsigned short)port), .sin_addr.s_addr = htonl(INADDR_ANY) }; pthread_t t;
    if (l < 0) return 0;
    setsockopt(l, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    if (bind(l, (struct sockaddr *)&a, sizeof a) || listen(l, 8) || pthread_create(&t, NULL, serve, (void *)(long)l)) { perror("web page"); close(l); return 0; }
    pthread_detach(t); fprintf(stderr, "web page on port %d\n", port); return 1;
}
