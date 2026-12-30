// The start-up animation: the Glide ISA logo, solid, spinning over a circuit board. For GS_INTRO.
#pragma once
#include <stdbool.h>
void intro_command(int what);   // give this to render_intro
bool intro_on(void);            // is it playing?
void intro_tick(void);          // call this often: draws the next frame when it is time
// The logo standing still, with lines of text above it (up to 52 letters each; the first one is larger, and goes last): for the time before the first game. Draws it once.
void intro_wait(const char *const *lines, int n);
unsigned intro_shown(void);     // frames so far
extern double (*intro_time)(void);   // the clock, in seconds. Another one is for tests, and for saving every frame
