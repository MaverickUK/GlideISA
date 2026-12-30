#define _GNU_SOURCE
#include <math.h>
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>
#include "lab.h"
uint64_t picture_id(const uint32_t *px, int w, int h) {
    uint64_t k = 1469598103934665603u ^ (uint64_t)w << 32 ^ (uint64_t)h;
    for (int i = 0; i < w * h; i++) k = (k ^ px[i]) * 1099511628211u;
    return k ^ k >> 29;
}
bool pam_save(const char *path, const uint32_t *px, int w, int h) {
    FILE *f = fopen(path, "wb"); if (!f) return false;
    fprintf(f, "P7\nWIDTH %d\nHEIGHT %d\nDEPTH 4\nMAXVAL 255\nTUPLTYPE RGB_ALPHA\nENDHDR\n", w, h);
    bool ok = fwrite(px, 4, (size_t)(w * h), f) == (size_t)(w * h); return !fclose(f) && ok;
}
uint32_t *pam_load(const char *path, int *w, int *h) {
    FILE *f = fopen(path, "rb"); if (!f) return NULL;
    char l[100]; int d = 0; *w = *h = 0;
    while (fgets(l, sizeof l, f) && strncmp(l, "ENDHDR", 6)) { if (sscanf(l, "WIDTH %d", w) == 1 || sscanf(l, "HEIGHT %d", h) == 1 || sscanf(l, "DEPTH %d", &d) == 1) continue; }
    uint32_t *p = NULL;
    if (d == 4 && *w > 0 && *h > 0 && *w <= 2048 && *h <= 2048 && (p = malloc((size_t)(*w * *h) * 4)) && fread(p, 4, (size_t)(*w * *h), f) != (size_t)(*w * *h)) { free(p); p = NULL; }
    fclose(f); return p;
}
// Every new pixel is a mix of the 4 x 4 old ones around it. Where the picture has an edge, the mix is stretched along it,
// so a slanting edge stays a line and does not turn into steps. Nothing gets lighter or darker than its neighbours were.
static int wrap(int i, int n, bool on) { return on ? (i % n + n) % n : i < 0 ? 0 : i >= n ? n - 1 : i; }
void enlarge(const uint32_t *in, int w, int h, int s, bool ws, bool wt, uint32_t *out) {
    float *l = malloc((size_t)(w * h) * 4 * sizeof *l), *t = l + w * h;       // brightness, then the direction of the edges: xx, xy, yy
    for (int i = 0; i < w * h; i++) l[i] = 0.3f * (in[i] & 255) + 0.59f * (in[i] >> 8 & 255) + 0.11f * (in[i] >> 16 & 255);
    #define L(x, y) l[wrap(y, h, wt) * w + wrap(x, w, ws)]
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        float gx = L(x + 1, y - 1) + 2 * L(x + 1, y) + L(x + 1, y + 1) - L(x - 1, y - 1) - 2 * L(x - 1, y) - L(x - 1, y + 1), gy = L(x - 1, y + 1) + 2 * L(x, y + 1) + L(x + 1, y + 1) - L(x - 1, y - 1) - 2 * L(x, y - 1) - L(x + 1, y - 1);
        float *q = t + (y * w + x) * 3; q[0] = gx * gx; q[1] = gx * gy; q[2] = gy * gy;
    }
    for (int oy = 0; oy < h * s; oy++) for (int ox = 0; ox < w * s; ox++) {
        float px = (ox + 0.5f) / s - 0.5f, py = (oy + 0.5f) / s - 0.5f; int x0 = (int)floorf(px), y0 = (int)floorf(py); float fx = px - x0, fy = py - y0, a = 0, b = 0, c = 0;
        for (int j = -1; j < 3; j++) for (int i = -1; i < 3; i++) { const float *q = t + (wrap(y0 + j, h, wt) * w + wrap(x0 + i, w, ws)) * 3; float k = 1 / (0.5f + (i - fx) * (i - fx) + (j - fy) * (j - fy)); a += q[0] * k; b += q[1] * k; c += q[2] * k; }
        float dif = a - c, len = sqrtf(dif * dif + 4 * b * b), sure = len / (a + c + 400);                     // 0 = no clear direction, 1 = a clean edge
        float vx = dif + len, vy = 2 * b; if (fabsf(vx) + fabsf(vy) < 1e-3f) { vx = 0; vy = 1; } float n = 1 / sqrtf(vx * vx + vy * vy); vx *= n; vy *= n;       // across the edge
        float across = 1.0f + 0.25f * sure, along = 1.0f - 0.62f * sure, sum = 0, col[4] = { 0 }; int lo[4] = { 255, 255, 255, 255 }, hi[4] = { 0 };
        for (int j = -1; j < 3; j++) for (int i = -1; i < 3; i++) {
            uint32_t p = in[wrap(y0 + j, h, wt) * w + wrap(x0 + i, w, ws)]; float dx = i - fx, dy = j - fy, u = (dx * vx + dy * vy) * across, v = (dy * vx - dx * vy) * along, r = u * u + v * v;
            if (r >= 4) continue;
            float k = (0.4f * r - 1) * (0.4f * r - 1) * 25 / 16 - 9 / 16.0f, m = (0.25f * r - 1) * (0.25f * r - 1); k *= m; sum += k;       // close to a Lanczos 2 window
            for (int q = 0; q < 4; q++) { int e = p >> (8 * q) & 255; col[q] += e * k; if ((i == 0 || i == 1) && (j == 0 || j == 1)) { if (e < lo[q]) lo[q] = e; if (e > hi[q]) hi[q] = e; } }
        }
        uint32_t o = 0; for (int q = 0; q < 4; q++) { float e = col[q] / sum; int m = (hi[q] - lo[q]) / 6; float x = e < lo[q] - m ? lo[q] - m : e > hi[q] + m ? hi[q] + m : e; int z = (int)(x + 0.5f); o |= (uint32_t)(z < 0 ? 0 : z > 255 ? 255 : z) << (8 * q); }
        out[oy * w * s + ox] = o;
    }
    free(l);
}

// ---------------------------------------------------------------- in the background
#define JOBS 256
#define ROOM (32u << 20)                                     // finished pictures kept, in bytes
enum { FREE, WAITING, WORKING, DONE, TOLD };
typedef struct { int state, w, h, s; uint64_t id; uint32_t *in, *out; unsigned age; } job_t;
static job_t jobs[JOBS]; static unsigned jobs_age; static size_t kept_bytes;     // guarded by lock
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER; static pthread_cond_t more = PTHREAD_COND_INITIALIZER;
static size_t out_bytes(const job_t *j) { return (size_t)(j->w * j->s) * (size_t)(j->h * j->s) * 4; }
static job_t *oldest(int state) { job_t *o = NULL; for (int i = 0; i < JOBS; i++) if (jobs[i].state == state && (!o || (int)(jobs[i].age - o->age) < 0)) o = &jobs[i]; return o; }
static job_t *forget_one(void) { job_t *o = oldest(TOLD); if (o) { kept_bytes -= out_bytes(o); free(o->out); *o = (job_t){ 0 }; } return o; }
static void *worker(void *arg) {
    cpu_set_t c; CPU_ZERO(&c); for (int i = 0; i < 3; i++) CPU_SET(i, &c);      // core 3 reads the card
    (void)arg; pthread_setaffinity_np(pthread_self(), sizeof c, &c); setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 19);
    pthread_mutex_lock(&lock);
    for (;;) {
        job_t *j = oldest(WAITING); if (!j) { pthread_cond_wait(&more, &lock); continue; }
        while (kept_bytes + out_bytes(j) > ROOM && forget_one()) {}
        j->state = WORKING; pthread_mutex_unlock(&lock);
        uint32_t *out = malloc(out_bytes(j)); if (out) enlarge(j->in, j->w, j->h, j->s, true, true, out);
        pthread_mutex_lock(&lock); free(j->in); j->in = NULL; j->out = out;
        if (out) { j->state = DONE; j->age = jobs_age++; kept_bytes += out_bytes(j); } else *j = (job_t){ 0 };
    }
    return NULL;
}
uint32_t *enlarge_later(uint64_t id, const uint32_t *in, int w, int h, int s) {
    static bool running; uint32_t *r = NULL; job_t *j = NULL, *empty = NULL; size_t n = (size_t)(w * h) * 4;
    pthread_mutex_lock(&lock);
    for (int i = 0; i < JOBS && !j; i++) { if (jobs[i].state == FREE) empty = &jobs[i]; else if (jobs[i].id == id && jobs[i].s == s) j = &jobs[i]; }
    if (j && j->state >= DONE) { if ((r = malloc(out_bytes(j)))) memcpy(r, j->out, out_bytes(j)); }
    else if (!j && (empty || (empty = forget_one())) && (empty->in = malloc(n))) {
        memcpy(empty->in, in, n); empty->id = id; empty->w = w; empty->h = h; empty->s = s; empty->age = jobs_age++; empty->state = WAITING;
        if (!running) { pthread_t t; running = !pthread_create(&t, NULL, worker, NULL); if (running) pthread_detach(t); }
        pthread_cond_signal(&more);
    }
    pthread_mutex_unlock(&lock); return r;
}
uint64_t enlarge_tick(void) {
    uint64_t id = 0; if (pthread_mutex_trylock(&lock)) return 0;      // never wait for it
    job_t *j = oldest(DONE); if (j) { id = j->id; j->state = TOLD; }
    pthread_mutex_unlock(&lock); return id;
}
