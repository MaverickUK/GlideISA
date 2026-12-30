// The card for DOSBox on a modern computer: its stream comes in over USB instead of the ISA bus, and goes to a real Pi over the real wires.
// Core 0 runs the card's own firmware (src/main.c), without the ISA side. Core 1 is the USB side. The other end: tools/dosbox/glideisa.cpp.
// USB full speed carries about 1 MB/s, less than ISA. Nothing here says anything about ISA's timing.
//
// Both ways, 32-bit little-endian words: a header, then n words. Header: kind 31-24, session 23-16, n 15-0.
//   from the computer:  1 = the stream   2 = start again (n = 0; the session is the new one)
//   to the computer:    1 = state: ready, swaps, words the Pi has had   2 = the picture coming back
// The computer keeps no more than BUFFER_BYTES on its way, as the driver does with a real card.
#include <stdio.h>
#include "card.h"
#include "pico/stdio_usb.h"
#include "pico/stdio/driver.h"

static volatile uint32_t made, taken; static volatile bool start_again, running;
static uint8_t session; static bool here;

uint32_t __not_in_flash_func(bench_words)(void) {       // core 0, every turn of the card's loop
    running = true;
    if (start_again) { stream_reset(&stream); swaps = 0; made = 0; taken = 0; __dmb(); start_again = false; }
    taken = stream.rd;
    return made;
}
// What comes back would go to the ISA read port. Here it is passed on to core 1, which can leave it waiting.
void bench_after_init(void) {
    static const uint16_t code[] = { 0x80a0, 0xa0c7, 0x8020 };          // pull block, mov isr osr, push block
    static const pio_program_t pass = { .instructions = code, .length = 3, .origin = -1 };
    uint off = pio_add_program(PIO_RD, &pass); pio_sm_config c = pio_get_default_sm_config();
    sm_config_set_wrap(&c, off, off + 2); pio_sm_init(PIO_RD, SM_READ, off, &c);
}
static bool back(uint16_t *h) { if (pio_sm_is_rx_fifo_empty(PIO_RD, SM_READ)) return false; *h = __builtin_bswap16((uint16_t)pio_sm_get(PIO_RD, SM_READ)); return true; }

static void say(uint32_t kind, uint32_t *b, uint32_t n) { b[0] = kind << 24 | (uint32_t)session << 16 | n; stdio_usb.out_chars((const char *)b, (int)(n + 1) * 4); }
static void begin(uint8_t s) {
    start_again = true; while (start_again) tight_loop_contents();
    uint16_t h; uint32_t t = time_us_32(); while (time_us_32() - t < 200) if (back(&h)) t = time_us_32();       // what was still on its way
    session = s;
}
static void from_usb(void) {
    static union { uint32_t w[256]; char c[1024]; } in; static uint32_t have, left; static uint8_t kind;
    if (!here) { have = left = 0; return; }
    if (RING_WORDS - 64 - (made - taken) < 256) return;  // never, if the computer keeps to the rule
    int k = stdio_usb.in_chars(in.c + have, (int)(sizeof in - have)); if (k <= 0) return;
    have += (uint32_t)k; uint32_t n = have / 4, at = made;
    for (uint32_t i = 0; i < n; i++) {
        uint32_t w = in.w[i];
        if (left) { left--; if (kind == 1) ring[at++ % RING_WORDS] = w; continue; }
        kind = (uint8_t)(w >> 24); left = w & 0xffff;
        if (kind == 2) { __dmb(); made = at; begin((uint8_t)(w >> 16)); at = 0; }
    }
    __dmb(); made = at; have &= 3; for (uint32_t i = 0; i < have; i++) in.c[i] = in.c[n * 4 + i];
}
static void to_usb(void) {
    static uint32_t b[257], n; static uint32_t t, t_back, swaps_said, taken_said; static bool ready_said, half; uint16_t h; uint32_t now = time_us_32();
    while (n < 256 && back(&h)) { if (half) b[1 + n++] |= (uint32_t)h << 16; else b[1 + n] = h; half = !half; t_back = now; }
    if (!here) { n = 0; half = false; return; }
    if (n == 256 || (n && !half && now - t_back > 50)) { uint32_t k = half ? b[1 + n] : 0; say(2, b, n); n = 0; b[1] = k; }
    uint32_t s = swaps, d = taken; bool r = pi_is_ready;
    if (s != swaps_said || r != ready_said || (d != taken_said && (d == made || now - t > 1000)) || now - t > 100000) {
        uint32_t m[4] = { 0, r, s, d }; say(1, m, 3); t = now; swaps_said = s; taken_said = d; ready_said = r;
    }
}
static void core1(void) {
    while (!running) tight_loop_contents();
    for (;;) { stdio_usb.out_flush(); here = stdio_usb_connected(); from_usb(); to_usb(); }
}
int main(void) {
    bench_pins = LINK_PINS; card_runs = true;
    bench_stdio();                                      // on this core: the SDK allows no other
    multicore_launch_core1(core1);
    return card_main();
}
