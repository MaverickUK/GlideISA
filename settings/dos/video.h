/* 640x480 on any VGA: true or high colour or 256 colours through VESA where the card has them, else the standard 16. */
#ifndef VIDEO_H
#define VIDEO_H
#include "fonts.h"
enum { C_BG, C_GREEN, C_LINE, C_DIM, C_SOFT, C_PALE, C_CREAM, C_GOLD, C_HOT, C_WHITE, C_BLACK, C_CREAM2, C_GOLD2, C_BRICK, C_DUSK, C_TAN, COLOURS };
enum { C_OK = 232, C_WARN, C_RISK, RAWS };          /* green, yellow and red. After the picture's own colours in 256. In 16 the nearest there is */
enum { LEFT, CENTRE, RIGHT };
extern int video_bits;                               /* 4, 8, 15, 16, 24 or 32 */
int  video_open(int most);                           /* bits a pixel, at most. 0 = no VGA */
void video_close(void);
void fill(int x, int y, int w, int h, int c);
void ui_row(int x, int y, int n, const unsigned char *colours);                /* one colour number for each pixel */
void picture_row(int x, int y, int n, const unsigned char *rgb);
int  text_width(const font_t *f, const char *s, int n);                        /* n characters, or -1 = all */
void text(const font_t *f, int x, int y, int w, int side, const char *s, int fg, int bg);     /* w pixels wide, all of it drawn */
int  wrapped(const font_t *f, int x, int y, int w, int step, const char *s, int fg, int bg);  /* returns the y after it */
/* the mouse */
extern int mouse_x, mouse_y;
int  mouse_open(void);
int  mouse_poll(void);                               /* moves the pointer. 1 = just pressed */
int  mouse_held(void);
void mouse_hide(void);
void mouse_show(void);
#endif
