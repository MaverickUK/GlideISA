#pragma once
#include <stdbool.h>
// Each opens a GL ES 2 context and gives the output size.
bool kms_open(int want_w, int want_h, int *w, int *h);   // HDMI, no desktop; 0,0 = choose
void kms_present(int vsyncs);   // the frame stays up for at least this many
void kms_close(void);
bool offscreen_open(int w, int h, unsigned *fbo);        // tests and benchmarks
