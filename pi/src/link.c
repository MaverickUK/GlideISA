#include "link.h"
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "gpio.h"
#define WORDS 128
#ifndef QUEUE
#define QUEUE 256                                // 128 KB
#endif
static uint32_t queue[QUEUE][WORDS];
static atomic_uint head, tail;
link_stats_t lstats;
int link_extra_reads;
#ifdef GPIO_SMI
static const int smi_ns[] = { 80, 160 };         // a byte. Right down to 48 on short wires: status.md
int link_smi = -1;                               // which of them. -1 = not SMI but one pin read after another
#endif

#if !defined LINK_TEST && !defined LINK_BENCH
static void nap(long us) { struct timespec t = { 0, us * 1000 }; nanosleep(&t, NULL); }
#else
void nap(long us);
#endif

/* What goes back to the PC. The render thread fills it when free (0); the reader thread sends it and frees it. */
#define PIECE 1024                               // data dwords, always sent whole
static uint32_t ans[LINK_ANSWER_MAX];
static uint32_t ans_n, ans_at, ans_session, ans_no;
static atomic_uint ans_ready;
static unsigned session, seen, seen_at;          // session: reader thread. seen: render thread
static bool asking;

/* "Frame done". The card does not count one while READY is low, and the driver waits for every one of them. The renderer may
   well finish a frame while the reader thread holds READY low, so that one is owed until READY is back. */
static atomic_uint owed; static atomic_flag pins = ATOMIC_FLAG_INIT;
static void pay(void) {
    while (atomic_load(&owed) && !atomic_flag_test_and_set(&pins)) {
        while (atomic_load(&owed)) {
            gpio_set(P_SYNC);
            for (int i = 0; i < 20; i++) (void)gpio_lev();
            gpio_clr(P_SYNC);
            if (atomic_fetch_sub(&owed, 1) > 1) nap(100);      // apart, so that the card sees two
        }
        atomic_flag_clear(&pins);
    }
}
void link_sync(void) { atomic_fetch_add(&owed, 1); pay(); }

static void restart(void) {                      // the card then offers the same data again
    gpio_set(P_SWE); asking = false;
    while (atomic_flag_test_and_set(&pins)) nap(20);
    gpio_clr(P_DACK); gpio_clr(P_READY);
    nap(12000);
    gpio_set(P_READY);
    nap(1000);                                   // the card looks at READY once a turn of its loop
    atomic_flag_clear(&pins);
    pay();
}

static void read_block(uint8_t *p) {
    int extra = link_extra_reads;
#ifdef GPIO_SMI
    if (link_smi >= 0) { if (!smi_read((uint32_t *)p, smi_ns[link_smi] + 16 * extra)) memset(p, 0xff, WORDS * 4); return; }
#endif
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

static bool whole(const uint32_t *b) {
    uint32_t sum = b[0] & 0xffff;
    for (int i = 1; i < WORDS; i++) sum += b[i];
    return (b[0] & 0xff) < WORDS && b[0] >> 16 == ((sum ^ sum >> 16) & 0xffff);
}
static bool wait_dreq(bool high, int tries) {    // a register read takes 40 ns or more
    for (int i = 0; (gpio_lev() >> P_DREQ & 1) != high; i++) if (i > tries) return false;
    return true;
}
static void put_dword(uint32_t v) {
    for (int k = 0; k < 4; k++, v >>= 8) {
        gpio_byte((uint8_t)v);
        gpio_clr(P_SWE);                         // the card samples just after this edge
        (void)gpio_lev();
        for (int e = 0; e < link_extra_reads; e++) (void)gpio_lev();
        gpio_set(P_SWE);
        (void)gpio_lev();
    }
}
/* The card has offered the lines: its block had no data. DREQ is still high. False = start the link again. */
static bool send_piece(void) {
    uint32_t n = atomic_load_explicit(&ans_ready, memory_order_acquire) ? ans_n - ans_at : 0, sum;
    const uint32_t *p = ans + ans_at;
    if (n > PIECE) n = PIECE;
    gpio_set(P_SWE); asking = false;
    gpio_set(P_DACK);
    if (!wait_dreq(false, 200000)) return false;
    gpio_bus(true);
    sum = (ans_no & 31) << 11 | n;
    for (uint32_t i = 0; i < n; i++) sum += p[i];
    put_dword(((sum ^ sum >> 16) & 0xffff) << 16 | (ans_no & 31) << 11 | n);
    for (uint32_t i = 0; i < PIECE; i++) put_dword(i < n ? p[i] : 0);
    gpio_bus(false);
    if (!wait_dreq(true, 200000)) return false;  // it did not arrive whole
    gpio_clr(P_DACK);
    if (!wait_dreq(false, 200000)) return false;
    ans_no++; ans_at += n; lstats.answered += n;
    if (n && ans_at == ans_n) atomic_store_explicit(&ans_ready, 0, memory_order_release);
    return true;
}
void link_answer(const uint32_t *p, uint32_t n) {
    for (int i = 0; atomic_load_explicit(&ans_ready, memory_order_acquire); i++) { if (i > 1000) return; nap(100); }
    if (!n || n > LINK_ANSWER_MAX) return;
    memcpy(ans, p, n * 4);
    ans_n = n; ans_at = 0; ans_session = seen;
    atomic_store_explicit(&ans_ready, 1, memory_order_release);
}

void link_run(volatile bool *stop) {
    int idle = 0, last_seq = -1, bad = 0;
    gpio_clr(P_READY);
    nap(12000);
    gpio_set(P_READY);
    while (!*stop) {
        if (atomic_load_explicit(&ans_ready, memory_order_acquire)) {
            idle = 0;
            if (ans_session != session) {        // for a game that has gone
                gpio_set(P_SWE); asking = false;
                atomic_store_explicit(&ans_ready, 0, memory_order_release);
            } else if (!asking) { gpio_clr(P_SWE); asking = true; }
        }
        unsigned h = atomic_load_explicit(&head, memory_order_relaxed);
        if (h - atomic_load_explicit(&tail, memory_order_acquire) >= QUEUE) { nap(50); continue; }
        if (!(gpio_lev() >> P_DREQ & 1)) { if (++idle > 2000) nap(idle > 12000 ? 1000 : 50); if (idle > 20000) idle = 20000; continue; }     // nothing for about a second: no game, so let the processor rest
        idle = 0;
        uint32_t *b = queue[h % QUEUE];
        (void)gpio_lev(); (void)gpio_lev();      // DREQ can rise just before the first byte is on the pins
        read_block((uint8_t *)b);
        bool right = whole(b);
#ifdef GPIO_SMI
        for (int i = 1; !right && link_smi >= 0 && smi_late(b, i); i++) right = whole(b);
#endif
        uint32_t hd = b[0], n = hd & 0xff;
        if (!right || !(gpio_lev() >> P_DREQ & 1)) {
            lstats.resent++;
#ifdef GPIO_SMI
            if (link_smi >= 0 && ++bad == 4) {   // four in a row: more time for each byte, and then the old way
                bad = 0; if (++link_smi >= (int)(sizeof smi_ns / sizeof *smi_ns)) { link_smi = -1; smi_close(); }
                fprintf(stderr, "card link: too many damaged blocks, now %s\n", link_smi < 0 ? "reading the pins one at a time" : "slower");
            }
#endif
            restart();
            continue;
        }
        bad = 0; (void)bad;
        int seq = hd >> 8 & 0x7f;
        if (last_seq >= 0 && seq != ((last_seq + 1) & 0x7f) && !(hd >> 15 & 1)) lstats.errors++;
        last_seq = seq;
        if (!n) { if (!send_piece()) { gpio_set(P_SWE); gpio_bus(false); lstats.resent++; restart(); last_seq = -1; } continue; }
        if (hd >> 15 & 1) { gpio_set(P_SWE); asking = false; }     // before the card can look
        gpio_set(P_DACK);
        int waited = 0;
        while (gpio_lev() >> P_DREQ & 1) {
            if (++waited > 100000) { nap(100); if (waited > 101000 || *stop) break; }
        }
        gpio_clr(P_DACK);
        if (waited > 100000) { lstats.errors++; restart(); last_seq = -1; continue; } // hung or gone: it will offer this again
        if (hd >> 15 & 1) session++;
        lstats.blocks++; lstats.words += n; lstats.resets += hd >> 15 & 1;
        atomic_store_explicit(&head, h + 1, memory_order_release);
    }
    gpio_set(P_SWE); asking = false;
    gpio_clr(P_READY);
}

const uint32_t *link_peek(uint32_t *n, bool *reset) {
    unsigned t = atomic_load_explicit(&tail, memory_order_relaxed);
    if (t == atomic_load_explicit(&head, memory_order_acquire)) return NULL;
    const uint32_t *b = queue[t % QUEUE];
    *n = b[0] & 0xff; *reset = b[0] >> 15 & 1;
    if (*reset && seen_at != t + 1) { seen_at = t + 1; seen++; }     // once a block, however often it is looked at
    return b + 1;
}
void link_pop(void) { atomic_fetch_add_explicit(&tail, 1, memory_order_release); }

#if !defined LINK_TEST && !defined LINK_BENCH
double link_speed(void) {
    static uint32_t w[WORDS]; uint8_t *b = (uint8_t *)w; struct timespec a, z; const int n = 4000;
    clock_gettime(CLOCK_MONOTONIC, &a);
    for (int i = 0; i < n; i++) read_block(b);
    clock_gettime(CLOCK_MONOTONIC, &z);
    return n * WORDS * 4 / ((z.tv_sec - a.tv_sec) * 1e6 + (z.tv_nsec - a.tv_nsec) * 1e-3);
}
#endif
