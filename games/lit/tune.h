// What the web page can change while a mock-up plays. GPL-2.0-or-later, as the rest of this folder.
#pragma once
enum { T_LIT, T_BRIGHT, T_ROOM, T_COLOUR, T_KINDS, T_SHADOWS, T_MOST, T_BUMP, T_SHINE, T_BLOOM, T_SIZE, T_SMOOTH, T_STYLE, T_FLOORS, T_SPEED, T_REPEAT, T_COUNT };
enum { K_LAMP, K_POOL, K_TORCH, K_FIRE, K_GUN, K_ITEM };       // kinds of light, as bits of T_KINDS
typedef struct { const char *title, *before, *kinds; int demos, floors; } tune_game_t;      // its name, what its own lighting is called, the kinds of light, how many demos, and whether its floors are plain
extern const tune_game_t tune_game;
extern volatile int tune[T_COUNT];
extern volatile int tune_jump;                          // 1 to 4: play this demo now. The game sets it back to 0
int tune_start(int port, const char *saved);            // the page, and the file that keeps the settings
int tune_wants_picture(void);
void tune_picture(const unsigned char *rgba, int w, int h);    // bottom row first, as OpenGL reads it
void tune_now(double fps, const char *playing);
