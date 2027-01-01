// Decodes the command stream and draws it with OpenGL ES 2.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define RENDER_KINDS 3
typedef struct {
    uint32_t swaps, tris, culled, draws, unknown, bad, tex_uploads, shaders;
    uint64_t dwords, kind[RENDER_KINDS];      // all, and of those: triangles, textures, and pictures without 3D
} render_stats_t;
extern render_stats_t rstats;
// Shows the output. counted = a real swap, which the PC is told about.
typedef void (*present_fn)(int vsyncs, bool counted);
// A GL context must be current. out_fbo is where finished frames go (0 = the screen).
bool render_init(int out_w, int out_h, unsigned out_fbo, present_fn present);
void render_reset(void);                                       // new session: drop a half-received command
void render_feed(const uint32_t *words, size_t n);
uint32_t render_missing(void);                                // dwords still to come of a command that has begun
extern uint32_t render_default_look;                          // GS_LOOK bits for games that send none
uint32_t render_look(void);                                  // the settings in use
// Other settings from the next frame on. forced: the game's own no longer count. lab_too: lab was changed as well.
void render_change(uint32_t look, bool forced, bool lab_too);
const char *render_name(void);                                  // the program that opened the card, as GS_NAME has it, or ""
void render_light(uint8_t to[256]);                       // the game's brightness: what each value of a colour becomes on the monitor
extern int render_sheet;                                       // small textures together on one sheet, so that many triangles go in one drawing call: 0 = never, 1 = where it helps, 2 = always
typedef void (*answer_fn)(const uint32_t *p, uint32_t dwords); // where the answer to GS_READ goes. NULL: nowhere
extern answer_fn render_answer;
// The start-up animation: called with GS_INTRO's value, with 0 just before any picture is shown, and with -1 when a game opens the card.
typedef void (*intro_fn)(int what);
extern intro_fn render_intro;
extern intro_fn render_speed;                                  // the same for GS_SPEED: -1 = the card was opened, else its dword
void render_put(unsigned tex, int w, int h);                   // shows a picture that is not the game's, and puts the renderer's things back
unsigned render_age(void);                                     // another number if the GL context, and all in it, was made again
void render_out(int w, int h);                                 // the display has another size now
bool render_wants(int *w, int *h);                             // give it the size the display started with. True: the game, or GS_LOOK_SIZE, needs this larger one
unsigned render_out_fbo(void);                                 // changes if a setting needed another GL context
void render_pause(void);                                       // the stream has gone quiet: show what was drawn to the front buffer
bool render_read_front(uint8_t *rgba, int *w, int *h);         // last finished frame, top row first: up to READ_MOST pixels
#define READ_MOST (1024 * 1024)
