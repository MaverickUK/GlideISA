// The Pi's processor at a raised speed while a game runs, for GS_SPEED. It always starts at the normal one, and goes back by itself.
#pragma once
#include <stdbool.h>
#include <stdint.h>
void speed_init(bool any_start);         // once, at the start: normal speed. any_start: also after a restart that was not a power-on
void speed_command(int what);            // give this to render_speed: -1 = the card was opened, 1 = raised
void speed_tick(uint32_t pictures);      // call this often, with how many pictures the game has shown
void speed_end(void);                    // back to normal, before the program ends
const char *speed_note(void);            // for the statistics: "FAST", or why not. "" when nobody asked
// For the tests
extern const char *speed_files, *speed_mark, *speed_heat;
extern double (*speed_time)(void);
extern bool (*speed_ask)(const char *what, uint32_t *answer);     // a question to the Pi's firmware
extern uint32_t (*speed_sum)(void);                               // work with a known result. NULL: none
uint32_t speed_work(void);               // the real one, in speed_work.c: three cores and the GPU. Needs GL
