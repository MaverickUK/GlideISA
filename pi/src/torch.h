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
bool torch_flash(void);                                  // is a gun's flash lighting things too?
bool torch_lit(void);                                    // is there any torch light? If not, the game's own shaders will do
int torch_kind(void);                                    // what the last shape was; torch_use() goes back to one, for shapes that were kept to be drawn later
void torch_use(int kind);
bool torch_casts(int kind, bool shot);                   // may it cast a shadow? In the torch's light not Lara: it is right behind her
typedef struct { float v[6][4]; uint32_t age; } torch_t; // for u_torch, below. age changes with it
extern torch_t torch_now;
// Added to the game's own shaders. u_torch[0]: from a pixel to the way it looks (scale, x, y), and how much of the game's own light is left. [1]: where the torch is, and
// how bright. [2]: which way it points, and how fast it fades with the distance. [3] and [4]: right and up from there, for the shadows; [3].w: is this lit by a shot with shadows? [5]: where a gun flashes, and how bright. All seen from the camera, in the game's units: 1,024 is a tile.
// 1/w is the same linear function of x and y all over a flat surface, so how fast it changes gives the way the surface faces, exactly.
#define TORCH_HEAD "uniform highp vec4 u_torch[6];\n"
#define TORCH_LIGHT \
    " vec2 te = gl_FragCoord.xy * u_torch[0].x + u_torch[0].yz; vec3 tp = vec3(te, 1.0) / v_tex.z, tl = u_torch[1].xyz - tp; float tr = length(tl); tl /= tr;\n" \
    "#ifdef DERIV\n vec3 tn; tn.xy = vec2(dFdx(v_tex.z), dFdy(v_tex.z)) / u_torch[0].x; tn.z = v_tex.z - dot(tn.xy, te); tn = -normalize(tn); float ta = max(dot(tn, tl), 0.0);\n#else\n float ta = 1.0;\n#endif\n" \
    " float tc0 = -dot(tl, u_torch[2].xyz), th = smoothstep(0.78, 0.97, tc0); th = (th * th + 0.28 * smoothstep(0.0, 0.9, tc0)) * u_torch[1].w * (0.25 + 0.75 * ta) / (1.0 + tr * tr * u_torch[2].w);\n"
// Shadows: u_shade holds how far away things are, seen from the torch: 1 - TORCH_NEAR / distance. Four looks, mixed, for a softer edge. Nothing nearer than TORCH_NEAR
// casts one: that is Lara, and what she stands against. The place that is looked up lies a little in front of the surface, so that a wall does not shade itself.
#define TORCH_NEAR 240.0f
#define TORCH_WIDE 1.7f                                  // the map reaches this far to each side, at distance 1
#define TORCH_MAP 512
#define TORCH_STR2(x) #x
#define TORCH_STR(x) TORCH_STR2(x)
#define TORCH_SHADE_HEAD "uniform highp sampler2D u_shade;\n"
#define TORCH_SHADE \
    "#ifdef DERIV\n { vec3 q = tn * (8.0 + tr * 0.012) - tl * tr; float z = dot(q, u_torch[2].xyz); vec2 p = vec2(dot(q, u_torch[3].xyz), dot(q, u_torch[4].xyz)) / z * 0.5 + 0.5;\n" \
    "  if (z > 240.0 && p.x > 0.0 && p.y > 0.0 && p.x < 1.0 && p.y < 1.0) { vec2 f = fract(p * 512.0 - 0.5); const vec2 h = vec2(-0.5, 0.5) / 512.0;\n" \
    "   vec4 d = vec4(texture2D(u_shade, p + h.xx).r, texture2D(u_shade, p + h.yx).r, texture2D(u_shade, p + h.xy).r, texture2D(u_shade, p + h.yy).r);\n" \
    "   d = step((z * 0.99 - 10.0) * (1.0 - d), vec4(240.0)); d.xy = mix(d.xz, d.yw, f.x); th *= mix(d.x, d.y, f.y); } }\n#endif\n"
// Bumps: the texture's brightness is its height. One more look at it, a texel towards the torch: where it is lower there, the surface faces the light. The flatter the light falls, the more it shows.
#define TORCH_BUMP \
    "#ifdef DERIV\n { vec2 uv = v_tex.xy / v_tex.z, ux = dFdx(uv) / u_texel.xy, uy = dFdy(uv) / u_texel.xy; vec3 along = tl - tn * dot(tn, tl); vec2 on = along.xy - te * along.z, to = ux * on.x + uy * on.y;\n" \
    "  to *= u_texel.xy / max(length(to), 1e-6); const vec3 Y = vec3(0.3, 0.59, 0.11);\n" \
    "  th *= clamp(1.0 + (dot(texel.rgb, Y) - dot(texture2D(u_tex, uv + to, u_bias).rgb, Y)) * length(along) * clamp(1.6 - 0.8 * max(length(ux), length(uy)), 0.0, 1.0) * %s, 0.2, 2.2); }\n#endif\n"
// A shot: light from the gun in every direction, for a few frames, and no bumps. Its shadows need a look in every direction too: u_shot holds six pictures, 3 x 2, each a quarter turn
// wide. The first row looks along u_torch[2], right and up, the second the other way. Lara casts one here. Nothing nearer than TORCH_NEAR_GUN does: that is the gun and her hands.
// A little light is left in the shadows, as from the walls around.
#define TORCH_NEAR_GUN 170.0f
#define TORCH_MAP_GUN 256
#define TORCH_FLASH \
    " { vec3 fl = u_torch[5].xyz - tp; float fr = length(fl), fa = 1.0;\n#ifdef DERIV\n fa = 0.3 + 0.7 * max(dot(tn, fl) / fr, 0.0);\n#endif\n"
#define TORCH_SHOT_HEAD "uniform highp sampler2D u_shot;\n"
#define TORCH_SHOT \
    "#ifdef DERIV\n if (u_torch[3].w > 0.0) { vec3 q = tn * (8.0 + fr * 0.015) - fl, d = vec3(dot(q, u_torch[3].xyz) * 1.7, dot(q, u_torch[4].xyz) * 1.7, dot(q, u_torch[2].xyz)), b = abs(d), s = vec3(d.xy, d.z); float n = 0.0;\n" \
    "  if (b.x > b.z && b.x >= b.y) { s = d.zyx; n = 1.0; } else if (b.y > b.z) { s = d.xzy; n = 2.0; }\n" \
    "  float z = abs(s.z); vec2 p = clamp((s.xy / z * 0.5 + 0.5) * 256.0, 1.0, 255.0), f = fract(p - 0.5); p += vec2(n, s.z > 0.0 ? 0.0 : 1.0) * 256.0;\n" \
    "  const vec2 h = vec2(-0.5, 0.5), k = 1.0 / vec2(768.0, 512.0); vec4 e = vec4(texture2D(u_shot, (p + h.xx) * k).r, texture2D(u_shot, (p + h.yx) * k).r, texture2D(u_shot, (p + h.xy) * k).r, texture2D(u_shot, (p + h.yy) * k).r);\n" \
    "  if (z > 170.0) { e = step((z * 0.985 - 10.0) * (1.0 - e), vec4(170.0)); e.xy = mix(e.xz, e.yw, f.x); fa *= 0.12 + 0.88 * mix(e.x, e.y, f.y); } }\n#endif\n"
#define TORCH_FLASH_ADD "  c.rgb += %s * vec3(1.0, 0.74, 0.42) * (u_torch[5].w * fa / (1.0 + fr * fr * 1e-6)); }\n"
#define TORCH_ADD " c.rgb = c.rgb * u_torch[0].w + %s * vec3(1.0, 0.94, 0.8) * th;\n"
