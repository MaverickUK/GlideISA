/* Glide command stream, version 1. Shared by the PC driver, the tools and the Pi renderer.
 * C89 and no dependencies, so Open Watcom and Visual C++ can use it too.
 *
 * The stream is a sequence of little-endian dwords and does not depend on the bus.
 * Each command is a header, then LEN dwords of payload:
 *     bits 31-24 opcode   23-16 flags   15-0 LEN
 * A zero dword between commands is a no-op. Unknown opcodes are skipped using LEN.
 * Enum values (combine functions, blend factors, formats ...) are Glide 2.x's own. */
#ifndef GLIDE_STREAM_H
#define GLIDE_STREAM_H

#define GS_VERSION 1u
#define GS_MAGIC   0x46583344u                  /* "D3XF" */
#define GS_HDR(op, flags, len) (((unsigned long)(op) << 24) | ((unsigned long)(flags) << 16) | (unsigned long)(len))

/* HELLO: magic, version, width | height << 16. First command after a card reset: clears all state. */
#define GS_HELLO    0x01
/* SWAP: how many vsyncs the finished frame stays up for, 0 to 8. 0 counts as 1. */
#define GS_SWAP     0x02
/* CLEAR: ARGB, depth (0-65535). Obeys the clip window, colour mask and depth mask. */
#define GS_CLEAR    0x03
/* STATE: flags = first register, payload = values for it and the ones after it. */
#define GS_STATE    0x04
/* TRIS: flags = GS_V_* attributes | GS_P_* shape, payload = whole vertices. */
#define GS_TRIS     0x05
/* TEXMEM: byte address (multiple of 4), then the data. Unit 1's memory follows unit 0's. */
#define GS_TEXMEM   0x06
/* PALETTE: 256 dwords, 0x00RRGGBB. Flags: which texture unit (0 or 1). 2 = also keep it: one more dword, before them, says in which
 * of GS_PALETTES places (renderer 0.10 and later). */
#define GS_PALETTE  0x07
#define GS_PAL_KEEP 2
#define GS_PALETTES 128
/* PALAGAIN: the place of a kept palette. Flags: the unit it is for now, which need not be the one it was sent for (renderer 0.10 and later). */
#define GS_PALAGAIN 0x11
/* NCC: the 12 packed_data dwords of a GuNccTable. Flags: which texture unit. */
#define GS_NCC      0x08
/* FOGTABLE: 64 bytes in 16 dwords, entry 0 in the lowest byte. */
#define GS_FOGTABLE 0x09
/* LFB: x | y << 16, w | h << 16, format (GR_LFBWRITEMODE_565/555/1555 = 0/1/2), then
 * rows of w 16-bit pixels, each row padded to a dword. y counts down from the top.
 * Flags: 1 = write to the front buffer, 2 = show the front buffer now,
 * 4 = leave out pixels equal to bits 31-16 of the format dword (renderer 0.2 and later),
 * 32 = through the pixel pipeline: blending, depth test, masks and clip window as for triangles, with the alpha and depth
 *      in the LFB register. 64 = with alpha 255 instead (both renderer 0.8 and later),
 * 16 = the pixels are 16-bit depths, as the game has them, for the depth buffer (renderer 0.7 and later),
 * 8 = also keep the rows: a fourth dword, before them, says where in the keep, in dwords (renderer 0.5 and later). */
#define GS_LFB      0x0A
#define GS_LFB_KEEP 8
#define GS_LFB_DEPTH 16
#define GS_LFB_PIPE 32
#define GS_LFB_OPAQUE 64
/* LFBAGAIN: draws kept rows again. The same four dwords and flags 1, 2, 4, 16, 32 and 64 as LFB, and no pixels.
 * The PC decides what goes where in the keep, and overwrites it as it likes (renderer 0.5 and later). */
#define GS_LFBAGAIN 0x0F
#define GS_KEEP     0x80000ul                   /* dwords: 2 MB */
/* READ: x | y << 16, w | h << 16, y counting down from the top. Flags: 1 = the front buffer, 0 = the back one.
 * The answer goes back to the PC: w * h pixels as 565, lowest half first, with a zero at the end if they are odd
 * (renderer 0.9 and later; the card needs firmware 0.3). */
#define GS_READ     0x10
/* COPY: from x | y << 16, w | h << 16, to x | y << 16, y counting down from the top. Copies between the two pictures inside the Pi.
 * Flags: 1 = from the front buffer to the back one, 0 = from the back one to the front; 2 = show the front buffer now (renderer 0.11 and later). */
#define GS_COPY     0x12
/* LOOK: how the picture is drawn and finished, from the player's settings. One dword, GS_LOOK_* below; more may follow in later
 * versions and are ignored. Sent straight after HELLO, only if it is not 0: 0 is the picture as it always was.
 * It empties both pictures (renderer 0.12 and later; earlier ones skip it). */
#define GS_LOOK     0x13
/* Where each setting sits in the dword: shift, then bits. */
#define GS_LOOK_AA      0, 3   /* 0 = none, 1 = FXAA, 2 = 4x multisampling, 3 = T-buffer: 4 samples in a turned square */
#define GS_LOOK_DOUBLE  3, 1   /* twice the width and height. Not together with the T-buffer, which wins */
#define GS_LOOK_FILTER  4, 2   /* 0 = the game's, 1 = point, 2 = bilinear, 3 = trilinear */
#define GS_LOOK_SHARP   6, 2   /* 0 to 3: textures half a mipmap level sharper for each */
#define GS_LOOK_16BIT   8, 1
#define GS_LOOK_DITHER  9, 1   /* these two only with 16 bit */
#define GS_LOOK_OUT    10, 2   /* output filter: 1 = 4x1 as Voodoo 1 and 2, 2 = 2x2 as Voodoo 3 */
#define GS_LOOK_BLUR   12, 2   /* 0 to 3 */
#define GS_LOOK_DOF    14, 2   /* 0 to 3 */
#define GS_LOOK_BLOOM  16, 2   /* 0 to 3 */
#define GS_LOOK_VIB    18, 2   /* 0 to 3 */
#define GS_LOOK_STATS  20, 2   /* 1 = frame rate, 2 = everything */
#define GS_LOOK_STYLE  22, 3   /* 1 = black and white, 2 = green monitor, 3 = amber monitor, 4 = cel shaded. Renderer 0.40: 5 = VGA, 256 colours, 6 = EGA, 16, 7 = CGA, 4 */
#define GS_LOOK_SIZE   25, 2   /* 1 = drawn 600 lines high, 2 = 768, 3 = twice as wide and high; the monitor follows if it can. Never smaller than the
                                * game's own. Before GS_LOOK_DOUBLE, and like that not with the T-buffer (renderer 0.30 and later) */
#define GS_LOOK_PUT_(v, shift, bits) ((unsigned long)((v) & ((1ul << (bits)) - 1ul)) << (shift))
#define GS_LOOK_GET_(d, shift, bits) ((unsigned)((d) >> (shift)) & ((1u << (bits)) - 1u))
#define GS_LOOK_PUT(v, field) GS_LOOK_PUT_(v, field)
#define GS_LOOK_GET(d, field) GS_LOOK_GET_(d, field)
/* INTRO: play the start-up animation, from the player's settings. One dword: 1 = whenever a game opens the card,
 * 2 = only the first time since the Pi started. Sent straight after HELLO and LOOK. The Pi has all it needs for it.
 * It is over by the game's first picture, which waits for it, about 3 seconds (renderer 0.14 and later; earlier ones skip it). */
#define GS_INTRO    0x14
/* SPEED: may the Pi run faster than normal? From the player's settings. One dword, in MHz: the processor in the low 16 bits, the graphics
 * in the high ones, each in steps of 25. 0 = normal: 1000 and 300. A driver before 0.19 sends 1, for a processor at 1100.
 * Sent after HELLO and LOOK, before INTRO, each time the card is opened: without it the Pi goes back to normal. The Pi decides whether it
 * can, and goes back by itself (renderer 0.15 for the 1, all of this 0.16; earlier ones skip it). */
#define GS_SPEED    0x15
#define GS_SPEED_CPU(v)      ((v) & 0xFFFFul)
#define GS_SPEED_GRAPHICS(v) ((v) >> 16 & 0xFFFFul)
#define GS_SPEED_PUT(cpu, graphics) ((unsigned long)(cpu) | (unsigned long)(graphics) << 16)
#define GS_SPEED_STEP 25
enum { GS_CPU_NORMAL = 1000, GS_CPU_MAX = 1300, GS_GRAPHICS_NORMAL = 300, GS_GRAPHICS_MAX = 400 };
/* NAME: the file name of the program that opened the card, without its folder, such as DEMOFX.EXE: up to 32 bytes, lowest first, zeros at the
 * end. Only to show the player. Sent after INTRO, and left out if the driver cannot tell (renderer 0.18 and later; earlier ones skip it). */
#define GS_NAME     0x16
#define GS_NAME_MAX 32
/* SHAPE, MODEL, SHAPES: shapes the Pi remembers, for models that are drawn again and again: the PC sends their corners once, and after that only which
 * shapes, how they stand and how light each corner is. The Pi works out where the corners are on the screen. Only if the player asked for it (renderer 0.28
 * and later; earlier ones skip all three and draw nothing of it).
 * SHAPE: number | GS_SHAPE_FAN if it is a fan and not a strip, then two dwords for each corner, 3 to GS_SHAPE_MOST: x | y << 8 | z << 16 | normal << 24, whole
 *   numbers from 0 to 255 (the normal only counts for GS_SHAPES_LIT); and s, t as in GS_V_ST16. Each number is one more than the last one, and 0 starts again: the Pi forgets all the others. */
#define GS_SHAPE     0x17
#define GS_SHAPE_FAN 0x80000000ul
#define GS_SHAPE_MOST 120
#define GS_SHAPE_NUMBERS 65535ul                /* shapes at the most, */
#define GS_SHAPE_CORNERS 1048576ul              /* and their corners together */
/* MODEL: flags = first value, payload = floats for it and the ones after it. Values GS_M_VIEW: middle x, half width, middle y, half height, and
 *   what 1/w is multiplied by. GS_M_MATRIX: OpenGL's 16, from a shape's own x, y, z to clip coordinates. */
#define GS_MODEL     0x18
#define GS_M_VIEW    0
#define GS_M_MATRIX  5
#define GS_M_VALUES  21
/* SHAPES: number of the first | how many << 16, then one byte for each corner of them all, in order: how light it is, as grey, zeros at the end.
 *   Flags, bits 1-0: 1 or 2 = leave out the side that Glide's cull mode does, 3 = draw nothing, only keep the bytes. GS_SHAPES_SAME: no bytes, all are
 *   as light as last time. Drawn like PACKED with GS_V_COLOR, GS_V_OOW, GS_V_ST16 and GS_K_STEPS, alpha 255. */
#define GS_SHAPES    0x19
#define GS_SHAPES_SAME 4
/*   GS_SHAPES_LIT: two dwords and no bytes: the number of a table, and a float: each corner is as light as the value of its normal in that table, times the float, 0 to 255.
 * LIGHTS: a table: its number, below GS_LIGHT_TABLES, and GS_NORMALS floats. HELLO makes them all 0 (both in renderer 0.34 and later). */
#define GS_SHAPES_LIT 8
#define GS_LIGHTS    0x24
#define GS_LIGHT_TABLES 16
#define GS_NORMALS   162
/* Walls the Pi remembers, in the same way and with the same MODEL (renderer 0.32 and later; earlier ones draw nothing of it).
 * WALL: number | GS_WALL_TWO if it has two textures, then the corners of a flat, convex polygon, 3 to GS_WALL_MOST. Each is floats: x, y, z, s, t, and with
 *   GS_WALL_TWO the s and t of unit 1. s and t in Glide's units: 256 is the longest side of the texture. Numbers as for SHAPE, but counted apart.
 * WALLS: numbers, two in a dword, the first in the low half. GS_WALL_SET + a number is not a wall, but settings for what follows (SET). GS_WALL_NONE at the end if they are odd. Flags, bits 1-0: as for SHAPES.
 *   Drawn like PACKED with GS_V_OOW, GS_K_STEPS and exact s, t. */
#define GS_WALL      0x1B
#define GS_WALL_TWO  0x80000000ul
#define GS_WALL_MOST 64
#define GS_WALL_NUMBERS 16383ul
#define GS_WALL_FLOATS  1048576ul               /* of all of them together */
#define GS_WALLS     0x1C
#define GS_WALL_NONE 0xffffu
#define GS_WALL_SET  0x4000u
/*   With flag GS_WALLS_WAVE the first dword is a float, p, and they wobble as Quake's do when the player is under water: x + 8 sin(y / 20 + p) sin(z / 20 + p), and
 *   y + 8 sin(x / 20 + p) sin(z / 20 + p). They are fans of triangles then, as they are no longer flat (renderer 0.32 and later). */
#define GS_WALLS_WAVE 4
/*   For walls with one texture, and its s and t in the 256 units of a repeat. With flag GS_WALLS_WATER the first dword is a float, p, and the texture ripples as on Quake's water:
 *   s + 32 sin(t / 32 + p), t + 32 sin(s / 32 + p). With GS_WALLS_SKY there are 4 floats first: where the player is, x, y, z, and p. The texture lies on a flattened dome:
 *   d = corner - player, d.z * 3, and then s = p + 756 d.x / |d|, t = p + 756 d.y / |d|. One of the three flags at most (renderer 0.34 and later). */
#define GS_WALLS_WATER 8
#define GS_WALLS_SKY 16
/* FLOWS: walls with one texture that stay where they are, but the texture does not, as water and sky: a number, then s, t of each corner as in GS_V_ST16,
 *   then the next one's number and so on. Flags as for WALLS. They are kept with the wall. */
#define GS_FLOWS     0x1D
/* SPARKS: small triangles that face the player, as Quake's particles: all with the same texture and its same three corners (renderer 0.32 and later; earlier
 *   ones draw nothing of it). Payload: s, t of corners 0, 1 and 2 as in GS_V_ST16, then two dwords for each. Corner 0 is at x, y, corner 1 at x, y - size and
 *   corner 2 at x + size, y. Flags: GS_SPARK_DOWN = y + size, GS_SPARK_LEFT = x - size.
 *   First dword: x, y as in TRIS. Second: size in eighths | colour << 8 | 1/w << 16: the low 4 bits of a float's exponent, from GS_SPARK_OOW, and 12 after it.
 *   Size 0 draws nothing: then the first dword is colour number "colour" from here on, as ARGB. HELLO makes all of them 0.
 *   Drawn like PACKED with GS_V_COLOR, GS_V_OOW and GS_V_ST16. The PC leaves out what Glide's cull mode does. */
#define GS_SPARKS    0x1E
#define GS_SPARK_DOWN 1
#define GS_SPARK_LEFT 2
#define GS_SPARK_OOW 0x38000000ul               /* 2 to the power of -15, as a float's bits */
/* GAMMA: float. */
#define GS_GAMMA    0x0B
/* TARGET: 1 = draw to the front buffer from here on, 0 = to the back one. The front buffer is shown when the
 * target goes back to 0, or when the stream pauses (renderer 0.3 and later). */
#define GS_TARGET   0x0C
/* TRIS2: like TRIS, and each vertex has a second s and t after the first, in the same form, for texture unit 1.
 * With plain TRIS both units use the same s and t (renderer 0.4 and later). */
#define GS_TRIS2    0x0D

/* Settings the Pi remembers, so that the next texture or blending costs 2 bytes and not a STATE and another PACKED (renderer 0.33 and later).
 * SET: flags = first register, then its number, below GS_SETS, and the values of 1 to 3 registers, which are set as well. HELLO forgets them all.
 * PACKED and WALLS can go back to one, see there, and so does USE, alone: the number's bits 9-8 are added to the command, 7-0 are the flags, and there is nothing else.
 * The number may also be GS_SET_PALETTE + unit * GS_PALETTES + place: that is PALAGAIN. */
#define GS_SET      0x1F
#define GS_USE      0x20   /* to 0x23 */
#define GS_SETS     768
#define GS_SET_PALETTE 768
/* PACKED: triangles in as few bytes as possible. Flags = GS_V_* attributes | GS_K_TWO | GS_K_FOGW | GS_K_STEPS. Payload = bytes, lowest first, zeros at the end.
 * Every command starts afresh, with no triangle and no vertices. For each vertex:
 *   byte 1, bits 7-6: 0 = one of the three that start a triangle. 1 to 3 = makes a triangle with edge 0-1, 1-2 or 2-0 of the last one,
 *                     and the new corners 0, 1, 2 are the start of that edge, its end, and this vertex.
 *           bits 5-4: 0 = seen before: byte 1 is 1 in its low bits and byte 2 says how many new vertices back (1 = the last new one).
 *                     1 to 3 = new, and how x, y are sent: a "pair", below.
 *           bits 3-2: 1/w, a "long". bits 1-0: s, t as a pair (0 when there is none or it is GS_V_STF).
 *   byte 2, only with GS_V_COLOR, GS_V_OOZ, GS_K_TWO or GS_K_FOGW. bits 1-0: colour: 0 = as before, 1 = grey, one byte, 2 = B, G, R, 3 = all four.
 *           bits 3-2: 1/z, a long. bits 5-4: the second s, t, a pair. bits 7-6: the second 1/w, a long.
 *   Or byte 1 has only bits 3-2 and both of 1-0: no vertex, but the settings with number bits 3-2 * 256 + byte 2 (SET). The vertices before it are not seen again
 *                     after it, except that the next one is still the difference from the last, and the next triangle starts with three of its own.
 *   Or byte 1 has bits 5-4 = 0 and 1-0 = 2: a "line", below. (With GS_K_FROMW that means something else.)
 *   Without GS_K_TWO, and not with GS_K_FROMW, bit 5 of byte 2 means that s, t are a corner of the texture (renderer 0.36 and later): s is 255 if bit 0 of
 *           byte 1 is set and otherwise 0, t the same with bit 1, and nothing is sent for them. Need for Speed II SE puts a whole texture on most surfaces.
 *   then x y, colour, 1/w, 1/z, second 1/w, s t, second s t. Each is sent as the difference from the last new vertex (all zeros at first).
 *   pair: 1 = two signed bytes, 2 = two signed 12-bit numbers, 3 = the whole dword itself.
 *   long: 0 = no change, 1 = signed 16 bits, 2 = signed 24 bits, 3 = the whole dword itself. The bits of a float count as an integer.
 *   With GS_K_STEPS both 1/w are a "step" instead: the bits of the float, rounded to a multiple of 1024 and divided by it.
 *   step: 0 = no change, 1 = signed 8 bits, 2 = signed 16 bits, 3 = the step itself in 24 bits.
 *   With GS_V_STF s, t are always whole. At most 250 new vertices. Decoded vertices are exactly those of TRIS. */
#define GS_PACKED   0x0E
/* A line in PACKED: a triangle one pixel wide, as Blood draws its walls (columns) and floors (rows), sent as what changed since the last one
 * (renderer 0.34 and later). Only with GS_V_ST16, and after a triangle a, b, c or another line in the same command, with no settings in between:
 *   a column: a = (x, p), b = (x + 1, p), c = (x, q). Then the next line's x is x + 1.
 *   a row:    a = (p, y), b = (q, y + 1), c = (q, y). Then the next line's y is y + 1.
 * c has b's s, t, and everything else of b and c is as in a, which has it from the last a.
 *   byte 1: bits 7-6: 0 = a column, 1 = a row. Bits 3-2: how a's s, t come: 0 = they move as far as they did in the last line (not at all in the first),
 *           or a pair, the difference from the last a.
 *   byte 2: bits 1-0: p: 0 = as before, 1 = a pixel more, 2 = a pixel less, 3 = a signed byte, in pixels. Bits 3-2: the same for q.
 *           bits 6-4: b's s, t: 0 = they move as far as a's. 1 = s by a signed byte, t as a's. 2 = t by a signed byte, s as a's. 3 to 5 = pair 1 to 3.
 *           bit 7, only with 0 in byte 1's bits 3-2: a's s, t stay where they are.
 *   then p, q, a's s t, b's s t.
 * It makes no new vertices: the next one is the difference from the last one before the lines, and the next triangle starts with three of its own. */
/* PACKED with both GS_V_ST16 and GS_V_STF ("GS_K_FROMW"): s, t as with GS_V_ST16, and 1/z and the second 1/w follow from 1/w, as they do in any ordinary view
 * (renderer 0.31 and later; earlier ones draw nothing of it). Only with GS_K_STEPS and GS_V_OOW. Byte 2 is always there, and these differ:
 *   byte 2, bits 7-6: 0 = the second 1/w is the same as this vertex's 1/w. 1 to 3 = a step, from the last vertex's second 1/w.
 *           bits 3-2: 1/z: 0 = on the line of the last DEPTHLINE: a + b * (the second 1/w, or 1/w if there is none). 1 = as before. 3 = the whole dword.
 *                     2 = on the line, and colour 3 is only two bytes: grey, then alpha.
 *   byte 1, bits 5-4 = 0 and 1-0 = 2: a new vertex in the same place as an earlier one, with x, y and every 1/w and 1/z of that. Bits 3-2: s, t, a pair.
 *           Byte 2 says how many new vertices back, as for one seen before. Byte 3: bits 1-0 colour, 3-2 = 2 if that is grey and alpha, 5-4 second s, t.
 *           Then colour, s t, second s t. All are the difference from that earlier vertex, and the next vertex's from this one. */
#define GS_K_FROMW  (GS_V_ST16 | GS_V_STF)
/* DEPTHLINE: two floats, a and b, for the above. */
#define GS_DEPTHLINE 0x1A
#define GS_K_TWO    0x20   /* a second s, t for unit 1, as in TRIS2 */
#define GS_K_FOGW   0x40   /* a second 1/w, for fog and depth. The first is then only for the textures (renderer 0.6 and later) */
#define GS_K_STEPS  0x80   /* 1/w to 1 part in 8192, twice as fine as a Voodoo's depth buffer: a byte less. Not with GS_V_STF, whose s/w needs the
                              exact 1/w (renderer 0.26 and later; earlier ones draw nothing of it) */
#define GS_STEP(bits) (((bits) + 512u) >> 10)
#define GS_K_MAX    250

/* Vertex attributes, sent in this order. x and y always come first, in one dword. */
#define GS_V_COLOR  0x01   /* ARGB */
#define GS_V_OOW    0x02   /* float 1/w */
#define GS_V_OOZ    0x04   /* float 65535/z, as in GrVertex */
#define GS_V_ST16   0x08   /* s | t << 16: signed 12.4, texels on Glide's 0-256 scale, w already divided out */
#define GS_V_STF    0x10   /* float s/w, float t/w, as in GrVertex */
/* Shapes. The shape takes bits 7-5. */
#define GS_P_LIST   0x00
#define GS_P_FAN    0x20
#define GS_P_STRIP  0x40
#define GS_P_LINES  0x60
#define GS_P_POINTS 0x80
/* x and y are signed 12.4 fixed point, low and high halves. */
#define GS_XY(x, y) (((unsigned long)((long)((y) * 16.0f)) << 16) | ((unsigned long)((long)((x) * 16.0f)) & 0xffffUL))

/* State registers */
#define GS_R_COLORCOMBINE 0  /* function | factor << 8 | local << 12 | other << 16 | invert << 20 */
#define GS_R_ALPHACOMBINE 1  /* the same */
#define GS_R_TEXCOMBINE   2  /* rgb function | factor << 8 | invert << 12 | alpha function << 16 | factor << 24 | invert << 28 */
#define GS_R_BLEND        3  /* rgb src | rgb dst << 4 | alpha src << 8 | alpha dst << 12 */
#define GS_R_ALPHATEST    4  /* function | reference << 8 */
#define GS_R_DEPTH        5  /* mode | function << 4 | write << 8 | bias (signed) << 16 */
#define GS_R_CLIPMIN      6  /* x | y << 16 */
#define GS_R_CLIPMAX      7
#define GS_R_CONSTCOLOR   8  /* ARGB */
#define GS_R_FOGMODE      9
#define GS_R_FOGCOLOR    10
#define GS_R_CHROMA      11  /* enable << 24 | RRGGBB */
#define GS_R_MISC        12  /* cull mode | rgb write << 4 | alpha write << 5 | origin << 6 */
#define GS_R_TEXADDR     13  /* byte address of the largest level */
#define GS_R_TEXFORMAT   14  /* format | small LOD << 8 | large LOD << 12 | aspect << 16 (Glide 2.x values) */
#define GS_R_TEXMODE     15  /* min filter | mag filter << 1 | s clamp << 2 | t clamp << 3 | mipmap << 4 | LOD bias in quarters (signed) << 16 */
/* Texture unit 1. Its result is "other" in unit 0's combine, which decides whether it is used at all (renderer 0.4 and later). */
#define GS_R_TEXCOMBINE1 16
#define GS_R_TEXADDR1    17  /* counted from the start of unit 0's memory */
#define GS_R_TEXFORMAT1  18
#define GS_R_TEXMODE1    19
#define GS_R_LFB         20  /* direct writes through the pipeline: constant depth | constant alpha << 16 (renderer 0.8 and later) */
#define GS_REGS          21

#define GS_TEXMEM_SIZE (4ul << 20)              /* one texture unit, 4 MB */
#define GS_TEXMEM_TOTAL (2 * GS_TEXMEM_SIZE)
#define GS_MAX_VERTS   21845u
/* Texture levels are packed largest first, each padded to 4 bytes. */
#endif
