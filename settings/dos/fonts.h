#ifndef FONTS_H
#define FONTS_H
typedef struct { int height, above; const unsigned char *width; const unsigned short *at; const unsigned char *bits; } font_t;   /* for characters 32 to 126 */
extern const font_t font_plain, font_bold, font_big;
#endif
