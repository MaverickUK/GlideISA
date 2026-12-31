#pragma once
#include <stdbool.h>
// Each opens a GL ES 2 context and gives the output size.
bool kms_open(int want_w, int want_h, int *w, int *h);   // HDMI, no desktop; 0,0 = choose
bool kms_size(int want_w, int want_h, int *w, int *h);   // another size: the largest the display offers that is no larger. False: nothing changed
void kms_present(int vsyncs);   // the frame stays up for at least this many
void kms_close(void);
bool offscreen_open(int w, int h, unsigned *fbo);        // tests and benchmarks
// Can this context draw with 4 samples a pixel? If not, tries for one that can. The old one, and all in it, is then gone.
// 0 = no, and nothing has changed. 1 = GL_EXT_multisampled_render_to_texture. 2 = renderbuffers and glBlitFramebuffer.
int output_samples(bool *new_context, unsigned *fbo);
bool output_desktop(void);                               // is this context OpenGL 2.1, not OpenGL ES?
bool output_go_desktop(unsigned *fbo);                   // makes it one, if it can. The old one, and all in it, is then gone
bool output_can_sample(int way);                         // tests: is way 1 or 2 there? Changes nothing
void *output_proc(const char *name);                     // a GL function by name
extern int output_force_samples;                         // tests: 1 or 2 = that way only, -1 = neither
