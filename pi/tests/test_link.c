// The Pi's link code against the card's real buffer code (glide_fw/src/stream.c), joined by a model of the
// PIO, pins and timing. Each GPIO access takes a random 40-120 ns, and time only moves in GPIO accesses and naps.
#include <assert.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/gpio.h"
#include "../src/link.h"
#include "stream.h"
static uint32_t ring[RING_WORDS]; static stream_t s;
static double t_ns, next_poll, change_at; static uint32_t out; static bool dreq;
static uint32_t block[BLOCK_WORDS]; static int fed; static uint8_t bus, held; static double dma_done;
static uint32_t wr, target, base, expect;
static int noise, slips;
static double rnd(double a, double b) { return a + (b - a) * rand() / RAND_MAX; }
// ---- the card
static void c_send(const uint32_t *b) { memcpy(block, b, sizeof block); fed = 0; held = bus; change_at = t_ns + 100; bus = (uint8_t)block[0]; dma_done = t_ns + 1500; }
static bool c_busy(void) { return fed < 480 && t_ns < dma_done; }
static void c_dreq(bool o) { dreq = o; }
static bool c_dack(void) { return out >> P_DACK & 1; }
static void c_reset(void) { fed = 512; }
// The way back. The two sides must never drive the lines at the same time.
static bool pi_out, card_out = true, taking; static uint8_t pi_byte; static uint32_t *into; static int took; static double free_at;
static bool c_request(void) { return !(out >> P_SWE & 1); }
static void c_turn(uint32_t *p) { assert(!pi_out); card_out = false; into = p; took = 0; taking = true; }
static bool c_done(void) { return took == (int)PIECE_WORDS * 4 && t_ns > free_at; }
static void c_end(bool drive) { taking = false; assert(!drive || !pi_out); card_out = drive; }
static uint16_t back[60000]; static uint32_t nback; static bool feeding; static double fed_at;
static void c_feed(const uint32_t *p, uint32_t n) { assert(nback + n * 2 <= 60000); memcpy(back + nback, p, n * 4); nback += n * 2; feeding = true; fed_at = t_ns + 100000; }
static bool c_feeding(void) { if (t_ns > fed_at) feeding = false; return feeding; }
static void c_nofeed(void) { feeding = false; nback = 0; }
static const stream_hal_t hal = { c_send, c_busy, c_dreq, c_dack, c_reset, c_request, c_turn, c_done, c_end, c_feed, c_feeding, c_nofeed };
static bool ready, was_ready; static unsigned long syncs, counted; static double sync_at;
static void card(void) {
    while (next_poll <= t_ns) {
        next_poll += rnd(1000, 6000);                        // the card's main loop
        ready = out >> P_READY & 1; if (ready != was_ready) { stream_link_down(&s); was_ready = ready; card_out = ready; }
        if (rand() % 60000 == 0) { stream_reset(&s); base += 0x1000000; wr = 0; }
        uint32_t sp = RING_WORDS - stream_used(&s), n = (uint32_t)(rand() % 40); if (rand() % 400 == 0) next_poll += 400000;
        if (n > sp) n = sp;
        for (uint32_t i = 0; i < n; i++, wr++) ring[wr % RING_WORDS] = base + wr + 1;
        stream_poll(&s, wr, ready, (uint32_t)(next_poll / 1000));
    } }
static void tick(void) { t_ns += rnd(40, 120); card(); }
void gpio_set(int pin) { tick(); uint32_t was = out; out |= 1u << pin;
    if (pin == P_SYNC && !(was >> P_SYNC & 1)) { if (ready && t_ns > sync_at + 50000) counted++; sync_at = t_ns; }     // as the card's interrupt does, which may be 50 us late
    if (pin == P_SOE && !(was >> P_SOE & 1)) { if (rand() % 1000000 < slips) return; if (++fed < 512) { held = bus; bus = (uint8_t)(block[fed / 4] >> (8 * (fed % 4))); change_at = t_ns + 40; } } }
void gpio_clr(int pin) { tick(); bool was = out >> pin & 1; out &= ~(1u << pin);
    if (pin == P_SWE && was && taking && pi_out && took < (int)PIECE_WORDS * 4) {
        if (rand() % 1000000 < slips) return;
        ((uint8_t *)into)[took++] = pi_byte ^ (uint8_t)(rand() % 1000000 < noise ? 1 << rand() % 8 : 0); free_at = t_ns + 500; } }
void gpio_byte(uint8_t v) { tick(); pi_byte = v; }
void gpio_bus(bool o) { tick(); assert(!o || !card_out); pi_out = o; }
uint32_t gpio_lev(void) { tick(); uint8_t v = bus; if (t_ns < change_at) { v = held ^ (uint8_t)rand(); } if (rand() % 1000000 < noise) v ^= (uint8_t)(1 << rand() % 8);
    return (uint32_t)v << P_D0 | (dreq ? 1u << P_DREQ : 0); }
// ---- the Pi: link_run runs here, and the render side is drained whenever it naps or reads
static volatile bool stop; static bool live; static unsigned long got, blocks, sessions; static uint32_t sbase;
static unsigned long answers, right; static uint32_t asked, a_seed;
static void answer(void) {                       // a picture of a random size, once the last one has gone out
    static uint32_t pic[30000];
    if (asked && nback >= asked * 2) { for (uint32_t i = 0; i < asked * 2; i++) assert(back[i] == (uint16_t)((a_seed + i / 2) * 2654435761u >> (i & 1 ? 16 : 0))); assert(nback == asked * 2); right++; asked = 0; nback = 0; }
    if (asked || rand() % 40) return;
    asked = 1 + (uint32_t)rand() % 20000; a_seed = (uint32_t)rand(); nback = 0; answers++;
    for (uint32_t i = 0; i < asked; i++) pic[i] = (a_seed + i) * 2654435761u;
    link_answer(pic, asked); }
static void drain(void) { uint32_t n; bool reset; const uint32_t *d; while ((d = link_peek(&n, &reset))) {
    if (reset) { asked = 0; live = true; sbase = d[0] & 0xff000000; expect = 1; sessions++; }
    if (live) for (uint32_t i = 0; i < n; i++) if (d[i] != sbase + expect++) { printf("link: FAILED, word %u is %x, not %x\n", i, d[i], sbase + expect - 1); exit(1); }
    got += n; blocks++; link_pop(); if (live && !(rand() % 3)) { t_ns += 100000; syncs++; link_sync(); } if (live) answer(); if (blocks >= target) stop = true; } }
void nap(long us); void nap(long us) { t_ns += us * 1000.0; card(); drain(); }
static void go(const char *name, int seed, uint32_t n, int nz, int sl) {
    srand((unsigned)seed); noise = nz; slips = sl; target = n; stop = false; live = false; got = blocks = sessions = 0; out = 1u << P_SOE | 1u << P_SWE; dreq = false; pi_out = taking = false; card_out = false; asked = nback = 0; answers = right = 0; syncs = counted = 0; sync_at = -1e9; was_ready = false; t_ns = 0; next_poll = 0; wr = 0; base = 0;
    memset(&lstats, 0, sizeof lstats); stream_init(&s, ring, &hal); link_run(&stop); drain();
    assert(sessions > 0); assert(right > 20); printf("      %lu pictures sent back whole, of %lu (the rest were cut off by a reset or the end)\n", right, answers);
    printf("link: ok, %s: %lu blocks, %lu words in order, %lu sessions, %u resent, %u errors, %.1f MB/s when busy\n", name, blocks, got, sessions, lstats.resent, lstats.errors, got * 4 / t_ns * 1000);
    printf("      %lu frames done, and the card counted %lu\n", syncs, counted); if (counted != syncs) { puts("link: FAILED, a frame-done signal was lost"); exit(1); }
    if (!nz && !sl) assert(!lstats.resent && !lstats.errors); else assert(lstats.resent > 10); }
int main(void) {
    for (int i = 0; i < 3; i++) go("clean", i, 20000, 0, 0);
    go("one clock pulse in 100,000 lost", 9, 20000, 0, 10);
    go("one read in 100,000 wrong", 10, 20000, 10, 0);
    return 0; }
