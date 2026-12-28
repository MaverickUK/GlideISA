#include "link.h"
#include <stdatomic.h>
#include <string.h>
#include <time.h>
#include "gpio.h"
#define WORDS 128
#define QUEUE 256                                // 128 KB
static uint32_t queue[QUEUE][WORDS];
static atomic_uint head, tail;
link_stats_t lstats;
int link_extra_reads;

#ifndef LINK_TEST
static void nap(long us) { struct timespec t = { 0, us * 1000 }; nanosleep(&t, NULL); }
#else
void nap(long us);
#endif

static void restart(void) {                      // the card then offers the same data again
    gpio_clr(P_DACK); gpio_clr(P_READY);
    nap(12000);
    gpio_set(P_READY);
}

static void read_block(uint8_t *p) {
    int extra = link_extra_reads;
    for (int i = 0; i < WORDS * 4; i++) {
        gpio_clr(P_SOE);
        uint32_t v = gpio_lev();                 // the card holds the byte until SOE# rises
        gpio_set(P_SOE);
        p[i] = (uint8_t)(v >> P_D0);
        // The card needs about 40 ns to change the byte. A register read takes at least that.
        (void)gpio_lev();
        for (int k = 0; k < extra; k++) (void)gpio_lev();
    }
}

void link_run(volatile bool *stop) {
    int idle = 0, last_seq = -1;
    gpio_clr(P_READY);
    nap(12000);
    gpio_set(P_READY);
    while (!*stop) {
        unsigned h = atomic_load_explicit(&head, memory_order_relaxed);
        if (h - atomic_load_explicit(&tail, memory_order_acquire) >= QUEUE) { nap(50); continue; }
        if (!(gpio_lev() >> P_DREQ & 1)) { if (++idle > 2000) nap(50); continue; }
        idle = 0;
        uint32_t *b = queue[h % QUEUE], sum;
        (void)gpio_lev(); (void)gpio_lev();      // DREQ can rise just before the first byte is on the pins
        read_block((uint8_t *)b);
        sum = b[0] & 0xffff;
        for (int i = 1; i < WORDS; i++) sum += b[i];
        sum ^= sum >> 16;
        uint32_t hd = b[0], n = hd & 0xff;
        if (n < 1 || n >= WORDS || hd >> 16 != (sum & 0xffff) || !(gpio_lev() >> P_DREQ & 1)) {
            lstats.resent++;
            restart();
            continue;
        }
        gpio_set(P_DACK);
        int waited = 0;
        while (gpio_lev() >> P_DREQ & 1) {
            if (++waited > 100000) { nap(100); if (waited > 101000 || *stop) break; }
        }
        gpio_clr(P_DACK);
        if (waited > 100000) { lstats.errors++; restart(); continue; } // hung or gone: it will offer this again
        int seq = hd >> 8 & 0x7f;
        if (last_seq >= 0 && seq != ((last_seq + 1) & 0x7f) && !(hd >> 15 & 1)) lstats.errors++;
        last_seq = seq;
        lstats.blocks++; lstats.words += n; lstats.resets += hd >> 15 & 1;
        atomic_store_explicit(&head, h + 1, memory_order_release);
    }
    gpio_clr(P_READY);
}

const uint32_t *link_peek(uint32_t *n, bool *reset) {
    unsigned t = atomic_load_explicit(&tail, memory_order_relaxed);
    if (t == atomic_load_explicit(&head, memory_order_acquire)) return NULL;
    const uint32_t *b = queue[t % QUEUE];
    *n = b[0] & 0xff; *reset = b[0] >> 15 & 1;
    return b + 1;
}
void link_pop(void) { atomic_fetch_add_explicit(&tail, 1, memory_order_release); }
void link_sync(void) {
    gpio_set(P_SYNC);
    for (int i = 0; i < 20; i++) (void)gpio_lev();
    gpio_clr(P_SYNC);
}

#ifndef LINK_TEST
double link_speed(void) {
    static uint8_t b[WORDS * 4]; struct timespec a, z; const int n = 4000;
    clock_gettime(CLOCK_MONOTONIC, &a);
    for (int i = 0; i < n; i++) read_block(b);
    clock_gettime(CLOCK_MONOTONIC, &z);
    return n * WORDS * 4 / ((z.tv_sec - a.tv_sec) * 1e6 + (z.tv_nsec - a.tv_nsec) * 1e-3);
}
#endif
