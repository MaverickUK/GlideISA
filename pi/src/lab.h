// Experiments: things a 1990s card never did. All off unless asked for with glide_pi --lab. Not part of the command stream yet.
#pragma once
#include <stdbool.h>
#include <stdint.h>
typedef struct {
    int enlarge;                   // 0, 2 or 4: the game's textures, enlarged by the Pi
    bool now;                      // enlarge while the picture waits, not in the background: for tests and recordings, so that every run is the same
    const char *pack, *dump;       // folders: better textures to use instead, and where to save the game's own
    int bump, ao, detail;          // 0 to 3
    int night;                     // 1 = GTA at night: see night.h
    int torch;                     // 1 = a torch for Lara in Tomb Raider, 2 = with shadows: see torch.h
    int between;                   // 1 = show a made-up frame before each real one. 2 = make frame n-1 out of n-2 and n, to compare with the real one
    int show;                      // the figures on the monitor, SHOW_ bits. SHOW_AS_SET: what the game's STATS setting says
    int badge;                     // "Glide ISA ON / OFF": 1 = at the bottom left, 2 = at the top right
} lab_t;
enum { SHOW_FPS = 1, SHOW_BUS = 2, SHOW_TRIS = 4, SHOW_CPU = 8, SHOW_GPU = 16, SHOW_TEMP = 32, SHOW_ON = 64, SHOW_ALL = 127, SHOW_AS_SET = 128 };
extern lab_t lab;
extern void (*lab_middle)(uint32_t swap);            // between == 2: a made-up frame is ready in lab_middle_fbo
extern unsigned lab_middle_fbo;

typedef struct { float x, y, z; uint8_t c[4]; float s, t, oow, s1, t1, fogw; } vert_t;     // oow is for the textures, fogw for fog and depth
// One batch of triangles as it was drawn. flat: not part of the 3D scene (no depth test).
typedef struct { uint32_t reg[21]; int first, n; unsigned mode; bool flat; int kind; } batch_t;
typedef struct { batch_t *b; int nb, mb; vert_t *v; int nv, mv; uint32_t clear; } frame_t;
typedef struct { int tris, matched, moving, used; float error; bool good; } between_t;
// Puts into out (room for b->nv) the corners of frame b as they would have been half-way back to frame a, and into out_a (a->nv)
// those of the last frame's world moved half-way on.
between_t between_make(const frame_t *a, const frame_t *b, vert_t *out, vert_t *out_a);

// Enlarges w x h pixels s times, along the edges in the picture. out has room for w*s x h*s.
void enlarge(const uint32_t *in, int w, int h, int s, bool wrap_s, bool wrap_t, uint32_t *out);
// The same in the background. Gives a copy of the finished picture (free() it), or NULL: then it is being made, and enlarge_tick() will give its id.
uint32_t *enlarge_later(uint64_t id, const uint32_t *in, int w, int h, int s);
uint64_t enlarge_tick(void);                                 // once a frame: one that has just been finished, or 0
uint64_t picture_id(const uint32_t *px, int w, int h);
bool pam_save(const char *path, const uint32_t *px, int w, int h);
uint32_t *pam_load(const char *path, int *w, int *h);         // free() it
