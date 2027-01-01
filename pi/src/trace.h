// For finding out afterwards what a game did: a figure or two about each of the last frames, and recordings of everything the PC sends.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
// The render thread calls these three.
void trace_wait(bool waiting);                                  // there is nothing to draw, or there is again
void trace_feed(const uint32_t *w, size_t n, bool reset);       // before render_feed(), and before render_reset() if reset
void trace_frame(uint32_t resent);                              // after each finished frame. resent: blocks sent again so far
// The rest may be called from any thread.
bool trace_open(const char *folder);                            // where recordings go. False: nothing can be written there
char *trace_log(uint32_t after, size_t *n);                     // the frames after this number, as CSV. To be freed
bool trace_record(bool on);                                     // from the next game's start until off. False: not possible
typedef enum { TRACE_NONE, TRACE_OFF, TRACE_ARMED, TRACE_ON } trace_state_t;
trace_state_t trace_state(uint64_t *bytes, char *why, size_t room);      // why: what ended the last recording, if it was not the user
char *trace_list(size_t *n);                                    // the recordings, as JSON. To be freed
int trace_read(const char *name, uint64_t *bytes);              // a recording, opened, or -1. Only names from the list
bool trace_forget(const char *name);
void trace_close(void);                                         // finishes a recording
extern uint64_t trace_most, trace_spare; extern size_t trace_room;      // limits, for the test
