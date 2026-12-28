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
static const stream_hal_t hal = { c_send, c_busy, c_dreq, c_dack, c_reset };
static bool ready, was_ready;
static void card(void) {
    while (next_poll <= t_ns) {
        next_poll += rnd(1000, 6000);                        // the card's main loop
        ready = out >> P_READY & 1; if (ready != was_ready) { stream_link_down(&s); was_ready = ready; }
        if (rand() % 60000 == 0) { stream_reset(&s); base += 0x1000000; wr = 0; }
        uint32_t sp = RING_WORDS - stream_used(&s), n = (uint32_t)(rand() % 40); if (rand() % 400 == 0) next_poll += 400000;
        if (n > sp) n = sp;
        for (uint32_t i = 0; i < n; i++, wr++) ring[wr % RING_WORDS] = base + wr + 1;
        stream_poll(&s, wr, ready, (uint32_t)(next_poll / 1000));
    } }
static void tick(void) { t_ns += rnd(40, 120); card(); }
void gpio_set(int pin) { tick(); uint32_t was = out; out |= 1u << pin;
    if (pin == P_SOE && !(was >> P_SOE & 1)) { if (rand() % 1000000 < slips) return; if (++fed < 512) { held = bus; bus = (uint8_t)(block[fed / 4] >> (8 * (fed % 4))); change_at = t_ns + 40; } } }
void gpio_clr(int pin) { tick(); out &= ~(1u << pin); }
uint32_t gpio_lev(void) { tick(); uint8_t v = bus; if (t_ns < change_at) { v = held ^ (uint8_t)rand(); } if (rand() % 1000000 < noise) v ^= (uint8_t)(1 << rand() % 8);
    return (uint32_t)v << P_D0 | (dreq ? 1u << P_DREQ : 0); }
// ---- the Pi: link_run runs here, and the render side is drained whenever it naps or reads
static volatile bool stop; static bool live; static unsigned long got, blocks, sessions; static uint32_t sbase;
static void drain(void) { uint32_t n; bool reset; const uint32_t *d; while ((d = link_peek(&n, &reset))) {
    if (reset) { live = true; sbase = d[0] & 0xff000000; expect = 1; sessions++; }
    if (live) for (uint32_t i = 0; i < n; i++) if (d[i] != sbase + expect++) { printf("link: FAILED, word %u is %x, not %x\n", i, d[i], sbase + expect - 1); exit(1); }
    got += n; blocks++; link_pop(); if (blocks >= target) stop = true; } }
void nap(long us); void nap(long us) { t_ns += us * 1000.0; card(); drain(); }
static void go(const char *name, int seed, uint32_t n, int nz, int sl) {
    srand((unsigned)seed); noise = nz; slips = sl; target = n; stop = false; live = false; got = blocks = sessions = 0; out = 1u << P_SOE; dreq = false; was_ready = false; t_ns = 0; next_poll = 0; wr = 0; base = 0;
    memset(&lstats, 0, sizeof lstats); stream_init(&s, ring, &hal); link_run(&stop); drain();
    assert(sessions > 0);
    printf("link: ok, %s: %lu blocks, %lu words in order, %lu sessions, %u resent, %u errors, %.1f MB/s when busy\n", name, blocks, got, sessions, lstats.resent, lstats.errors, got * 4 / t_ns * 1000);
    if (!nz && !sl) assert(!lstats.resent && !lstats.errors); else assert(lstats.resent > 10); }
int main(void) {
    for (int i = 0; i < 3; i++) go("clean", i, 20000, 0, 0);
    go("one clock pulse in 100,000 lost", 9, 20000, 0, 10);
    go("one read in 100,000 wrong", 10, 20000, 10, 0);
    return 0; }
