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
// the picture coming back
static bool swe, lines_pi, armed, arrived, fed_on; static uint32_t *slot; static const uint32_t *fp; static uint32_t fleft;
static uint32_t rd_want, rd_got; static uint32_t rbase; static bool rlive;
static bool greq(void) { return swe; }
static void turn(uint32_t *p) { assert(!armed && !lines_pi); slot = p; armed = true; arrived = false; }
static bool tdone(void) { return arrived; }
static void tend(bool drive) { (void)drive; assert(armed && !lines_pi); armed = false; }
static void feed(const uint32_t *p, uint32_t n) { assert(!fed_on && n); fp = p; fleft = n; fed_on = true; }
static bool fbusy(void) { if (fed_on && !fleft) fed_on = false; return fed_on; }
static void fstop(void) { fed_on = false; fleft = 0; }
static const stream_hal_t h = { snd, bsy, sdreq, gdack, lrst, greq, turn, tdone, tend, feed, fbusy, fstop };
static unsigned long back_words, twice, spoiled, lost_old;
static void back_test(void) {
    for (int seed = 0; seed < 40; seed++) {
        srand(seed); dreq = dack = have = swe = armed = lines_pi = false; busy = 0; fstop(); stream_init(&s, ring, &h);
        uint32_t w = 0, now = 0, sess = 1, pi_sess = 0, next = 0, total = 0, no = 0, read_ = 0, taken = 0; uint16_t last = 0; int state = 0; bool again = false; (void)rbase; (void)rlive; (void)rd_want; (void)rd_got;
        ring[0] = sess; w = 1; bool ready = true; unsigned guard = 0; int sessions = 0;
        while (sessions < 30) {
            assert(++guard < 20000000); now += rand() % 50; stream_poll(&s, w, ready, now);
            if (!ready) { ready = true; continue; }
            // the PC: reads what is ready, in order, and now and then starts again
            uint16_t r = (uint16_t)s.readable; taken += (uint16_t)(r - last); last = r;
            for (int k = rand() % 900; k-- && read_ < taken; ) { assert(fleft); uint32_t v = *fp++; fleft--; assert(v == (sess << 20 | (read_ / 2))); read_ += 2; back_words++; }
            if (rand() % 60000 == 0 || (total && pi_sess == sess && read_ >= total * 2 && rand() % 50 == 0)) { stream_reset(&s); sess++; sessions++; ring[0] = sess; w = 1; read_ = taken = 0; last = 0; lost_old += armed; continue; }
            // the Pi
            if (rand() % 3) continue;
            if (state == 0 && dreq && have) {
                uint32_t n = link_[0] & 0xff; have = false; busy = 0; swe = false; dack = true;
                if (n) { if (link_[0] >> 15 & 1) { pi_sess = link_[1]; next = 0; total = 1 + rand() % 40000; } state = 1; } else state = 2;
            } else if (state == 1 && !dreq) { dack = false; state = 0; }
            else if (state == 2 && !dreq) {
                assert(armed); lines_pi = true; uint32_t n = pi_sess && next < total ? total - next : 0; if (n > PIECE_DATA) n = PIECE_DATA;
                uint32_t sum = PIECE_HEADER(0, no, n); for (uint32_t i = 0; i < PIECE_DATA; i++) sum += slot[1 + i] = i < n ? pi_sess << 20 | (next + i) : 0;
                slot[0] = PIECE_HEADER(block_check(sum), no, n); lines_pi = false; state = 3; again = false;
                if (rand() % 30 == 0) { slot[rand() % PIECE_WORDS] ^= 1u << rand() % 32; again = true; spoiled++; }
                arrived = true;
            } else if (state == 3 && again) { assert(!dreq); if (rand() % 50 == 0) { dack = false; ready = false; have = false; state = 0; } }
            else if (state == 3 && dreq) {
                if (rand() % 30 == 0) { dack = false; ready = false; have = false; state = 0; twice++; continue; }        // the Pi missed the answer: it sends the same one again
                dack = false; state = 4; }
            else if (state == 4 && !dreq) { uint32_t n = slot[0] & 0x7ff; no++; next += n; state = 0; }
            if (state == 0 && !swe && pi_sess && next < total) swe = true;
        }
    }
    assert(twice > 20 && spoiled > 20 && lost_old > 5);
    printf("read-back: ok, %lu words in order, %lu pieces damaged, %lu sent twice, %lu cut off by a reset\n", back_words, spoiled, twice, lost_old);
}
int main(void) {
    back_test();
    swe = false; fstop(); armed = false;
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
