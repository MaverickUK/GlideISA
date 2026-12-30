// Included by src/pins.h for the test programs: the Pi link's pins can move, and the ISA side can be left out.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "hardware/pio.h"
typedef struct { uint8_t dreq, sync, ready, d, soe, swe, dack, led, pio_base; bool isa; } bench_pins_t;
extern bench_pins_t bench_pins;
extern volatile bool card_runs;
uint32_t bench_words(void);                           // stands in for the ISA side: dwords put into the ring so far
const pio_program_t *bench_program(const pio_program_t *p); // the same program, waiting for the pins of bench_pins
void bench_after_init(void);
#define PIN_PI_DREQ   bench_pins.dreq
#define PIN_PI_SYNC   bench_pins.sync
#define PIN_PI_READY  bench_pins.ready
#define PIN_PI_D_BASE bench_pins.d
#define PIN_PI_SOE_N  bench_pins.soe
#define PIN_PI_SWE_N  bench_pins.swe
#define PIN_PI_DACK   bench_pins.dack
#define PIN_LED       bench_pins.led
#define PI_PIO_BASE   bench_pins.pio_base
#define HAS_ISA       bench_pins.isa
#define CARD_RUNS     card_runs
#define RX_WORDS()    (HAS_ISA ? rx_words() : bench_words())
#define LINK_PROGRAM(p) bench_program(p)
#define AFTER_INIT()  bench_after_init()

#ifdef BENCH_BB48R
// On Olimex's BB48R, which has the card's own chip with all its pins: the same ones as on the card (src/pins.h)
#define BP_D     32
#define BP_SOE   40
#define BP_SWE   41
#define BP_DACK  42
#define BP_DREQ  29
#define BP_READY 31
#define BP_SYNC  30
#define BP_BASE  16
#else
// Where the Pi goes on a Pico 2: GP0 to GP13, all along one side
#define BP_BASE  0
#define BP_D     0
#define BP_SOE   8
#define BP_SWE   9
#define BP_DACK  10
#define BP_DREQ  11
#define BP_READY 12
#define BP_SYNC  13
#endif
