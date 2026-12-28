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
/* TEXMEM: byte address (multiple of 4), then the data. */
#define GS_TEXMEM   0x06
/* PALETTE: 256 dwords, 0x00RRGGBB. */
#define GS_PALETTE  0x07
/* NCC: the 12 packed_data dwords of a GuNccTable. */
#define GS_NCC      0x08
/* FOGTABLE: 64 bytes in 16 dwords, entry 0 in the lowest byte. */
#define GS_FOGTABLE 0x09
/* LFB: x | y << 16, w | h << 16, format (GR_LFBWRITEMODE_565/555/1555 = 0/1/2), then
 * rows of w 16-bit pixels, each row padded to a dword. y counts down from the top.
 * Flags: 1 = write to the front buffer, 2 = show the front buffer now,
 * 4 = leave out pixels equal to bits 31-16 of the format dword (renderer 0.2 and later). */
#define GS_LFB      0x0A
/* GAMMA: float. */
#define GS_GAMMA    0x0B
/* TARGET: 1 = draw to the front buffer from here on, 0 = to the back one. The front buffer is shown when the
 * target goes back to 0, or when the stream pauses (renderer 0.3 and later). */
#define GS_TARGET   0x0C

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
#define GS_REGS          16

#define GS_TEXMEM_SIZE (4ul << 20)              /* one texture unit, 4 MB */
#define GS_MAX_VERTS   21845u
/* Texture levels are packed largest first, each padded to 4 bytes. */
#endif
