// The card's own firmware, src/main.c, as a part of the test programs. Everything in it is static, so it is included whole.
#include <stdarg.h>
#include <string.h>
#include "pico/multicore.h"
#include "pico/stdlib.h"
static void bench_stdio(void) { static bool done; if (!done) { done = true; stdio_init_all(); } }
static int no_printf(const char *f, ...) { (void)f; return 0; }
#define main card_main
#define stdio_init_all bench_stdio
#define printf no_printf
#include "../src/main.c"
#undef main
#undef stdio_init_all
#undef printf

bench_pins_t bench_pins;
volatile bool card_runs;
static const bench_pins_t LINK_PINS = { .dreq = BP_DREQ, .sync = BP_SYNC, .ready = BP_READY, .d = BP_D, .soe = BP_SOE, .swe = BP_SWE, .dack = BP_DACK, .led = 25, .pio_base = BP_BASE, .isa = false };

const pio_program_t *bench_program(const pio_program_t *p) {
    static uint16_t code[2][32]; static pio_program_t copy[2];
    int k = p == &pi_rx_program;
    uint pin = k ? PIN_PI_SWE_N : PIN_PI_SOE_N;
    copy[k] = *p; copy[k].instructions = code[k];
    copy[k].used_gpio_ranges = pin < 16 ? 1 : pin < 32 ? 2 : 4;
    for (int i = 0; i < p->length; i++) {
        uint16_t v = p->instructions[i];
        code[k][i] = (v & 0xe060) == 0x2000 ? (uint16_t)((v & ~31u) | (pin & 31)) : v;      // wait gpio
    }
    return &copy[k];
}

// Without an ISA side nobody reads the picture port, so this swallows what comes back.
static void sink_picture(void) {
    static const uint16_t code[] = { 0x80a0 };                    // pull block
    static const pio_program_t sink = { .instructions = code, .length = 1, .origin = -1 };
    uint off = pio_add_program(PIO_RD, &sink);
    pio_sm_config c = pio_get_default_sm_config();
    sm_config_set_wrap(&c, off, off);
    pio_sm_init(PIO_RD, SM_READ, off, &c);
}

// Runs the card until card_runs is cleared, then puts the chip back as it was.
__unused static void run_card(const bench_pins_t *pins) {
    bench_pins = *pins;
    card_main();
    irq_set_enabled(DMA_IRQ_0, false); irq_set_enabled(PIO0_IRQ_0, false); irq_set_enabled(IO_IRQ_BANK0, false);
    irq_remove_handler(DMA_IRQ_0, rx_dma_irq); irq_remove_handler(PIO0_IRQ_0, regs_irq);
    gpio_remove_raw_irq_handler(PIN_PI_SYNC, gpio_irq);
    int ch[] = { rx_dma[0], rx_dma[1], tx_dma, back_dma, feed_dma };
    for (int i = 0; i < 5; i++) dma_channel_set_irq0_enabled(ch[i], false);
    if (HAS_ISA) for (int i = 0; i < 2; i++) { dma_channel_config c = dma_get_channel_config(rx_dma[i]); channel_config_set_chain_to(&c, rx_dma[i]); dma_channel_set_config(rx_dma[i], &c, false); }
    for (int i = 0; i < 5; i++) { dma_channel_abort(ch[i]); dma_channel_unclaim(ch[i]); }
    pio_clear_instruction_memory(pio0); pio_clear_instruction_memory(pio1); pio_clear_instruction_memory(pio2);
    reset_block_num(RESET_PIO0); reset_block_num(RESET_PIO1); reset_block_num(RESET_PIO2);
    unreset_block_num_wait_blocking(RESET_PIO0); unreset_block_num_wait_blocking(RESET_PIO1); unreset_block_num_wait_blocking(RESET_PIO2);
    for (uint p = 0; p < 29; p++) if (p != 23) gpio_deinit(p);
    swaps = 0; scratch = 0; pending_ctl = 0; token = 0;
}
