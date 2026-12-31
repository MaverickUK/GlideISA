// An experiment: night in GTA, with headlights, lit windows and shining signs. Off unless asked for, and only for GTA. ../docs/mods has the idea.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "lab.h"
bool night_game(const char *program);
void night_lost(void);                                   // a new GL context
// Before a shape is drawn: what is it? tex: its texture of 16-bit pixels (1555), size x size (64 or 128), or NULL. stamp: changes when the texture may have.
// Gives the value for the shader's u_night: 0 = street or roof, 1 = a wall with windows, 2 = a sign, less than 0 = a car, minus its distance. NIGHT_FLAT = other things that lie flat on the screen.
#define NIGHT_FLAT 9.0f
float night_shape(const vert_t *v, int n, const uint16_t *tex, int size, uint32_t stamp, uint32_t addr);
// The whole picture (w x h pixels, big of them for each of the game's) is in tex, its alpha as the shader below leaves it. Draws it as night into fbo.
void night_frame(unsigned tex, unsigned fbo, int w, int h, float big);
// Added to the game's own shaders. Alpha: the distance from the camera in steps of 3.2, times two, plus one for what shines by itself. 255 = text.
#define NIGHT_GLSL \
    " { float nw = u_night < 0.0 ? -u_night : 1.0 / v_tex.z, nf = u_night > 1.5 ? 1.0 : 0.0;\n" \
    "  if (u_night > 0.5 && u_night < 1.5 && c.b > c.r * 1.3 && c.b > c.g * 1.12 && c.b > 0.22) { c.rgb = vec3(1.0, 0.8, 0.5) * (0.55 + 0.6 * c.b); nf = 1.0; }\n" \
    "  c.a = (floor(clamp(nw / 3.2, 0.0, 126.0)) * 2.0 + nf) / 255.0; }\n"
void post_strip(const vert_t *v, int n);                 // in render.c: a triangle strip
