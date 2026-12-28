#pragma once
#include "gs_writer.h"
void demo_setup(gs_t *g);                    // HELLO, textures, fog
void demo_frame(gs_t *g, int frame);         // one 640x480 frame, ending in a swap
void bench_frame(gs_t *g, int kind, int amount, int frame);
enum { BENCH_TRIS, BENCH_FILL, BENCH_UPLOAD };
