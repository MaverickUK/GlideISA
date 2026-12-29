// pi/src/link.c on the second core of the Pico 2: the Pi's pins become GP0 to GP13. The Pi's own numbers go in and come out.
#pragma once
#include "hardware/gpio.h"
#include "hardware/structs/sio.h"
#include "bench_pins.h"
extern uint32_t pi_read_loops;                        // a register read takes 40 ns or more on a Pi; this many turns of 3 clocks here
extern volatile uint32_t pi_reads, pi_flip_at;        // for damaging a byte on purpose
static __force_inline uint32_t pi_pin(int p) {
    return 1u << (p == P_SOE ? BP_SOE : p == P_SWE ? BP_SWE : p == P_READY ? BP_READY : p == P_DACK ? BP_DACK : BP_SYNC);
}
extern uint32_t blocks_in; extern bool pi_waits; void pi_begins(void); void pi_waiting(void);   // how long the card takes to offer the next block
extern bool pi_watch; void pi_step_watched(void);      // step to the next byte, and time how soon it is there
static __force_inline void gpio_set(int p) { if (p == P_SOE && pi_watch) pi_step_watched(); else { sio_hw->gpio_set = pi_pin(p); if (p == P_DACK) blocks_in++; } }
static __force_inline void gpio_clr(int p) {
    if (p == P_SOE && pi_waits) pi_begins();
    sio_hw->gpio_clr = pi_pin(p);
    if (p == P_DACK) pi_waiting();
}
static __force_inline uint32_t gpio_lev(void) {
    if (pi_read_loops) busy_wait_at_least_cycles(pi_read_loops * 3);
    uint32_t v = sio_hw->gpio_in;
    if (++pi_reads - pi_flip_at < 2) v ^= 4;             // two in a row: one of them is a byte
    return (v & 0xff) << P_D0 | (v >> BP_DREQ & 1) << P_DREQ;
}
static __force_inline void gpio_byte(uint8_t v) { sio_hw->gpio_clr = (uint8_t)~v; sio_hw->gpio_set = v; }
void gpio_bus(bool out);
