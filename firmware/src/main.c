// Glide ISA card, RP2354B firmware.
// ISA writes -> PIO0 -> DMA -> 256 KB ring -> DMA -> PIO2 -> Pi Zero 2 W.
#include <stdio.h>
#include "hardware/clocks.h"
#include "hardware/dma.h"
#include "hardware/gpio.h"
#include "hardware/irq.h"
#include "hardware/pio.h"
#include "hardware/sync.h"
#include "pico/stdlib.h"
#include "isa.pio.h"
#include "pi_link.pio.h"
#include "pins.h"
#include "regs.h"
#include "stream.h"

_Static_assert(BUFFER_BYTES == RING_WORDS * 4, "buffer size");
#define HALF_WORDS (RING_WORDS / 2)

static uint32_t ring[RING_WORDS] __attribute__((aligned(4)));
static stream_t stream;

// PIO0 (GPIO 0-31): SM0 stream, SM1 register writes. PIO1 (0-31): SM0 reads.
// PIO2 (GPIO 16-47): SM0 Pi link.
#define PIO_WR   pio0
#define PIO_RD   pio1
#define PIO_PI   pio2
#define SM_DATA  0
#define SM_REGS  1
#define SM_READ  0
#define SM_PI    0
#define SM_BACK  1
static uint off_data, off_regs, off_read, off_pi, off_back;
static int rx_dma[2], tx_dma, back_dma, feed_dma;
static volatile uint32_t halves_done;
static volatile uint32_t swaps;
static volatile uint16_t scratch;
static volatile uint32_t pending_ctl;          // bit 31 = present
static uint8_t token;

static inline uint32_t bswap16x2(uint32_t v) { return ((v & 0x00ff00ffu) << 8) | ((v >> 8) & 0x00ff00ffu); }

// ---------------------------------------------------------------- receive DMA
// Two channels take half the ring each and chain to one another for ever.
static void __not_in_flash_func(rx_dma_irq)(void) {
    for (int i = 0; i < 2; i++) {
        if (dma_hw->ints0 & (1u << rx_dma[i])) {
            dma_hw->ints0 = 1u << rx_dma[i];
            dma_channel_set_write_addr(rx_dma[i], &ring[i * HALF_WORDS], false);
            halves_done++;
        }
    }
}

static uint32_t rx_words(void) {               // total words received since reset
    uint32_t irq = save_and_disable_interrupts();
    uint32_t h = halves_done;
    uint32_t left = dma_hw->ch[rx_dma[h & 1]].transfer_count & DMA_CH0_TRANS_COUNT_COUNT_BITS;
    if (dma_hw->intr & (1u << rx_dma[h & 1])) { // finished, but the IRQ has not run yet
        h++;
        left = dma_hw->ch[rx_dma[h & 1]].transfer_count & DMA_CH0_TRANS_COUNT_COUNT_BITS;
    }
    restore_interrupts(irq);
    return h * HALF_WORDS + (HALF_WORDS - left);
}

static void rx_start(void) {
    pio_sm_set_enabled(PIO_WR, SM_DATA, false);
    for (int i = 0; i < 2; i++) {              // break the chain, then stop both
        dma_channel_config c = dma_get_channel_config(rx_dma[i]);
        channel_config_set_chain_to(&c, rx_dma[i]);
        dma_channel_set_config(rx_dma[i], &c, false);
    }
    dma_channel_abort(rx_dma[0]);
    dma_channel_abort(rx_dma[1]);
    dma_hw->ints0 = (1u << rx_dma[0]) | (1u << rx_dma[1]);
    halves_done = 0;
    pio_sm_clear_fifos(PIO_WR, SM_DATA);
    pio_sm_restart(PIO_WR, SM_DATA);           // also drops an odd half-word
    pio_sm_exec(PIO_WR, SM_DATA, pio_encode_jmp(off_data));
    for (int i = 1; i >= 0; i--) {             // channel 0 last: that starts it
        dma_channel_config c = dma_channel_get_default_config(rx_dma[i]);
        channel_config_set_transfer_data_size(&c, DMA_SIZE_32);
        channel_config_set_read_increment(&c, false);
        channel_config_set_write_increment(&c, true);
        channel_config_set_bswap(&c, true);    // undoes the swapped byte lanes
        channel_config_set_dreq(&c, pio_get_dreq(PIO_WR, SM_DATA, false));
        channel_config_set_chain_to(&c, rx_dma[i ^ 1]);
        channel_config_set_high_priority(&c, true);
        dma_channel_configure(rx_dma[i], &c, &ring[i * HALF_WORDS], &PIO_WR->rxf[SM_DATA], HALF_WORDS, i == 0);
    }
    pio_sm_set_enabled(PIO_WR, SM_DATA, true);
}

// ---------------------------------------------------------------- Pi link
static void hal_send(const uint32_t *block) {
    dma_channel_config c = dma_channel_get_default_config(tx_dma);
    channel_config_set_transfer_data_size(&c, DMA_SIZE_32);
    channel_config_set_read_increment(&c, true);
    channel_config_set_write_increment(&c, false);
    channel_config_set_dreq(&c, pio_get_dreq(PIO_PI, SM_PI, true));
    dma_channel_configure(tx_dma, &c, &PIO_PI->txf[SM_PI], block, BLOCK_WORDS, true);
}
static bool hal_send_busy(void) { return dma_channel_is_busy(tx_dma); }
static void hal_dreq(bool on) { gpio_put(PIN_PI_DREQ, on); }
static bool hal_dack(void) { return gpio_get(PIN_PI_DACK); }
static void hal_link_reset(void) {
    dma_channel_abort(tx_dma);
    pio_sm_set_enabled(PIO_PI, SM_PI, false);
    pio_sm_clear_fifos(PIO_PI, SM_PI);
    pio_sm_restart(PIO_PI, SM_PI);
    pio_sm_exec(PIO_PI, SM_PI, pio_encode_jmp(off_pi));
    pio_sm_set_enabled(PIO_PI, SM_PI, true);
}
// The card must not drive an unpowered or booting Pi.
static void pi_drive(bool on) {
    pio_sm_set_consecutive_pindirs(PIO_PI, SM_PI, PIN_PI_D_BASE, 8, on);
    gpio_set_dir(PIN_PI_DREQ, on);
}

// ---------------------------------------------------------------- the picture coming back
static bool hal_request(void) { return !gpio_get(PIN_PI_SWE_N); }
static void hal_turn(uint32_t *piece) {
    pio_sm_set_consecutive_pindirs(PIO_PI, SM_PI, PIN_PI_D_BASE, 8, false);
    pio_sm_clear_fifos(PIO_PI, SM_BACK);
    pio_sm_restart(PIO_PI, SM_BACK);
    pio_sm_exec(PIO_PI, SM_BACK, pio_encode_jmp(off_back));
    dma_channel_config c = dma_channel_get_default_config(back_dma);
    channel_config_set_transfer_data_size(&c, DMA_SIZE_32);
    channel_config_set_read_increment(&c, false);
    channel_config_set_write_increment(&c, true);
    channel_config_set_dreq(&c, pio_get_dreq(PIO_PI, SM_BACK, false));
    dma_channel_configure(back_dma, &c, piece, &PIO_PI->rxf[SM_BACK], PIECE_WORDS, true);
    pio_sm_set_enabled(PIO_PI, SM_BACK, true);
}
static bool hal_turn_done(void) { return !dma_channel_is_busy(back_dma); }
static void hal_turn_end(bool drive) {
    pio_sm_set_enabled(PIO_PI, SM_BACK, false);
    dma_channel_abort(back_dma);
    hal_link_reset();
    pio_sm_set_consecutive_pindirs(PIO_PI, SM_PI, PIN_PI_D_BASE, 8, drive);
}
static void hal_feed(const uint32_t *p, uint32_t words) {
    dma_channel_config c = dma_channel_get_default_config(feed_dma);
    channel_config_set_transfer_data_size(&c, DMA_SIZE_16);
    channel_config_set_read_increment(&c, true);
    channel_config_set_write_increment(&c, false);
    channel_config_set_bswap(&c, true);        // swapped byte lanes
    channel_config_set_dreq(&c, pio_get_dreq(PIO_RD, SM_READ, true));
    dma_channel_configure(feed_dma, &c, &PIO_RD->txf[SM_READ], p, words * 2, true);
}
static bool hal_feed_busy(void) { return dma_channel_is_busy(feed_dma); }
// Up to four words stay in the FIFO: the driver reads them away after a reset.
static void hal_feed_stop(void) { dma_channel_abort(feed_dma); }
static const stream_hal_t hal = { hal_send, hal_send_busy, hal_dreq, hal_dack, hal_link_reset,
    hal_request, hal_turn, hal_turn_done, hal_turn_end, hal_feed, hal_feed_busy, hal_feed_stop };

// ---------------------------------------------------------------- interrupts
/* Early RP2350 chips (erratum E9) hold an undriven pin at about 2 V against their own pull-down while its input is on.
   So READY stayed high after the Pi had lost its power. Its input is therefore on only while it is read, and only here. */
static volatile bool pi_is_ready;
static bool __not_in_flash_func(read_ready)(void) {
    gpio_set_input_enabled(PIN_PI_READY, true);
    busy_wait_at_least_cycles(12);
    bool r = gpio_get(PIN_PI_READY);
    gpio_set_input_enabled(PIN_PI_READY, false);
    return pi_is_ready = r;
}

static void __not_in_flash_func(gpio_irq)(void) {
    if (gpio_get_irq_event_mask(PIN_PI_SYNC) & GPIO_IRQ_EDGE_RISE) {
        gpio_acknowledge_irq(PIN_PI_SYNC, GPIO_IRQ_EDGE_RISE);
        if (pi_is_ready) swaps++;
    }
}

static void __not_in_flash_func(regs_irq)(void) {
    while (!pio_sm_is_rx_fifo_empty(PIO_WR, SM_REGS)) {
        uint32_t raw = PIO_WR->rxf[SM_REGS];
        uint16_t v = (uint16_t)__builtin_bswap16((uint16_t)raw);
        switch ((raw >> PIN_SA_BASE) & 0x1e) {
        case REG_CONTROL: pending_ctl = 0x80000000u | v; break;
        case REG_SCRATCH: scratch = v; break;
        }
    }
}

// ---------------------------------------------------------------- registers
static void publish(bool pi_ready) {
    uint32_t st = (pi_ready ? ST_PI_READY : 0) | (stream.overflow ? ST_OVERFLOW : 0)
                | (stream_used(&stream) ? 0 : ST_EMPTY) | (stream.test ? ST_TEST : 0) | ((uint32_t)token << 8);
    io_rw_32 *r = PIO_RD->rxf_putget[SM_READ];
    r[0] = bswap16x2(CARD_ID | (FW_VERSION << 16));
    r[2] = bswap16x2((swaps & 0xffff) | ((uint32_t)scratch << 16));
    r[3] = bswap16x2(stream.test ? stream.sum : stream.readable & 0xffff);
    __dmb();
    r[1] = bswap16x2(st | ((uint32_t)stream_consumed16(&stream) << 16)); // last: the token vouches for the rest
}

static void control(uint32_t v) {
    if (v & CTL_RESET) {
        if (HAS_ISA) rx_start();
        stream_reset(&stream);
    }
    if (v & CTL_CLEAR_ERR) stream.overflow = false;
    if (v & CTL_FLUSH) stream.flush = true;
    stream.test = v & CTL_TEST;
    token = (uint8_t)(v >> 8);
}

// ---------------------------------------------------------------- set-up
static void sm_isa(PIO pio, uint sm, pio_sm_config *c, uint off, uint push_bits) {
    sm_config_set_in_pins(c, 0);
    sm_config_set_jmp_pin(c, PIN_SEL_N);
    sm_config_set_out_shift(c, true, false, 32);
    if (push_bits) {
        sm_config_set_in_shift(c, false, true, push_bits);
        sm_config_set_fifo_join(c, PIO_FIFO_JOIN_RX);
    }
    pio_sm_init(pio, sm, off, c);
}

static void init_hw(void) {
    if (HAS_ISA) {
        for (uint p = 0; p <= PIN_SEL_N; p++) { gpio_init(p); gpio_pull_down(p); }
        gpio_disable_pulls(PIN_SEL_N); gpio_disable_pulls(PIN_IOR_N); gpio_disable_pulls(PIN_IOW_N);
    }
    gpio_init(PIN_PI_READY); gpio_pull_down(PIN_PI_READY);
    gpio_init(PIN_PI_SYNC);  gpio_pull_down(PIN_PI_SYNC);
    gpio_init(PIN_PI_DACK);  gpio_pull_down(PIN_PI_DACK);
    gpio_init(PIN_PI_SOE_N); gpio_pull_up(PIN_PI_SOE_N);
    gpio_init(PIN_PI_SWE_N); gpio_pull_up(PIN_PI_SWE_N);
    gpio_init(PIN_PI_DREQ);  gpio_pull_down(PIN_PI_DREQ);
    gpio_init(PIN_LED);      gpio_set_dir(PIN_LED, true);

    rx_dma[0] = dma_claim_unused_channel(true);
    rx_dma[1] = dma_claim_unused_channel(true);
    tx_dma = dma_claim_unused_channel(true);
    back_dma = dma_claim_unused_channel(true);
    feed_dma = dma_claim_unused_channel(true);

    pio_sm_config c;
    if (HAS_ISA) {
        // Reads first: the outputs start undriven and WAIT starts released.
        off_read = pio_add_program(PIO_RD, &isa_read_program);
        c = isa_read_program_get_default_config(off_read);
        sm_config_set_out_pins(&c, PIN_D_BASE, 16);
        sm_config_set_sideset_pins(&c, PIN_WAIT);
        sm_isa(PIO_RD, SM_READ, &c, off_read, 0);
        pio_sm_set_pins_with_mask(PIO_RD, SM_READ, 0, 1u << PIN_WAIT);
        pio_sm_set_pindirs_with_mask(PIO_RD, SM_READ, 1u << PIN_WAIT, (1u << PIN_WAIT) | 0xffffu);
        for (uint p = 0; p < 16; p++) { pio_gpio_init(PIO_RD, p); gpio_set_slew_rate(p, GPIO_SLEW_RATE_FAST); }
        pio_gpio_init(PIO_RD, PIN_WAIT);

        off_data = pio_add_program(PIO_WR, &isa_data_program);
        c = isa_data_program_get_default_config(off_data);
        sm_isa(PIO_WR, SM_DATA, &c, off_data, 32);
        off_regs = pio_add_program(PIO_WR, &isa_regs_program);
        c = isa_regs_program_get_default_config(off_regs);
        sm_isa(PIO_WR, SM_REGS, &c, off_regs, 32);
    }
    pio_set_gpio_base(PIO_PI, PI_PIO_BASE);
    off_pi = pio_add_program(PIO_PI, LINK_PROGRAM(&pi_tx_program));
    c = pi_tx_program_get_default_config(off_pi);
    sm_config_set_out_pins(&c, PIN_PI_D_BASE, 8);
    sm_config_set_out_shift(&c, true, true, 32);
    sm_config_set_fifo_join(&c, PIO_FIFO_JOIN_TX);
    pio_sm_init(PIO_PI, SM_PI, off_pi, &c);
    off_back = pio_add_program(PIO_PI, LINK_PROGRAM(&pi_rx_program));
    c = pi_rx_program_get_default_config(off_back);
    sm_config_set_in_pins(&c, PIN_PI_D_BASE);
    sm_config_set_in_shift(&c, true, true, 32);
    sm_config_set_fifo_join(&c, PIO_FIFO_JOIN_RX);
    pio_sm_init(PIO_PI, SM_BACK, off_back, &c);
    for (uint p = 0; p < 8; p++) pio_gpio_init(PIO_PI, PIN_PI_D_BASE + p);
    pi_drive(false);

    irq_set_exclusive_handler(DMA_IRQ_0, rx_dma_irq);
    dma_channel_set_irq0_enabled(rx_dma[0], true);
    dma_channel_set_irq0_enabled(rx_dma[1], true);
    irq_set_enabled(DMA_IRQ_0, true);
    irq_set_exclusive_handler(PIO0_IRQ_0, regs_irq);
    irq_set_priority(PIO0_IRQ_0, PICO_HIGHEST_IRQ_PRIORITY);
    pio_set_irq0_source_enabled(PIO_WR, pio_get_rx_fifo_not_empty_interrupt_source(SM_REGS), true);
    irq_set_enabled(PIO0_IRQ_0, true);
    gpio_add_raw_irq_handler(PIN_PI_SYNC, gpio_irq);
    gpio_set_irq_enabled(PIN_PI_SYNC, GPIO_IRQ_EDGE_RISE, true);
    irq_set_enabled(IO_IRQ_BANK0, true);
}

int main(void) {
    init_hw();
    AFTER_INIT();
    stream_init(&stream, ring, &hal);
    if (HAS_ISA) rx_start();
    publish(false);
    pio_sm_set_enabled(PIO_RD, SM_READ, true);
    pio_sm_set_enabled(PIO_WR, SM_REGS, HAS_ISA);
    stdio_init_all();                          // USB serial on J4, optional

    bool was_ready = false, was_reset = false;
    uint32_t next_report = 0, last_wr = 0;
    while (CARD_RUNS) {
        uint32_t now = time_us_32();
        bool reset = HAS_ISA && gpio_get(PIN_RESET);
        if (reset && !was_reset) { swaps = 0; scratch = 0; pending_ctl = 0; control(CTL_RESET); }
        was_reset = reset;

        uint32_t irq = save_and_disable_interrupts();
        uint32_t ctl = pending_ctl;
        pending_ctl = 0;
        restore_interrupts(irq);
        if (ctl) control(ctl & 0xffff);

        bool ready = read_ready();
        if (ready != was_ready) {
            stream_link_down(&stream);
            pi_drive(ready);
            was_ready = ready;
        }
        stream_poll(&stream, RX_WORDS(), ready, now);
        publish(ready);

        // LED: slow blink = no Pi, on = ready, fast blink = data lost
        gpio_put(PIN_LED, stream.overflow ? (now >> 16) & 1 : ready ? 1 : (now >> 19) & 1);
        if ((int32_t)(now - next_report) >= 0) {
            next_report = now + 1000000;
            uint32_t wr = stream.wr;
            if (stdio_usb_connected())
                printf("rx %lu words (+%lu KB/s) used %lu swaps %lu pi %d ovf %d test %d\n", (unsigned long)wr,
                       (unsigned long)((wr - last_wr) / 256), (unsigned long)stream_used(&stream), (unsigned long)swaps,
                       ready, stream.overflow, stream.test);
            last_wr = wr;
        }
    }
    return 0;
}
