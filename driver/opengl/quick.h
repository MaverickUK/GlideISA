/* Shortcuts for a program that is built with minigl.c, as our DOS Quake is (games/quake): a whole monster, wall or particle in one call, where OpenGL wants two or
 * three calls for each corner. They only work with SHAPES=ON. Each gives back 0 if it has drawn nothing, and then it has to be drawn with OpenGL. */
#ifndef QUICK_H
#define QUICK_H
/* A model in one pose. order: as GLQuake makes it: how many corners (less than 0: a fan, more: a strip), s and t of each, and so on up to a 0. verts: x, y, z and the number
 * of a normal, a byte each, for all n corners. dots: how light each normal is, and light is multiplied by that: a table of 162 that
 * stays as it is. At most 16 tables are remembered at a time. */
int mgl_pose(const int *order, const unsigned char *verts, int n, const float *dots, float light);
/* A flat polygon with two textures, which always looks the same. v: x, y, z, s, t and the second s, t of each corner. known: kept with the polygon. Starts as 0. */
int mgl_wall(const float *v, int n, unsigned *known);
/* The same as it wobbles when the player is under water, as GLQuake does it: time is its realtime. */
int mgl_wave(const float *v, int n, unsigned *known, double time);
/* A polygon of Quake's water, lava or slime, and one of its sky, as GLQuake does them, both with one texture. v: 7 floats a corner as above, but s and t as in the map, in
 * texels of a 64 x 64 texture. The sky does not use them: it has where the player is, and how far the clouds are, GLQuake's speedscale. */
int mgl_water(const float *v, int n, unsigned *known, double time);
int mgl_sky(const float *v, int n, unsigned *known, const float *player, float clouds);
/* Particles, between glBegin(GL_TRIANGLES) and glEnd. Once for all of them: up and right, the sides of a triangle of size 1, and then each of them. */
void mgl_sparks(const float *up, const float *right);
int mgl_spark(const float *at, float size, const unsigned char *rgb);
#endif
