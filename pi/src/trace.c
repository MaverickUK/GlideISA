#define _GNU_SOURCE
#include "trace.h"
#include <ctype.h>
#include <dirent.h>
#include <fcntl.h>
#include <pthread.h>
#include <sched.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <time.h>
#include <unistd.h>
#include "glide_stream.h"
#include "render.h"

static double clock_of(clockid_t c) { struct timespec t; clock_gettime(c, &t); return t.tv_sec + t.tv_nsec * 1e-9; }

// ---------------------------------------------------------------- the last frames
// Only the render thread writes, and it never waits. A reader copies a row, and then looks whether it was overwritten meanwhile.
#define ROWS 18000u                                      // five minutes at 60 a second, 1.2 MB
typedef struct { uint32_t frame, tris, draws, uploads, resent, kind[RENDER_KINDS], all; float ms, cpu, wait; double at; char game[20]; } row_t;
static row_t rows[ROWS]; static atomic_uint made;        // rows so far
static double idle_since, idle;
void trace_wait(bool waiting) {
    if (waiting == (idle_since > 0)) return;
    double t = clock_of(CLOCK_MONOTONIC); if (waiting) idle_since = t; else { idle += t - idle_since; idle_since = 0; }
}
void trace_frame(uint32_t resent) {
    static render_stats_t s; static uint32_t sent; static double was, cpu_was; static bool any;
    double t = clock_of(CLOCK_MONOTONIC), cpu = clock_of(CLOCK_THREAD_CPUTIME_ID); unsigned n = atomic_load_explicit(&made, memory_order_relaxed); row_t *r = &rows[n % ROWS];
    if (any) {
        r->frame = rstats.swaps; r->tris = rstats.tris - s.tris; r->draws = rstats.draws - s.draws; r->uploads = rstats.tex_uploads - s.tex_uploads; r->resent = resent - sent;
        for (int i = 0; i < RENDER_KINDS; i++) r->kind[i] = (uint32_t)(rstats.kind[i] - s.kind[i]) * 4;
        r->all = (uint32_t)(rstats.dwords - s.dwords) * 4; r->ms = (float)((t - was) * 1e3); r->cpu = (float)((cpu - cpu_was) * 1e3); r->wait = (float)(idle * 1e3); r->at = t;
        size_t i = 0; for (const char *c = render_name(); *c && i < sizeof r->game - 1; c++) r->game[i++] = isalnum((unsigned char)*c) || *c == '.' || *c == '_' || *c == '-' ? *c : '_';
        r->game[i] = 0; atomic_store_explicit(&made, n + 1, memory_order_release);
    }
    any = true; s = rstats; sent = resent; was = t; cpu_was = cpu; idle = 0;
}
char *trace_log(uint32_t after, size_t *n) {
    static const char head[] = "row,seconds,game,frame,ms,pi_cpu_ms,waiting_ms,bytes,triangle_bytes,texture_bytes,picture_bytes,triangles,draws,uploads,blocks_resent\n";
    unsigned end = atomic_load_explicit(&made, memory_order_acquire), from = end > ROWS - 64 ? end - (ROWS - 64) : 0; if (after > from) from = after < end ? after : end;
    size_t room = sizeof head + (size_t)(end - from) * 240; char *b = malloc(room); if (!b) return NULL;
    size_t k = (size_t)snprintf(b, room, "%s", head);
    for (unsigned i = from; i < end; i++) {
        row_t r = rows[i % ROWS]; atomic_thread_fence(memory_order_acquire); if (atomic_load_explicit(&made, memory_order_relaxed) - i >= ROWS) continue;
        k += (size_t)snprintf(b + k, room - k, "%u,%.3f,%s,%u,%.1f,%.1f,%.1f,%u,%u,%u,%u,%u,%u,%u,%u\n", i + 1, r.at, r.game, r.frame, (double)r.ms, (double)r.cpu, (double)r.wait, r.all, r.kind[0], r.kind[1], r.kind[2], r.tris, r.draws, r.uploads, r.resent);
    }
    *n = k; return b;
}

// ---------------------------------------------------------------- recordings
// The render thread puts the stream into a buffer, and another thread writes it: an SD card may stand still for a second now and then.
uint64_t trace_most = 1ull << 30, trace_spare = 1ull << 30; size_t trace_room = 16u << 20;      // bytes of one recording; to leave free on the card; of the buffer
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER; static pthread_cond_t more = PTHREAD_COND_INITIALIZER, idle_now = PTHREAD_COND_INITIALIZER;
static char folder[200], title[40], why_[80]; static trace_state_t state_ = TRACE_NONE;        // guarded by lock, as is the rest
static char making[60];      // the file being written, which the page does not show yet
static uint8_t *buf; static size_t head, used; static uint64_t taken; static bool finish, busy; static uint32_t missing; static atomic_bool live;

static bool good_name(const char *s) {
    size_t n = strlen(s); if (n < 4 || n > 60 || strcmp(s + n - 3, ".gs")) return false;
    for (size_t i = 0; i < n - 3; i++) if (!isalnum((unsigned char)s[i]) && s[i] != '-' && s[i] != '_') return false;
    return true;
}
static void path_of(char *to, size_t room, const char *name) { snprintf(to, room, "%s/%.60s", folder, name); }
static int next_number(void) {
    int most = 0; DIR *d = opendir(folder); if (!d) return 1;
    for (struct dirent *e; (e = readdir(d));) if (good_name(e->d_name) && atoi(e->d_name) > most) most = atoi(e->d_name);
    closedir(d); return most + 1;
}
static void end_it(const char *why) { if (state_ != TRACE_ON) return; finish = true; atomic_store(&live, false); state_ = TRACE_OFF; snprintf(why_, sizeof why_, "%s", why); pthread_cond_signal(&more); }
static void *writer(void *arg) {
    (void)arg; cpu_set_t c; CPU_ZERO(&c); for (int i = 0; i < 3; i++) CPU_SET(i, &c); pthread_setaffinity_np(pthread_self(), sizeof c, &c);       // core 3 reads the card
    int f = -1, number = 0; uint64_t done = 0, looked = 0; char name[60], path[300], to[300];
    pthread_mutex_lock(&lock);
    for (;;) {
        while (!used && !finish) pthread_cond_wait(&more, &lock);
        if (used) {
            size_t n = trace_room - head < used ? trace_room - head : used; if (n > 1u << 18) n = 1u << 18;
            const uint8_t *from = buf + head; pthread_mutex_unlock(&lock); const char *bad = NULL;
            if (f < 0) { number = next_number(); snprintf(name, sizeof name, "%03d.gs", number); pthread_mutex_lock(&lock); strcpy(making, name); pthread_mutex_unlock(&lock); path_of(path, sizeof path, name); f = open(path, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0644); done = 0; looked = 0; if (f < 0) bad = "It could not be written."; }
            if (!bad && (!looked || done - looked > 8u << 20)) { struct statvfs v; looked = done + 1; if (!statvfs(folder, &v) && (uint64_t)v.f_bavail * v.f_frsize < trace_spare) bad = "The SD card is nearly full."; }
            for (size_t k = 0; !bad && k < n;) { ssize_t did = write(f, from + k, n - k); if (did <= 0) bad = "It could not be written."; else k += (size_t)did; }
            if (!bad) done += n;
            pthread_mutex_lock(&lock);
            if (bad) { end_it(bad); snprintf(why_, sizeof why_, "%s", bad); head = used = 0; } else { head = (head + n) % trace_room; used -= n; }
            continue;
        }
        char t[40]; memcpy(t, title, sizeof t); pthread_mutex_unlock(&lock);
        if (f >= 0) {
            fsync(f); close(f); f = -1;
            snprintf(name, sizeof name, "%03d-%s.gs", number, t); path_of(to, sizeof to, name);
            if (!done) unlink(path); else if (*t) rename(path, to);
        }
        pthread_mutex_lock(&lock); finish = busy = false; making[0] = 0; pthread_cond_broadcast(&idle_now);
    }
    return NULL;
}
bool trace_open(const char *where) {
    pthread_t t; if (strlen(where) >= sizeof folder) return false;
    for (char p[200], *c = strcpy(p, where) + 1;; c++) if (!*c || *c == '/') { char was = *c; *c = 0; mkdir(p, 0755); if (!was) break; *c = was; }
    if (access(where, W_OK | X_OK)) return false;
    strcpy(folder, where); if (pthread_create(&t, NULL, writer, NULL)) return false;
    pthread_detach(t); pthread_mutex_lock(&lock); state_ = TRACE_OFF; pthread_mutex_unlock(&lock); return true;
}
bool trace_record(bool on) {
    bool ok = true; pthread_mutex_lock(&lock);
    if (state_ == TRACE_NONE) ok = false;
    else if (!on) { if (state_ == TRACE_ON) end_it(""); else state_ = TRACE_OFF; atomic_store(&live, false); }
    else if (busy) ok = state_ == TRACE_ON;                // the last one is still being written
    else if (buf || (buf = malloc(trace_room))) { state_ = TRACE_ARMED; why_[0] = 0; atomic_store(&live, true); }
    else ok = false;
    pthread_mutex_unlock(&lock); return ok;
}
static bool put(const void *p, size_t n) {
    if (n > trace_room - used) return false;
    size_t at = (head + used) % trace_room, one = trace_room - at < n ? trace_room - at : n;
    if (p) { memcpy(buf + at, p, one); memcpy(buf, (const uint8_t *)p + one, n - one); } else { memset(buf + at, 0, one); memset(buf, 0, n - one); }
    used += n; taken += n; return true;
}
void trace_feed(const uint32_t *w, size_t n, bool reset) {
    if (!atomic_load_explicit(&live, memory_order_relaxed)) return;
    pthread_mutex_lock(&lock); size_t i = 0;
    if (state_ == TRACE_ARMED) {                          // a game starts with HELLO, at the start of a block
        while (i < n && !w[i]) i++;
        if (i + 1 < n && w[i] == GS_HDR(GS_HELLO, 0, 3) && w[i + 1] == GS_MAGIC) { state_ = TRACE_ON; busy = true; head = used = 0; taken = 0; title[0] = 0; reset = false; }
    }
    if (state_ == TRACE_ON) {
        // A command that the PC broke off: zeros in place of the rest, or the next game's start would be taken for it.
        missing = reset ? render_missing() : 0;
        if (taken + (n - i + missing) * 4 > trace_most) end_it("It reached its greatest length.");
        else if ((missing && !put(NULL, missing * 4)) || !put(w + i, (n - i) * 4)) end_it("The SD card could not keep up.");
        else {
            if (!title[0]) { size_t k = 0; for (const char *c = render_name(); *c && *c != '.' && k < sizeof title - 1; c++) title[k++] = isalnum((unsigned char)*c) ? *c : '_'; title[k] = 0; }
            pthread_cond_signal(&more);
        }
    }
    pthread_mutex_unlock(&lock);
}
trace_state_t trace_state(uint64_t *bytes, char *why, size_t room) { pthread_mutex_lock(&lock); trace_state_t s = state_; *bytes = state_ == TRACE_ON ? taken : 0; snprintf(why, room, "%s", why_); pthread_mutex_unlock(&lock); return s; }
static int by_name(const struct dirent **a, const struct dirent **b) { return atoi((*b)->d_name) - atoi((*a)->d_name); }      // the newest first
static int wanted(const struct dirent *e) { return good_name(e->d_name); }
char *trace_list(size_t *n) {
    char not[60]; pthread_mutex_lock(&lock); strcpy(not, making); pthread_mutex_unlock(&lock);
    struct dirent **e = NULL; int c = *folder ? scandir(folder, &e, wanted, by_name) : 0; if (c < 0) c = 0;
    size_t room = 16 + (size_t)c * 120, k = 0; char *b = malloc(room), p[300]; struct stat s;
    if (b) { b[k++] = '['; for (int i = 0; i < c; i++) { path_of(p, sizeof p, e[i]->d_name); if (strcmp(e[i]->d_name, not) && !stat(p, &s)) k += (size_t)snprintf(b + k, room - k, "%s{\"name\":\"%s\",\"bytes\":%lld}", k > 1 ? "," : "", e[i]->d_name, (long long)s.st_size); } b[k++] = ']'; *n = k; }
    for (int i = 0; i < c; i++) free(e[i]);
    free(e); return b;
}
int trace_read(const char *name, uint64_t *bytes) {
    char p[300]; struct stat s; if (!*folder || !good_name(name)) return -1;
    path_of(p, sizeof p, name); int f = open(p, O_RDONLY | O_CLOEXEC | O_NOFOLLOW); if (f < 0) return -1;
    if (fstat(f, &s) || !S_ISREG(s.st_mode)) { close(f); return -1; }
    *bytes = (uint64_t)s.st_size; return f;
}
bool trace_forget(const char *name) {
    char p[300]; if (!*folder || !good_name(name)) return false;
    pthread_mutex_lock(&lock); bool now = !strcmp(name, making); pthread_mutex_unlock(&lock); if (now) return false;
    path_of(p, sizeof p, name); return !unlink(p);
}
void trace_close(void) { pthread_mutex_lock(&lock); end_it(""); while (busy) pthread_cond_wait(&idle_now, &lock); pthread_mutex_unlock(&lock); }
