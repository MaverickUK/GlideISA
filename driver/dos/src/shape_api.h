/* Shapes the Pi remembers: what our OpenGL layer (driver/opengl) asks of our Glide driver, besides Glide. See GS_SHAPE in glide_stream.h.
 * grHints(HINT_SHAPES, address of a shape_api_t) fills it in if the player asked for this. It stays empty with any other Glide. */
#ifndef SHAPE_API_H
#define SHAPE_API_H
#include "glide_stream.h"
#define HINT_SHAPES 0x33534148u
/* grHints(HINT_NOTE, address of a text): a line for GLIDEISA.LOG, for what the player should know. */
#define HINT_NOTE   0x49534E54u
#ifdef __WATCOMC__
#define SHAPE_CALL __stdcall
#else
#define SHAPE_CALL
#endif
typedef struct { float x, y, z, s, t, s1, t1, light; } shape_corner_t;  /* as the game gives them. light: 1 = full. s1, t1: for a second texture */
typedef struct {
    void (SHAPE_CALL *keep)(u32 nr, const u32 *corners, int n);         /* nr with GS_SHAPE_FAN, and two dwords a corner */
    void (SHAPE_CALL *model)(const float *values);                      /* GS_M_VALUES of them, for the shapes from here on */
    int  (SHAPE_CALL *draw)(u32 nr, const shape_corner_t *c, int n);    /* c: how light. NULL = as last time. 0 = not with these settings: draw it another way */
    void (SHAPE_CALL *lights)(u32 table, const float *values);          /* GS_NORMALS of them: how light each normal is */
    int  (SHAPE_CALL *lit)(u32 first, int count, int table, u32 light); /* "count" shapes that follow each other. light: a float's bits, by which the table is multiplied.
                                                                           table -1: as light as last time. 0 = as above */
} shape_api_t;
/* The same for walls, GS_WALL. grHints(HINT_WALLS, address of a wall_api_t). */
#define HINT_WALLS  0x324C4157u
typedef struct {
    void (SHAPE_CALL *keep)(u32 nr, const float *corners, int floats);  /* nr with GS_WALL_TWO */
    void (SHAPE_CALL *model)(const float *values);                      /* as above, and the same one */
    int  (SHAPE_CALL *draw)(u32 nr, int two, int n);                    /* 0 = not with these settings: draw it another way */
    int  (SHAPE_CALL *flow)(u32 nr, const u32 *st, int n);              /* with one texture, and a new s, t for each corner. 0 = as above */
    int  (SHAPE_CALL *wave)(u32 nr, u32 kind, const u32 *how, int n);   /* with two and GS_WALLS_WAVE, or one and GS_WALLS_WATER or _SKY. how: the floats that go with it. 0 = as above */
} wall_api_t;
/* A piece of a texture, for what changed in it: n dwords from "first" of the level at "level". The rest as for grTexDownloadMipMapLevel. Always there, whatever the player
 * asked for. grHints(HINT_TEXELS, address of a tex_api_t). */
#define HINT_TEXELS 0x4C584554u
typedef struct {
    void (SHAPE_CALL *part)(int tmu, u32 start, int lod, int large, int aspect, int format, const u32 *level, u32 first, u32 n);
    void (SHAPE_CALL *set)(int tmu, const u32 *three);                  /* what get gave: as grTexSource, FilterMode, ClampMode and MipMapMode together */
    void (SHAPE_CALL *get)(int tmu, u32 *three);                        /* after those four */
} tex_api_t;
void SHAPE_CALL tex_part(int tmu, u32 start, int lod, int large, int aspect, int format, const u32 *level, u32 first, u32 n);
void SHAPE_CALL tex_set(int tmu, const u32 *three);
void SHAPE_CALL tex_get(int tmu, u32 *three);
/* Corners that are ready to send, in whole numbers: what our OpenGL layer has anyway, and what a GrVertex would have to be turned back into. grHints(HINT_MESH, address
 * of a mesh_api_t). All of them in view. x, y: sixteenths of a pixel. w: GS_STEP of 1/w. s, t: sixteenths of a texel, at most 32,700 either way. c: ARGB. tag: 0 at first. */
#define HINT_MESH 0x4853454Du
typedef struct { int x, y; u32 w; int s, t; u32 c; int s1, t1; u32 tag; } mesh_corner_t;
typedef struct {
    int  (SHAPE_CALL *start)(void);                                     /* before the first, and after any other Glide call. 0 = not with these settings: use Glide */
    void (SHAPE_CALL *tri)(mesh_corner_t *a, mesh_corner_t *b, mesh_corner_t *c);
    void (SHAPE_CALL *strip)(mesh_corner_t *c, int n);
    void (SHAPE_CALL *fan)(mesh_corner_t *c, int n, int flat);          /* flat: a convex polygon, which faces one way as a whole. 1 = a wall, 2 = a piece of a model */
} mesh_api_t;
/* And for particles, GS_SPARKS. grHints(HINT_SPARKS, address of a spark_api_t). */
#define HINT_SPARKS 0x4B505347u
typedef struct {
    int  (SHAPE_CALL *draw)(const u32 *list, int dwords, int flags);    /* the payload of GS_SPARKS. 0 = as above */
} spark_api_t;
#endif
