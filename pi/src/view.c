#define _GNU_SOURCE
#include "view.h"
#include <arpa/inet.h>
#include <math.h>
#include <netinet/tcp.h>
#include <pthread.h>
#include <sched.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include "render.h"

// One picture: "GLVW", width and height as 16-bit numbers, then rows from the top, 16 bits a pixel (5-6-5). All little-endian.
static uint8_t px[1024 * 1024 * 4]; static struct { char head[4]; uint16_t w, h, p[1024 * 1024]; } out;
static uint8_t light[256]; static int w, h; static bool full, watched; static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER; static pthread_cond_t came = PTHREAD_COND_INITIALIZER;

void view_frame(void) {
    pthread_mutex_lock(&lock); bool wanted = watched && !full; pthread_mutex_unlock(&lock);
    if (!wanted || !render_read_front(px, &w, &h)) return;      // the other thread leaves px alone until full
    static float was; if (was != render_gamma()) { was = render_gamma(); for (int i = 0; i < 256; i++) light[i] = (uint8_t)(powf((float)i / 255, was) * 255 + 0.5f); }      // as bright as on the monitor
    pthread_mutex_lock(&lock); full = true; pthread_cond_signal(&came); pthread_mutex_unlock(&lock);
}
static bool send_all(int s, const void *b, size_t n) { for (const char *p = b; n;) { ssize_t k = send(s, p, n, MSG_NOSIGNAL); if (k <= 0) return false; p += k; n -= (size_t)k; } return true; }
static void *serve(void *arg) {
    int l = (int)(intptr_t)arg, one = 1; cpu_set_t c; CPU_ZERO(&c); for (int i = 0; i < 3; i++) CPU_SET(i, &c); memcpy(out.head, "GLVW", 4); pthread_setaffinity_np(pthread_self(), sizeof c, &c);       // core 3 reads the card
    for (;;) {
        int s = accept(l, NULL, NULL); if (s < 0) { usleep(100000); continue; }
        struct timeval t = { 5, 0 }; setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &t, sizeof t); setsockopt(s, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
        pthread_mutex_lock(&lock); watched = true; pthread_mutex_unlock(&lock);
        for (bool good = true; good;) {
            pthread_mutex_lock(&lock); while (!full) pthread_cond_wait(&came, &lock); pthread_mutex_unlock(&lock);
            int n = w * h; const uint8_t *p = px; for (int i = 0; i < n; i++, p += 4) out.p[i] = (uint16_t)((light[p[0]] & 0xf8) << 8 | (light[p[1]] & 0xfc) << 3 | light[p[2]] >> 3);
            out.w = (uint16_t)w; out.h = (uint16_t)h; good = send_all(s, &out, 8 + (size_t)n * 2);
            pthread_mutex_lock(&lock); full = false; if (!good) watched = false; pthread_mutex_unlock(&lock);
        }
        close(s);
    }
    return NULL;
}
bool view_start(int port) {
    int l = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0), one = 1; struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons((uint16_t)port), .sin_addr.s_addr = htonl(INADDR_ANY) }; pthread_t t;
    if (l < 0) return false;
    setsockopt(l, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    if (bind(l, (struct sockaddr *)&a, sizeof a) || listen(l, 1) || pthread_create(&t, NULL, serve, (void *)(intptr_t)l)) { perror("viewer"); close(l); return false; }
    pthread_detach(t); fprintf(stderr, "pictures on port %d\n", port); return true;
}
