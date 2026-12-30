// Finishes a frame the way the player asked: smoothing, effects, a Voodoo's 16-bit colours, figures on the screen.
#pragma once
#include <stdbool.h>
#include <stdint.h>
void post_lost(void);                                    // the GL context is a new one: forget everything
bool post_wanted(uint32_t look);                         // is there anything to do?
// src: the picture as drawn, sw x sh, or four of them side by side for the T-buffer. w x h: the finished size. Gives a texture of it.
unsigned post_frame(uint32_t look, unsigned src, int w, int h, bool four);
void post_forget(void);                                  // no trail from pictures before this one
unsigned post_fbo(void);                                 // to read the finished picture from
// Counts a frame and gives the figures as a texture. Its size in pixels goes to w, h.
extern const char *post_note;                               // a word for the end of the statistics
#define POST_STATS_W 150                                    // the whole texture; w and h are the part to show
#define POST_STATS_H 203
int post_effects(uint32_t look, char out[][25]);             // the lines that say what is switched on
unsigned post_stats(int level, uint32_t look, uint32_t tris, uint64_t dwords, int *w, int *h);
// Writes in the figures' letters, 5 x 7 dots of size x size pixels, 6 apart. The caller makes room.
void post_text(uint32_t *px, int stride, int x, int y, int size, uint32_t colour, const char *s);
unsigned post_program(const char *vs, const char *fs);   // in render.c
void post_quad(int attr_pos, int attr_tex);              // draws the whole target
