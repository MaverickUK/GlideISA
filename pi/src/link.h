// The card's 8-bit link: 512-byte blocks, each checked, queued for the render thread.
#pragma once
#include <stdbool.h>
#include <stdint.h>
typedef struct { uint64_t blocks, words, answered; uint32_t resets, resent, errors; } link_stats_t;
extern link_stats_t lstats;
extern int link_extra_reads;                     // slows each byte down if the wiring needs it
extern int link_smi;                             // 0 = with the Pi's SMI hardware, after smi_open(). -1 = without
void link_run(volatile bool *stop);              // reader thread: returns when *stop is set
// Render thread: the next block, or NULL. n = data dwords; reset = first block of a new session.
const uint32_t *link_peek(uint32_t *n, bool *reset);
void link_pop(void);
double link_speed(void);                         // MB/s the pins can be read at; needs no card
// Render thread: sends n dwords to the PC, in the background. Dropped if the PC has started a new session since.
#ifndef LINK_ANSWER_MAX
#define LINK_ANSWER_MAX (1024 * 768 / 2)
#endif
void link_answer(const uint32_t *p, uint32_t n);
void link_sync(void);                            // tell the card a swap is done
