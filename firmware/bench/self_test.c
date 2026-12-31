// Card self-test on a bare Raspberry Pi Pico 2. Nothing may be connected to its pins.
// Core 0 runs the card's real firmware. Core 1 plays the PC on the ISA pins, then the Pi on the link, with the Pi's real link code.
#include <stdio.h>
#include "card.h"
#include "hardware/structs/m33.h"
#include "stopwatch.pio.h"
#include "../../pi/src/link.h"
#include "../../pi/src/gpio.h"

#ifdef BENCH_BB48R      // Olimex's BB48R: only the ISA side, on GPIO0-28. The wires to the Pi may stay: this drives none of the lines that the Pi drives.
#undef PARTS
#define PARTS 1
#define BOARD "BB48R"
#define ALONE "Only the wires to the Pi may be connected."
#else
#define BOARD "Pico 2"
#define ALONE "Nothing should be connected to its pins."
#endif
#define NS(cycles) ((cycles) * 20u / 3u)
static char report[9000]; static volatile uint32_t report_n;
static volatile int failures, stage;
static void say(const char *f, ...) {
    va_list a; va_start(a, f);
    int n = vsnprintf(report + report_n, sizeof report - report_n, f, a); va_end(a);
    if (n > 0 && report_n + (uint32_t)n < sizeof report) report_n += (uint32_t)n;
}
static bool check(bool ok, const char *what) { say("  %s  %s\n", ok ? "ok  " : "FAIL", what); if (!ok) failures++; return ok; }
static uint32_t rnd_state = 1;
static uint32_t rnd(void) { uint32_t x = rnd_state; x ^= x << 13; x ^= x >> 17; x ^= x << 5; return rnd_state = x; }
static uint32_t pattern(uint32_t i) { i = (i ^ i >> 15) * 0x2c1b3c6du; i = (i ^ i >> 12) * 0x297a2d39u; return i ^ i >> 15; }
static inline uint32_t now_cycles(void) { return m33_hw->dwt_cyccnt; }
static inline void wait_from(uint32_t t, uint32_t cycles) { while (now_cycles() - t < cycles) {} }

// ------------------------------------------------------------------------------------------- the PC's side of the ISA bus
#define SM_WATCH 3                                     // in the Pi's block, which has nothing to do meanwhile
#define SM_PC 3                                        // its data lines: a spare state machine in the block that owns those pins
#define B_IOR (1u << PIN_IOR_N)
#define B_IOW (1u << PIN_IOW_N)
#define B_SEL (1u << PIN_SEL_N)
#define B_WAIT (1u << PIN_WAIT)
#define SA_MASK (31u << PIN_SA_BASE)
static uint32_t t_setup, t_strobe, t_hold, t_rec, t_late;                      // clocks
static uint32_t max_wait, max_ready, max_off;                                  // measured
static bool no_wait;                                                          // a read that did not raise WAIT

void bench_after_init(void) {
    if (!HAS_ISA) { sink_picture(); stage = 2; return; }
    uint32_t m = SA_MASK | B_IOR | B_IOW | B_SEL | 1u << PIN_RESET;
    sio_hw->gpio_set = B_IOR | B_IOW | B_SEL; sio_hw->gpio_clr = SA_MASK | 1u << PIN_RESET;
    sio_hw->gpio_oe_set = m;
    pio_sm_config c = pio_get_default_sm_config();
    sm_config_set_out_pins(&c, PIN_D_BASE, 16);
    sm_config_set_out_shift(&c, true, false, 32);
    pio_sm_init(PIO_RD, SM_PC, 0, &c);                 // never enabled: it only does what it is handed
    uint off = pio_add_program(PIO_PI, &stopwatch_program);
    c = stopwatch_program_get_default_config(off);
    sm_config_set_jmp_pin(&c, PIN_WAIT);
    sm_config_set_fifo_join(&c, PIO_FIFO_JOIN_RX);
    pio_sm_init(PIO_PI, SM_WATCH, off, &c);
    stage = 1;
}
static inline void pc(uint16_t instr) { PIO_RD->sm[SM_PC].instr = instr; __asm volatile("nop\nnop\nnop\nnop"); }
static void pc_drive(bool on) { pc(on ? 0xa0eb : 0xa0e3); pc(0x6090); }          // mov osr, ~null or null. out pindirs, 16
static inline uint16_t lanes(uint16_t v) { return __builtin_bswap16(v); }
static inline void pc_data(uint16_t v) { PIO_RD->txf[SM_PC] = lanes(v); __asm volatile("nop\nnop\nnop"); pc(0x80a0); pc(0x6010); }
static inline void address(uint32_t sa) { sio_hw->gpio_togl = (sio_hw->gpio_out ^ sa << PIN_SA_BASE) & SA_MASK; }

static void __not_in_flash_func(io_out)(uint32_t sa, uint16_t v) {              // the data lines are already the PC's
    address(sa); pc_data(v);
    uint32_t t = now_cycles(); wait_from(t, t_setup);
    sio_hw->gpio_clr = B_IOW; t = now_cycles(); wait_from(t, t_strobe);
    sio_hw->gpio_set = B_IOW; t = now_cycles(); wait_from(t, t_hold + t_rec);
}
static uint16_t __not_in_flash_func(io_in)(uint32_t sa) {
    address(sa);
    uint32_t t = now_cycles(), w; wait_from(t, t_setup);
    uint32_t irq = save_and_disable_interrupts();
    sio_hw->gpio_clr = B_IOR; t = now_cycles();
    while (!(sio_hw->gpio_in & B_WAIT) && now_cycles() - t < 60) {}
    if (now_cycles() - t >= 60) no_wait = true;
    while (sio_hw->gpio_in & B_WAIT) {}
    uint32_t v = sio_hw->gpio_in;                                              // would it be right at once?
    w = now_cycles() - t;
    if (t_late) { wait_from(t, w + t_late); v = sio_hw->gpio_in; }
    wait_from(t, t_strobe);
    sio_hw->gpio_set = B_IOR; t = now_cycles();
    while ((PIO_RD->dbg_padoe & 0xffff) && now_cycles() - t < 60) {}
    w = now_cycles() - t; if (w > max_off) max_off = w;
    restore_interrupts(irq);
    wait_from(t, t_rec);
    return lanes((uint16_t)v);
}
static void set_bus(uint32_t percent) {                 // of a 16-bit cycle on an 8.33 MHz bus
    t_setup = 13 * percent / 100; t_strobe = 27 * percent / 100; t_hold = 4 * percent / 100; t_rec = 14 * percent / 100; t_late = 0;
}
static uint16_t reg_in(uint32_t r) { pc_drive(false); uint16_t v = io_in(r); return v; }
static void reg_out(uint32_t r, uint16_t v) { pc_drive(true); io_out(r, v); pc_drive(false); }
static bool command(uint16_t bits) {
    static uint8_t tok; tok++;
    reg_out(REG_CONTROL, (uint16_t)(bits | tok << 8));
    for (int i = 0; i < 20000; i++) if (reg_in(REG_STATUS) >> 8 == tok) return true;
    return false;
}
// Sends n dwords in test mode, never more than the ring holds, and compares the sum. Returns wrong sums.
static bool stream_test(uint32_t n, uint32_t *cycles) {
    uint32_t sum = 0, sent = 0; uint16_t last = 0; uint32_t taken = 0;
    if (!command(CTL_RESET | CTL_TEST)) return false;
    uint32_t t0 = time_us_32();
    pc_drive(true);
    while (sent < n) {
        uint32_t k = n - sent > 512 ? 512 : n - sent;
        pc_drive(false);
        uint32_t t = time_us_32();
        while (sent + k - taken > RING_WORDS - 64) {
            uint16_t c = io_in(REG_CONSUMED); taken += (uint32_t)(uint16_t)(c - last) * 4; last = c;
            if (time_us_32() - t > 100000) return false;
        }
        pc_drive(true);
        for (uint32_t i = 0; i < k; i++) { uint32_t v = rnd(); sum += v; io_out((i & 7) << 1 & 14, (uint16_t)v); io_out(((i & 7) << 1 & 14) ^ 2, (uint16_t)(v >> 16)); }
        sent += k;
    }
    pc_drive(false);
    if (cycles) *cycles = time_us_32() - t0;
    uint32_t t = time_us_32();
    while (!(reg_in(REG_STATUS) & ST_EMPTY)) if (time_us_32() - t > 100000) return false;
    sleep_us(20);                                       // the registers are brought up to date between blocks
    uint32_t got = reg_in(REG_SUM_LO); got |= (uint32_t)reg_in(REG_SUM_HI) << 16;
    return got == sum && !(reg_in(REG_STATUS) & ST_OVERFLOW);
}
static void time_reads(int n) {                         // with the stopwatch
    pio_sm_set_enabled(PIO_PI, SM_WATCH, true); sleep_us(5);
    while (n--) {
        reg_in(REG_ID + (rnd() & 14)); sleep_us(1);
        if (pio_sm_get_rx_fifo_level(PIO_PI, SM_WATCH) != 2) { no_wait = true; break; }
        uint32_t a = pio_sm_get(PIO_PI, SM_WATCH) * 2 + 2, b = a + pio_sm_get(PIO_PI, SM_WATCH) * 2;
        if (a > max_wait) max_wait = a;
        if (b > max_ready) max_ready = b;
    }
    pio_sm_set_enabled(PIO_PI, SM_WATCH, false);
}
static int reg_test(int n) {                            // the ID and a scratch register: wrong answers
    int bad = 0;
    for (int i = 0; i < n; i++) {
        uint16_t v = i < 16 ? (uint16_t)(1u << i) : (uint16_t)rnd();
        if (reg_in(REG_ID) != CARD_ID) bad++;
        reg_out(REG_SCRATCH, v); sleep_us(12);
        if (reg_in(REG_SCRATCH) != v) bad++;
    }
    return bad;
}
static void isa_tests(void) {
    say("\n1. The ISA side. This chip plays the PC, at the speed of an 8.33 MHz bus\n");
    set_bus(100); pc_drive(false); sio_hw->gpio_clr = B_SEL; sleep_ms(2);      // from here the card is addressed
    check(reg_in(REG_ID) == CARD_ID && reg_in(REG_VERSION) == FW_VERSION, "the card gives its ID and version");
    int bad = reg_test(QUICK ? 40 : 3000);
    say("  %s  registers, written and read: %d wrong\n", bad ? "FAIL" : "ok  ", bad); if (bad) failures++;
    time_reads(QUICK ? 20 : 2000);
    check(!no_wait, "every read held the PC with IOCHRDY");
    say("        after IOR# falls: IOCHRDY low within %lu ns (limit 80), data ready within %lu ns\n", (unsigned long)NS(max_wait), (unsigned long)NS(max_ready));
    say("        after IOR# rises: the card lets go of the data lines within %lu ns\n", (unsigned long)NS(max_off));
    check(NS(max_wait) <= 80 && max_off < 60, "in time for the PC");

    reg_out(REG_SCRATCH, 0x1234); sleep_us(12);         // other cards' cycles
    bool quiet = true; bench_pins.led = 46;
    pc_drive(true); sio_hw->gpio_set = B_SEL;
    for (int i = 0; i < 200; i++) io_out(rnd() & 30, (uint16_t)rnd());
    pc_drive(false);
    for (int i = 0; i < 200; i++) {
        address(rnd() & 31); sio_hw->gpio_clr = B_IOR; uint32_t t = now_cycles();
        while (now_cycles() - t < 40) if (sio_hw->gpio_in & B_WAIT || PIO_RD->dbg_padoe & 0xffff) quiet = false;
        sio_hw->gpio_set = B_IOR; wait_from(now_cycles(), 20);
    }
    sio_hw->gpio_clr = B_SEL; sleep_us(12);
    check(quiet && reg_in(REG_SCRATCH) == 0x1234, "it ignores other cards' addresses");

    uint32_t us = 1, n = QUICK ? 3000 : 1000000;
    bool ok = stream_test(n, &us);
    say("  %s  %lu KB of data, checked by its sum (%lu.%02lu MB/s is as fast as this test can send)\n", ok ? "ok  " : "FAIL", (unsigned long)(n / 256), (unsigned long)(n * 4 / us), (unsigned long)((uint64_t)n * 400 / us % 100)); if (!ok) failures++;

    command(CTL_RESET); reg_out(REG_SCRATCH, 0x55aa); sleep_us(20);
    sio_hw->gpio_set = 1u << PIN_RESET; sleep_us(200); sio_hw->gpio_clr = 1u << PIN_RESET; sleep_us(200);
    check(reg_in(REG_SCRATCH) == 0 && reg_in(REG_ID) == CARD_ID, "the PC's reset button resets it");

    static const uint8_t pc_[] = { 80, 65, 50, 40, 30, 22, 15 }; uint32_t best = 100, i;
    for (i = 0; i < sizeof pc_; i++) {
        set_bus(pc_[i]);
        bool good = !reg_test(QUICK ? 10 : 200) && stream_test(QUICK ? 800 : 60000, NULL);
        if (!good) break;
        best = pc_[i];
    }
    set_bus(best);
    say("        it still works with every time of the bus cut to %lu%%: a %lu ns IOW# pulse, where ISA gives 180\n", (unsigned long)best, (unsigned long)NS(t_strobe));
    if (i < sizeof pc_) say("        it no longer works at %u%%\n", pc_[i]);
    check(best <= 65, "a good margin");
    set_bus(100); command(CTL_RESET);
}

// ------------------------------------------------------------------------------------------- the link, with the Pi's own code
uint32_t pi_read_loops = 2; volatile uint32_t pi_reads, pi_flip_at = ~0u;
static volatile uint32_t made, target;                  // core 0: dwords put into the ring, and how far to go
static volatile uint32_t good_words, bad_words, want, back_bad, back_good; static bool asked;
static volatile bool stop_pi;
static uint32_t back_target, syncs, synced;    // picture to wait for; frame signals to send, and sent
bool pi_watch; static uint32_t max_step;

uint32_t blocks_in; bool pi_waits; static uint32_t t_wait, max_gap;
void __not_in_flash_func(pi_waiting)(void) { t_wait = now_cycles(); pi_waits = true; }
void __not_in_flash_func(pi_begins)(void) {             // the first 20 blocks only: later ones wait for the checks below
    uint32_t t = now_cycles() - t_wait; pi_waits = false;
    if (blocks_in && blocks_in < 20 && t > max_gap) max_gap = t;
}
void __not_in_flash_func(pi_step_watched)(void) {       // SOE# rises, then the pins are read every clock
    uint32_t a[8], last = 0;
    register uint32_t s asm("r0") = SIO_BASE, m asm("r1") = 1u << (BP_SOE & 31); register uint32_t *to asm("r12") = a;
    asm volatile("str r1, [r0, %0]\n ldr r2, [r0, %1]\n ldr r2, [r0, %1]\n ldr r2, [r0, %1]\n ldr r3, [r0, %1]\n ldr r4, [r0, %1]\n ldr r5, [r0, %1]\n"
                 "ldr r6, [r0, %1]\n ldr r8, [r0, %1]\n ldr r9, [r0, %1]\n ldr r10, [r0, %1]\n stmia r12, {r2-r6, r8-r10}"
                 :: "i" (SIO_GPIO_OUT_SET_OFFSET), "i" (SIO_GPIO_IN_OFFSET), "r" (s), "r" (m), "r" (to) : "r2", "r3", "r4", "r5", "r6", "r8", "r9", "r10", "memory");
    for (uint32_t i = 0; i < 7; i++) if ((a[i] ^ a[7]) & 0xff) last = i + 1;
    if (last && last + 3 > max_step) max_step = last + 3;      // a[0] was read 3 clocks after SOE# rose
}

uint32_t __not_in_flash_func(bench_words)(void) {       // core 0, every turn of the card's loop
    static uint32_t seen_pw, back_at;
    if (stream.fresh && !stream.rd && made > RING_WORDS) made = 0;
    uint32_t left = target - made, room = RING_WORDS - 64 - (made - stream.rd);
    if (left > room) left = room;
    if (left > 8) left = 8;                             // little at a time: on the card this costs the processor nothing
    for (uint32_t i = 0; i < left; i++) ring[(made + i) % RING_WORDS] = pattern(made + i);
    __dmb(); made += left;
    if (stream.pw != seen_pw) {                         // a piece of picture arrived: is it right?
        const uint32_t *p = stream.piece[seen_pw % PIECE_SLOTS]; uint32_t n = p[0] & 0x7ff;
        for (uint32_t i = 0; i < n; i++) if (p[1 + i] != ~pattern(back_at + i)) back_bad++; else back_good++;
        back_at = (back_at + n) % 1500; seen_pw = stream.pw;
    }
    return made;
}
void gpio_bus(bool out) {                               // on the card these are two chips. Here the lines change hands
    if (out) {
        if (PIO_PI->dbg_padoe & 0xff) back_bad += 1000;  // the card had not let go
        sio_hw->gpio_oe_set = 0xff;
        for (uint p = 0; p < 8; p++) gpio_set_function(p, GPIO_FUNC_SIO);
    } else {
        sio_hw->gpio_oe_clr = 0xff;
        for (uint p = 0; p < 8; p++) gpio_set_function(p, GPIO_FUNC_PIO2);
    }
}
static void consume(void) {                             // what the renderer does
    static bool busy; uint32_t n; bool reset; const uint32_t *p;
    if (busy) return;
    busy = true;
    while ((p = link_peek(&n, &reset))) {
        if (reset) want = 0;
        if (synced < syncs) { link_sync(); synced++; }
        for (uint32_t i = 0; i < n; i++, want++) if (p[i] == pattern(want)) good_words++; else bad_words++;
        link_pop();
        if (asked) {
            static uint32_t a[1500];
            asked = false;
            for (uint32_t i = 0; i < 1500; i++) a[i] = ~pattern(i);
            link_answer(a, 1500);
        }
    }
    if (good_words + bad_words >= target && back_good + back_bad >= back_target) stop_pi = true;
    busy = false;
}
static absolute_time_t end;
void nap(long us) { consume(); if (time_reached(end)) stop_pi = true; if (us >= 1000) sleep_us((uint64_t)us); }

static bool link_round(uint32_t words) {   // core 1
    static uint32_t before; before = good_words + bad_words; blocks_in = 0;
    lstats = (link_stats_t){ 0 };
    stop_pi = false; target = before + words;
    end = make_timeout_time_ms(QUICK ? 300 : 5000);
    while (!stop_pi && !time_reached(end)) { link_run(&stop_pi); consume(); }
    return stop_pi && good_words + bad_words == target;
}
#if PARTS & 2
static void link_tests(void) {
    uint32_t n = QUICK ? 4000 : 500000; char b[90];
    say("\n2. The link to the Pi. This chip plays the Pi, with the Pi's own link code\n");
    sio_hw->gpio_set = 1u << BP_SOE | 1u << BP_SWE; sio_hw->gpio_clr = 1u << BP_DACK | 1u << BP_READY | 1u << BP_SYNC;
    for (uint p = BP_SOE; p <= BP_SYNC; p++) if (p != BP_DREQ) { gpio_set_function(p, GPIO_FUNC_SIO); sio_hw->gpio_oe_set = 1u << p; }
    sleep_ms(1);
    bool ok = link_round(n);
    snprintf(b, sizeof b, "%lu KB to the Pi, every dword right", (unsigned long)(n / 256));
    check(ok && !bad_words && !lstats.resent && !lstats.errors, b);
    if (bad_words || lstats.resent) say("        wrong %lu, blocks sent again %lu\n", (unsigned long)bad_words, (unsigned long)lstats.resent);

    if (!ok) { say("        the link does not run, so the rest is left out\n"); return; }
    uint32_t s0 = swaps; syncs = 20; synced = 0;
    ok = link_round(QUICK ? 4000 : 20000); sleep_us(50);
    check(ok && synced == 20 && swaps - s0 == 20, "the card counts the Pi's frame signals");
    if (swaps - s0 != 20) say("        %lu sent, %lu counted\n", (unsigned long)synced, (unsigned long)(swaps - s0));

    int rounds = QUICK ? 2 : 12;
    for (int i = 0; i < rounds; i++) { asked = true; back_target = 1500u * (i + 1); link_round(QUICK ? 3000 : 20000); }
    sleep_ms(2);
    snprintf(b, sizeof b, "%lu KB of picture back to the card: %lu wrong", (unsigned long)(back_good / 256), (unsigned long)back_bad);
    check(back_good == (uint32_t)rounds * 1500 && !back_bad && !bad_words, b);

    uint32_t again = 0, b0 = bad_words; rounds = QUICK ? 2 : 10; ok = true;
    for (int i = 0; i < rounds; i++) { pi_flip_at = pi_reads + 700 + (rnd() & 511) * 2; ok &= link_round(2000); again += lstats.resent; }
    snprintf(b, sizeof b, "%d bytes damaged on purpose: %lu blocks sent again, %lu wrong dwords got through", rounds, (unsigned long)again, (unsigned long)(bad_words - b0));
    check(ok && again >= (uint32_t)rounds / 2 && bad_words == b0, b);

    pi_watch = true; b0 = bad_words;
    ok = link_round(QUICK ? 1000 : 20000); pi_watch = false;
    snprintf(b, sizeof b, "the next byte is there within %lu ns of the Pi's step (limit 80)", (unsigned long)NS(max_step));
    check(ok && bad_words == b0 && max_step && NS(max_step) <= 80, b);

    pi_read_loops = 0; n = QUICK ? 3000 : 500000; b0 = bad_words; max_gap = 0;
    ok = link_round(n) && bad_words == b0 && !lstats.resent;
    check(ok, "just as good when this chip reads as fast as it can");
    uint32_t gap = NS(max_gap) / 1000 + 1;
    snprintf(b, sizeof b, "the card offers the next 512 bytes within %lu us (limit 30)", (unsigned long)gap);
    check(max_gap && gap <= 30, b);
}
#else
static void link_tests(void) { (void)link_round; }
#endif

static void core1(void) {
    m33_hw->demcr |= M33_DEMCR_TRCENA_BITS; m33_hw->dwt_ctrl |= 1;
    for (;;) {                                          // bench_after_init() says when, and which
        while (!stage) tight_loop_contents();
        if (stage == 1) isa_tests(); else link_tests();
        stage = 0; card_runs = false;
    }
}

int main(void) {
    gpio_init(25); gpio_set_dir(25, true);
    bench_stdio();
    for (int i = 0; i < (QUICK ? 1 : 20); i++) { gpio_xor_mask(1u << 25); sleep_ms(QUICK ? 1 : 100); }
    say("Glide ISA card firmware %u.%u, self-test on a " BOARD "\nThe chip runs at %lu MHz. " ALONE "\n", FW_VERSION >> 8, FW_VERSION & 255, (unsigned long)(clock_get_hz(clk_sys) / 1000000));
    static const bench_pins_t isa = { .dreq = 27, .sync = 28, .ready = 26, .d = 32, .soe = 40, .swe = 41, .dack = 42, .led = 46, .pio_base = 16, .isa = true };
    multicore_launch_core1(core1);
    if (PARTS & 1) { card_runs = true; run_card(&isa); }
    static bench_pins_t link; link = LINK_PINS; link.led = 14;
    if (PARTS & 2) { card_runs = true; run_card(&link); }
    if (failures) say("\n%d CHECKS FAILED. Please keep this text.\n", failures); else say("\nALL GOOD. What this cannot show: the bus buffers, the board itself, and a real PC's or Pi's timing.\n");
    gpio_init(25); gpio_set_dir(25, true);
    bool was = false;
    for (;;) {                                          // LED: on = all good, blinking = something failed
        gpio_put(25, failures ? time_us_32() >> 18 & 1 : 1);
        bool is = stdio_usb_connected();
        if ((is && !was) || getchar_timeout_us(0) >= 0 || QUICK) { if (!QUICK) sleep_ms(300); printf("%s\nPress a key to see this again.\n", report); if (QUICK) for (;;) tight_loop_contents(); }
        was = is;
        sleep_ms(20);
    }
}
