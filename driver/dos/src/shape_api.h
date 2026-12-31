/* Shapes the Pi remembers: what our OpenGL layer (driver/opengl) asks of our Glide driver, besides Glide. See GS_SHAPE in glide_stream.h.
 * grHints(HINT_SHAPES, address of a shape_api_t) fills it in if the player asked for this. It stays empty with any other Glide. */
#ifndef SHAPE_API_H
#define SHAPE_API_H
#include "glide_stream.h"
#define HINT_SHAPES 0x49534148u
/* grHints(HINT_NOTE, address of a text): a line for GLIDEISA.LOG, for what the player should know. */
#define HINT_NOTE   0x49534E54u
#ifdef __WATCOMC__
#define SHAPE_CALL __stdcall
#else
#define SHAPE_CALL
#endif
typedef struct { float x, y, z, s, t, light; } shape_corner_t;          /* as the game gives them. light: 1 = full */
typedef struct {
    void (SHAPE_CALL *keep)(u32 nr, const u32 *corners, int n);         /* nr with GS_SHAPE_FAN, and two dwords a corner */
    void (SHAPE_CALL *model)(const float *values);                      /* GS_M_VALUES of them, for the shapes from here on */
    int  (SHAPE_CALL *draw)(u32 nr, const shape_corner_t *c, int n);    /* c: how light. NULL = as last time. 0 = not with these settings: draw it another way */
} shape_api_t;
#endif
