// An experiment: Lara carries a torch, in Tomb Raider. Off unless asked for, and only for that game. ../docs/mods has the idea.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "lab.h"
bool torch_game(const char *program);
void torch_new(void);                                    // the game opened the card: a new level, or a menu
void torch_size(int w, int h);                           // the game's own size
// Before a shape is drawn. plain: no colours and no texture, as Lara's shadow is; mixed: drawn with blending. True: torch_now has changed, so draw what is waiting first.
bool torch_shape(const vert_t *v, int n, bool plain, bool mixed);
bool torch_picture(int w, int h);                        // the game wrote a picture of this size into the frame itself
void torch_frame(void);                                  // the frame is finished
bool torch_lit(void);                                    // is there any torch light? If not, the game's own shaders will do
typedef struct { float v[3][4]; uint32_t age; } torch_t; // for u_torch, below. age changes with it
extern torch_t torch_now;
// Added to the game's own shaders. u_torch[0]: from a pixel to the way it looks (scale, x, y), and how much of the game's own light is left. [1]: where the torch is, and
// how bright. [2]: which way it points. All seen from the camera, in the game's units: 1,024 is a tile.
// 1/w is the same linear function of x and y all over a flat surface, so how fast it changes gives the way the surface faces, exactly.
#define TORCH_HEAD "uniform highp vec4 u_torch[3];\n"
#define TORCH_LIGHT \
    " vec2 te = gl_FragCoord.xy * u_torch[0].x + u_torch[0].yz; vec3 tp = vec3(te, 1.0) / v_tex.z, tl = u_torch[1].xyz - tp; float tr = length(tl); tl /= tr;\n" \
    "#ifdef DERIV\n vec3 tn; tn.xy = vec2(dFdx(v_tex.z), dFdy(v_tex.z)) / u_torch[0].x; tn.z = v_tex.z - dot(tn.xy, te); tn = -normalize(tn); float ta = max(dot(tn, tl), 0.0);\n#else\n float ta = 1.0;\n#endif\n" \
    " float tc0 = -dot(tl, u_torch[2].xyz), th = smoothstep(0.78, 0.97, tc0); th = (th * th + 0.28 * smoothstep(0.0, 0.9, tc0)) * u_torch[1].w * (0.25 + 0.75 * ta) / (1.0 + tr * tr * 1.6e-7);\n"
// Bumps: the texture's brightness is its height. One more look at it, a texel towards the torch: where it is lower there, the surface faces the light. The flatter the light falls, the more it shows.
#define TORCH_BUMP \
    "#ifdef DERIV\n { vec2 uv = v_tex.xy / v_tex.z, ux = dFdx(uv) / u_texel.xy, uy = dFdy(uv) / u_texel.xy; vec3 along = tl - tn * dot(tn, tl); vec2 on = along.xy - te * along.z, to = ux * on.x + uy * on.y;\n" \
    "  to *= u_texel.xy / max(length(to), 1e-6); const vec3 Y = vec3(0.3, 0.59, 0.11);\n" \
    "  th *= clamp(1.0 + (dot(texel.rgb, Y) - dot(texture2D(u_tex, uv + to, u_bias).rgb, Y)) * length(along) * clamp(1.6 - 0.8 * max(length(ux), length(uy)), 0.0, 1.0) * %s, 0.2, 2.2); }\n#endif\n"
#define TORCH_ADD " c.rgb = c.rgb * u_torch[0].w + %s * vec3(1.0, 0.94, 0.8) * th;\n"
