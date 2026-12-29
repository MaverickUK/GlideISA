// Raspberry Pi Zero 2 W GPIO registers, through /dev/gpiomem. Pins are rev A's.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#define P_SOE   6    // out, active low: "I have sampled this byte" on its rising edge
#define P_SWE   7    // out, active low: "I have something to send", then "this byte is ready"
#define P_D0    8    // in, 8 bits. Out only while the card has given the lines to us
#define P_READY 17   // out
#define P_DREQ  24   // in
#define P_DACK  25   // out
#define P_SYNC  27   // out
bool gpio_open(void);                 // sets every pin up, READY low
void gpio_close(void);                // READY low, pins back to inputs
#ifdef LINK_TEST                      // tests/test_link.c supplies a model of the card
void gpio_set(int pin); void gpio_clr(int pin); uint32_t gpio_lev(void); void gpio_byte(uint8_t v); void gpio_bus(bool out);
#elif defined LINK_BENCH              // firmware/bench: this code on the second core of a Pico 2
#include "pi_pins.h"
#else
extern volatile uint32_t *gpio_regs;
static inline void gpio_set(int pin) { gpio_regs[0x1c / 4] = 1u << pin; }
static inline void gpio_clr(int pin) { gpio_regs[0x28 / 4] = 1u << pin; }
static inline uint32_t gpio_lev(void) { return gpio_regs[0x34 / 4]; }
static inline void gpio_byte(uint8_t v) { gpio_regs[0x28 / 4] = (uint32_t)(uint8_t)~v << P_D0; gpio_regs[0x1c / 4] = (uint32_t)v << P_D0; }
void gpio_bus(bool out);              // the eight data lines
#endif
