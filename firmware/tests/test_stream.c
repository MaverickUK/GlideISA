// PC test of the buffer and Pi handshake: random hosts, slow Pis, dropouts, resets part-way through a block.
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/stream.h"
static uint32_t ring[RING_WORDS]; static stream_t s;
static uint32_t link_[BLOCK_WORDS]; static bool have, dreq, dack; static int busy;
static void snd(const uint32_t *p) { assert(!busy && !have); memcpy(link_, p, sizeof link_); have = true; busy = 1 + rand() % 5; }
static bool bsy(void) { if (busy) busy--; return busy; }
static void sdreq(bool o) { dreq = o; } static bool gdack(void) { return dack; }
static void lrst(void) { have = false; busy = 0; }
static const stream_hal_t h = { snd, bsy, sdreq, gdack, lrst };
int main(void) {
    unsigned long total = 0, drops = 0, blocks = 0, shorts = 0, resets = 0, midblock = 0;
    for (int seed = 0; seed < 60; seed++) {
        srand(seed); dreq = dack = have = false; busy = 0; stream_init(&s, ring, &h);
        uint32_t w = 0, target = 150000 + rand() % 100000, base = 0, expect = 1, now = rand(), consumed = 0;
        bool ready = false, live = false; uint16_t cons = 0; int seq = -1; unsigned guard = 0;
        while (expect <= target || !live) {
            assert(++guard < 50000000);
            if (rand() % 3000 == 0) {                       // the host resets, at any point
                resets++; midblock += s.link == LINK_SENDING; stream_reset(&s); base += 0x1000000; w = consumed = cons = 0; expect = 1; live = false; }
            uint16_t c = stream_consumed16(&s); consumed += (uint16_t)(c - cons); cons = c;   // what a driver does
            uint32_t space = RING_WORDS - (w - consumed * 4); assert(space <= RING_WORDS);
            uint32_t n = rand() % 700; if (rand() % 3) n = 0; if (n > space) n = space; if (n > target - w) n = target - w;
            for (uint32_t i = 0; i < n; i++, w++) ring[w % RING_WORDS] = base + w + 1;
            if (rand() % 20000 == 0 || !ready) { if (ready) drops++; ready = !ready; if (!ready) dack = false; }
            now += rand() % 40; stream_poll(&s, w, ready, now); assert(!s.overflow);
            if (ready && dreq && !dack && have && rand() % 3 == 0) {                         // the Pi reads a block
                uint32_t hd = link_[0], cnt = hd & 0xff, sum = hd & 0xffff; for (unsigned i = 1; i < BLOCK_WORDS; i++) sum += link_[i];
                assert(hd >> 16 == block_check(sum)); assert(cnt >= 1 && cnt <= BLOCK_DATA);
                int q = hd >> 8 & 0x7f; assert(seq < 0 || q == ((seq + 1) & 0x7f)); seq = q;
                for (unsigned i = cnt + 1; i < BLOCK_WORDS; i++) assert(!link_[i]);
                if (hd >> 15 & 1) live = (link_[1] ^ base) >> 24 == 0;   // first block of a session, unless the host has reset again since
                if (live) for (unsigned i = 1; i <= cnt; i++) { if (link_[i] != base + expect) { printf("seed %d got %x want %x\n", seed, link_[i], base + expect); return 1; } expect++; }
                blocks++; shorts += cnt < BLOCK_DATA; have = false; dack = true;
                int g = 0; while (s.link == LINK_SENDING) { stream_poll(&s, w, ready, now); assert(++g < 100); }
            } else if (dack && !dreq && rand() % 2) dack = false;
        }
        total += target;
    }
    assert(midblock > 20);
    // overflow must latch, and a reset must clear it
    dack = have = false; stream_init(&s, ring, &h); stream_poll(&s, RING_WORDS, false, 0); assert(!s.overflow); stream_poll(&s, RING_WORDS + 1, false, 0); assert(s.overflow);
    stream_reset(&s); assert(!s.overflow && !stream_used(&s));
    // test mode sums across the wrap, even if a block was in flight and the Pi never answers
    for (uint32_t i = 0; i < RING_WORDS; i++) ring[i] = i * 2654435761u;
    stream_poll(&s, 5, true, 0); stream_poll(&s, 5, true, 1000); assert(s.link == LINK_SENDING); stream_reset(&s);
    s.test = true; uint32_t want = 0;
    for (uint32_t i = 0; i < 100000; i++) want += ring[i % RING_WORDS];
    for (uint32_t w = 0; w <= 100000; w += 500) for (int k = 0; k < 2; k++) stream_poll(&s, w, true, 0);
    for (int k = 0; k < 200; k++) stream_poll(&s, 100000, true, 0);
    assert(s.sum == want);
    printf("stream: ok, %lu dwords in order through %lu blocks (%lu short), %lu Pi dropouts, %lu resets (%lu part-way through a block)\n", total, blocks, shorts, drops, resets, midblock); return 0;
}
