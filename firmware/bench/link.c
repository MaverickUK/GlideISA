// The Pi link on real wires, before there is a card: a Raspberry Pi Pico 2 stands in for it. Steps and wiring: README.md.
// Core 0 runs the card's own firmware (src/main.c), without the ISA side. Core 1 is the PC: it draws a scene, over and over,
// has a piece of picture sent back, and measures. Results go to USB serial.
#include <stdio.h>
#include "card.h"
#include "hardware/structs/io_bank0.h"
#include "../../pi/tools/demo.h"
extern const uint32_t setup_data[], setup_end[];        // setup.S

#define EVERY   (QUICK ? 6u : 300u)                      // frames between two rounds of checks
#define FLOOD   (QUICK ? 0x1000u : 0x80000u)             // dwords for the speed test
#define STUCK   (QUICK ? 60000u : 2000000u)              // microseconds without progress before saying why
#define TILE_W  64
#define TILE_H  32
#define TILE    (TILE_W * TILE_H / 2)

static volatile uint32_t made;                          // dwords put into the ring since the last start
static volatile bool start_again, running;
static volatile uint32_t taken;                         // and how many of them the Pi has had
static uint32_t answer[TILE]; static volatile uint32_t answered;
static uint32_t dropped;                                // READY went low for a moment: the Pi wants a block again

uint32_t __not_in_flash_func(bench_words)(void) {       // core 0, every turn of the card's loop
    static uint32_t seen;
    running = true;
    if (start_again) { stream_reset(&stream); swaps = 0; made = 0; seen = 0; answered = 0; taken = 0; __dmb(); start_again = false; }
    if (stream.pw != seen) {
        const uint32_t *p = stream.piece[seen % PIECE_SLOTS]; uint32_t n = p[0] & 0x7ff;
        for (uint32_t i = 0; i < n; i++) if (answered + i < TILE) answer[answered + i] = p[1 + i];
        __dmb(); answered += n; seen = stream.pw;
    }
    taken = stream.rd;
    return made;
}

static bool lost(void) {                                // has the Pi stopped? It may drop READY for 12 ms when a block came damaged
    static bool was; static uint32_t since;
    bool r = gpio_get(PIN_PI_READY); uint32_t now = time_us_32();
    if (was && !r) { since = now; dropped++; }
    was = r;
    return !r && now - since > 300000;
}
static uint32_t moved(uint pin) {                       // edges seen on a pin since the last look
    uint32_t m = (GPIO_IRQ_EDGE_RISE | GPIO_IRQ_EDGE_FALL) << (pin % 8 * 4), v = io_bank0_hw->intr[pin / 8] & m;
    io_bank0_hw->intr[pin / 8] = v; return v;
}
static void why_stuck(void) {
    printf("  STUCK: the Pi takes no more. ");
    if (!moved(BP_SOE)) printf("SOE# (GP%d) never moves: check that wire, and DREQ (GP%d).\n", BP_SOE, BP_DREQ);
    else if (moved(BP_DACK)) printf("Check DREQ (GP%d) and DACK (GP%d).\n", BP_DREQ, BP_DACK);
    else printf("It reads, and accepts nothing: check DACK (GP%d), the data wires (GP%d to GP%d) and the ground. Shorter wires help too.\n", BP_DACK, BP_D, BP_D + 7);
}
static bool wait_room(uint32_t words) {                 // false = the Pi has gone
    uint32_t t = time_us_32(), rd = taken;
    while (made - taken > RING_WORDS - 64 - words) {
        if (lost()) return false;
        if (taken != rd) { rd = taken; t = time_us_32(); }
        if (time_us_32() - t > STUCK) { why_stuck(); t = time_us_32(); }
    }
    return true;
}
static bool put(const uint32_t *p, uint32_t n) {
    while (n) {
        uint32_t k = n > 512 ? 512 : n;
        if (!wait_room(k)) return false;
        for (uint32_t i = 0; i < k; i++) ring[(made + i) % RING_WORDS] = p[i];
        __dmb(); made += k; p += k; n -= k;
    }
    return true;
}
static bool put_all(gs_t *g) { bool ok = put(g->d, (uint32_t)g->n); g->n = 0; return ok; }
static bool all_taken(void) { return wait_room(RING_WORDS - 64); }

static uint32_t tiles, tiles_bad, no_answer;
static bool picture_test(gs_t *g) {                     // 64 x 32 known pixels to the Pi's picture, and back
    static uint32_t px[TILE], seed = 1;
    for (uint32_t i = 0; i < TILE; i++) { seed = seed * 1664525u + 1013904223u; px[i] = seed ^ seed >> 15; }
    gs_cmd(g, GS_LFB, 0, 3 + TILE); gs_w(g, 100 | 60 << 16); gs_w(g, TILE_W | TILE_H << 16); gs_w(g, 0);
    memcpy(gs_room(g, TILE), px, sizeof px);
    gs_cmd(g, GS_READ, 0, 2); gs_w(g, 100 | 60 << 16); gs_w(g, TILE_W | TILE_H << 16);
    answered = 0;
    if (!all_taken() || !put_all(g) || !all_taken()) return false;
    uint32_t t = time_us_32(); tiles++;
    while (answered < TILE) {
        if (lost()) return false;
        if (time_us_32() - t > STUCK) { no_answer++; printf("  FAIL  no picture came back: check SWE# (GP%d)\n", BP_SWE); return true; }
    }
    uint32_t bad = 0; int bits = 0;
    for (uint32_t i = 0; i < TILE; i++) if (answer[i] != px[i]) { bad++; bits |= answer[i] ^ px[i]; }
    if (bad) { tiles_bad++; printf("  FAIL  picture came back wrong: %lu of %d dwords, bits %08x\n", (unsigned long)bad, TILE, bits); }
    return true;
}
static uint32_t speed;                                  // KB/s
static bool speed_test(void) {                          // a texture nobody uses, again and again
    static uint32_t b[512]; uint32_t seed = made;
    for (int i = 2; i < 512; i++) { seed = seed * 1664525u + 1013904223u; b[i] = seed ^ seed >> 15; }
    b[0] = (uint32_t)GS_HDR(GS_TEXMEM, 0, 511); b[1] = 0x180000;
    if (!all_taken()) return false;
    uint32_t t = time_us_32();
    for (uint32_t n = 0; n < FLOOD; n += 512) if (!put(b, 512)) return false;
    if (!all_taken()) return false;
    speed = (uint32_t)((uint64_t)FLOOD * 4 * 1000000 / 1024 / (time_us_32() - t));
    return true;
}

static void core1(void) {
    static uint32_t room[24576]; gs_t g = { room, 0, sizeof room / 4 };      // never grows: a frame is far smaller
    while (!running) tight_loop_contents();
    for (int session = 1;; session++) {
        uint32_t t = time_us_32();
        while (lost() || !gpio_get(PIN_PI_READY)) if (time_us_32() - t > STUCK) {
            t = time_us_32(); printf("Waiting for the Pi. Is glide_pi running on it, and READY (GP%d to the Pi's GPIO17) and ground connected?\n", BP_READY);
        }
        moved(BP_SOE); moved(BP_DACK);
        dropped = tiles = tiles_bad = no_answer = 0; speed = 0;
        start_again = true; while (start_again) tight_loop_contents();
        uint32_t words = (uint32_t)(setup_end - setup_data);
        printf("\nThe Pi is ready (%d). Sending %lu KB of textures\n", session, (unsigned long)(words / 256));
        if (!put(setup_data, words)) goto gone;
        uint32_t sent = 0, from = time_us_32(), frame0 = 0; bool sync_told = false;
        for (int frame = 0;; frame++) {
            if (frame % EVERY == 0) {
                if (!picture_test(&g) || !speed_test()) goto gone;
                uint32_t us = time_us_32() - from, shown = swaps;
                printf("%s  %4lu.%lu MB/s (ISA needs 4)   picture back: %lu of %lu right   blocks sent again: %lu   ", dropped || tiles_bad || no_answer || speed < 4096 ? "LOOK" : "ok  ",
                    (unsigned long)(speed / 1024), (unsigned long)(speed % 1024 * 10 / 1024), (unsigned long)(tiles - tiles_bad - no_answer), (unsigned long)tiles, (unsigned long)dropped);
                if (frame) printf("%lu.%lu frames/s\n", (unsigned long)((uint64_t)(shown - frame0) * 1000000 / us), (unsigned long)((uint64_t)(shown - frame0) * 10000000 / us % 10)); else printf("\n");
                from = time_us_32(); frame0 = shown;
            }
            demo_frame(&g, frame);
            if (!put_all(&g)) goto gone;
            sent++; t = time_us_32();
            while (sent - swaps > 2 && sent > swaps) {  // two frames ahead, as the driver does
                if (lost()) goto gone;
                if (time_us_32() - t > STUCK) {
                    if (taken != made) { if (!all_taken()) goto gone; t = time_us_32(); continue; }
                    if (!sync_told) printf("  FAIL  no frame signals: check SYNC (GP%d)\n", BP_SYNC);
                    sync_told = true; sent = swaps; break;
                }
            }
        }
    gone:
        g.n = 0; printf("The Pi has stopped, or READY (GP%d) has come loose.\n", BP_READY);
    }
}
void bench_after_init(void) { sink_picture(); }

int main(void) {
    bench_stdio();
    bench_pins = LINK_PINS; card_runs = true;
    multicore_launch_core1(core1);
    return card_main();
}
