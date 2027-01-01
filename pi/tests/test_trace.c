// The frame log and the recordings, without a GPU: what is fed in must come out of the file, from a game's first word on.
#define _GNU_SOURCE
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "../src/glide_stream.h"
#include "../src/render.h"
#include "../src/trace.h"
render_stats_t rstats; static uint32_t left; static const char *name = "";
uint32_t render_missing(void) { return left; }
const char *render_name(void) { return name; }
static int checks, fails;
static void ok(bool good, const char *what) { checks++; if (!good) { fails++; printf("FAIL %s\n", what); } }
static uint32_t sent[1 << 20]; static size_t n_sent;
static void feed(const uint32_t *w, size_t n, bool reset) { trace_feed(w, n, reset); memcpy(sent + n_sent, w, n * 4); n_sent += n; }
static trace_state_t state(uint64_t *b, char *why) { return trace_state(b, why, 80); }
static bool same(const char *file) {
    static uint32_t got[1 << 20]; uint64_t n; int f = trace_read(file, &n); if (f < 0) return false;
    ssize_t k = read(f, got, sizeof got); close(f); return (uint64_t)k == n && n == n_sent * 4 && !memcmp(got, sent, n);
}
int main(void) {
    char dir[] = "/tmp/glide-trace-XXXXXX", sub[64], why[80]; uint64_t b; size_t n; uint32_t hello[4] = { GS_HDR(GS_HELLO, 0, 3), GS_MAGIC, GS_VERSION, 640 | 480 << 16 }, w[1000];
    for (int i = 0; i < 1000; i++) w[i] = (uint32_t)i * 2654435761u + 1;
    ok(state(&b, why) == TRACE_NONE && !trace_record(true), "nothing can be recorded without a folder");
    ok(!trace_open("/proc/no/such"), "a folder that cannot be made is refused");
    if (!mkdtemp(dir)) return 1;
    snprintf(sub, sizeof sub, "%s/a/b", dir); trace_room = 65536; trace_spare = 0; ok(trace_open(sub), "a folder is made, with the ones above it");
    char *l = trace_list(&n); ok(n == 2 && !memcmp(l, "[]", 2), "an empty list"); free(l);
    // A game that runs already is not recorded, the next one is, from HELLO on
    ok(trace_record(true) && state(&b, why) == TRACE_ARMED, "it waits for a game"); trace_feed(w, 1000, false); ok(state(&b, why) == TRACE_ARMED, "the middle of a game does not start it");
    uint32_t first[6] = { 0, 0, hello[0], hello[1], hello[2], hello[3] }; trace_feed(first, 6, true); memcpy(sent, hello, 16); n_sent = 4; name = "QUAKE.EXE";
    ok(state(&b, why) == TRACE_ON && b == 16, "the start of a game does");
    for (int i = 0; i < 300; i++) { feed(w, 1 + (size_t)(i * 37 % 1000), false); usleep(300); }
    usleep(20000); l = trace_list(&n); ok(n == 2, "one being recorded is not listed yet"); free(l); ok(!trace_forget("001.gs"), "nor can it be deleted");
    // The PC breaks off a command and starts again: zeros for the rest
    left = 77; memset(sent + n_sent, 0, 77 * 4); n_sent += 77; feed(hello, 4, true); left = 0; feed(w, 10, false);
    ok(trace_record(false), "it can be stopped"); trace_feed(w, 1000, false); trace_close(); ok(state(&b, why) == TRACE_OFF && !*why, "and is off then"); ok(same("001-QUAKE.gs"), "the file is what was sent");
    // The second: too long; the third: stopped by a card that is too slow, here a buffer that is too small
    trace_most = 20000; name = "../E VIL.EXE"; n_sent = 0; trace_record(true); feed(hello, 4, false); for (int i = 0; i < 4; i++) { feed(w, 1000, false); usleep(2000); } size_t four = n_sent; feed(w, 1000, false); n_sent = four; trace_close();
    ok(state(&b, why) == TRACE_OFF && strstr(why, "length"), "the longest is kept to"); l = trace_list(&n); ok(n > 20 && strstr(strndupa(l, n), "\"name\":\"002"), "the newest comes first, and a strange name does no harm"); free(l);
    trace_most = 1u << 30; name = ""; n_sent = 0; trace_record(true); trace_feed(hello, 4, false); static uint32_t big[20000]; trace_feed(big, 20000, false); trace_close(); ok(state(&b, why) == TRACE_OFF && strstr(why, "keep up"), "a buffer that runs over ends it");
    trace_spare = ~0ull; trace_record(true); ok(!*why || (state(&b, why), !*why), "a new one forgets the reason"); trace_feed(hello, 4, false); trace_close(); usleep(1000); state(&b, why); ok(strstr(why, "full"), "a full SD card ends it"); l = trace_list(&n); ok(!strstr(strndupa(l, n), ":0}"), "and leaves no empty file"); free(l); trace_spare = 0;
    // Names
    static const char *const bad[] = { "../a.gs", "/etc/passwd", ".gs", "a.txt", "", "a/b.gs", "..gs" }; for (size_t i = 0; i < sizeof bad / sizeof *bad; i++) ok(trace_read(bad[i], &b) < 0 && !trace_forget(bad[i]), bad[i]);
    ok(trace_forget("001-QUAKE.gs") && trace_read("001-QUAKE.gs", &b) < 0, "one can be deleted");
    // The log: 18,000 frames at the most, and only those after a number
    name = "A,B \"C.EXE"; trace_frame(0); trace_wait(true); usleep(20000); trace_wait(false);
    for (int i = 0; i < 20000; i++) { rstats.swaps++; rstats.tris += 7; rstats.dwords += 100; rstats.kind[1] += 25; trace_frame((uint32_t)i / 1000); }
    l = trace_log(0, &n); unsigned lines = 0; for (size_t i = 0; i < n; i++) lines += l[i] == '\n'; ok(lines == 18000 - 64 + 1, "the last frames are kept"); ok(n && l[n - 1] == '\n' && !memchr(l, '"', n), "whole lines, and no quotes"); free(l);
    l = trace_log(19998, &n); l = realloc(l, n + 1); l[n] = 0; char *q = strchr(l, '\n') + 1; unsigned row, fr, all, t, x, p, tr, d, u, re; float at, ms, cpu, wt; char g[30]; int commas = 0; for (char *c = q; *c && *c != '\n'; c++) commas += *c == ',';
    ok(commas == 14 && sscanf(q, "%u,%f,%29[^,],%u,%f,%f,%f,%u,%u,%u,%u,%u,%u,%u,%u", &row, &at, g, &fr, &ms, &cpu, &wt, &all, &t, &x, &p, &tr, &d, &u, &re) == 15 && row == 19999 && fr == 19999 && all == 400 && !t && x == 100 && tr == 7 && !strcmp(g, "A_B__C.EXE"), "a line's figures"); ok(strchr(q, '\n')[1] && !strchr(strchr(q, '\n') + 1, '\n')[1], "two lines after the last but two"); free(l);
    l = trace_log(4000000000u, &n); ok(memchr(l, '\n', n) == l + n - 1, "a number that has not been yet: only the heading"); free(l);
    char cmd[100]; snprintf(cmd, sizeof cmd, "rm -r '%s'", dir); if (system(cmd)) fails++;
    printf("recordings and log: %s, %d checks, %d failed\n", fails ? "FAILED" : "ok", checks, fails); return fails > 0;
}
