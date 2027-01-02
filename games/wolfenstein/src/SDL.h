// Just enough of SDL's names for Wolf4SDL to compile without it: no window, no keys, no mouse and no sound. GPL-2.0-or-later, as the rest of this folder.
#pragma once
#include <stdint.h>
typedef uint8_t Uint8; typedef uint16_t Uint16; typedef uint32_t Uint32;
typedef struct { Uint8 r, g, b, a; } SDL_Color;
typedef struct { SDL_Color colors[256]; } SDL_Palette;
typedef struct { SDL_Palette *palette; Uint8 BytesPerPixel; } SDL_PixelFormat;
typedef struct { SDL_PixelFormat *format; int w, h, pitch; void *pixels; } SDL_Surface;
typedef struct { int x, y, w, h; } SDL_Rect;
typedef struct SDL_Window SDL_Window; typedef struct SDL_Renderer SDL_Renderer; typedef struct SDL_Texture SDL_Texture; typedef struct SDL_Joystick SDL_Joystick;
typedef struct { Uint32 type; struct { struct { int scancode, sym, mod; } keysym; } key; struct { int button; } jbutton; struct { char text[32]; } text; } SDL_Event;
SDL_Surface *SDL_CreateRGBSurface(Uint32 f, int w, int h, int depth, Uint32 r, Uint32 g, Uint32 b, Uint32 a); void SDL_FreeSurface(SDL_Surface *s);
int SDL_BlitSurface(SDL_Surface *from, const void *a, SDL_Surface *to, void *b); int SDL_FillRect(SDL_Surface *s, const SDL_Rect *r, Uint32 c); int SDL_SetPaletteColors(SDL_Palette *p, const SDL_Color *c, int first, int n);
int SDL_UpdateTexture(SDL_Texture *t, const SDL_Rect *r, const void *px, int pitch); void SDL_RenderPresent(SDL_Renderer *r); Uint32 SDL_GetTicks(void); void SDL_Delay(Uint32 ms);
static inline Uint32 SDL_MapRGBA(const SDL_PixelFormat *f, Uint8 r, Uint8 g, Uint8 b, Uint8 a) { (void)f; return (Uint32)r | (Uint32)g << 8 | (Uint32)b << 16 | (Uint32)a << 24; }
#define MIX_CHANNELS 8
#define SDL_ALPHA_OPAQUE 255
#define SDL_MUSTLOCK(s) 0
#define SDL_LockSurface(s) 0
#define SDL_UnlockSurface(s) ((void)0)
#define SDL_CreateWindow(...) NULL
#define SDL_CreateRenderer(...) NULL
#define SDL_CreateTexture(...) NULL
#define SDL_PixelFormatEnumToMasks(f, bits, r, g, b, a) (*(bits) = 32, *(r) = *(g) = *(b) = *(a) = 0)
#define SDL_DestroyRenderer(x) ((void)0)
#define SDL_DestroyWindow(x) ((void)0)
#define SDL_DestroyTexture(x) ((void)0)
#define SDL_SetRenderDrawBlendMode(...) ((void)0)
#define SDL_SetHint(...) ((void)0)
#define SDL_RenderCopy(...) ((void)0)
#define SDL_ShowCursor(x) 0
#define SDL_SaveBMP(...) 0
#define SDL_Init(x) 0
#define SDL_GetError() "no SDL"
#define SDL_PollEvent(e) ((void)(e), 0)
#define SDL_WaitEvent(e) (SDL_Delay(5), 1)
#define SDL_EventState(...) ((void)0)
#define SDL_NumJoysticks() 0
#define SDL_JoystickOpen(i) NULL
#define SDL_JoystickClose(j) ((void)0)
#define SDL_JoystickUpdate() ((void)0)
#define SDL_JoystickNumButtons(j) 0
#define SDL_JoystickNumHats(j) 0
#define SDL_JoystickGetAxis(j, a) 0
#define SDL_JoystickGetHat(j, h) 0
#define SDL_JoystickGetButton(j, b) 0
#define SDL_GetMouseState(x, y) 0
#define SDL_GetModState() 0
#define SDL_WarpMouseInWindow(...) ((void)0)
#define SDL_SetWindowGrab(...) ((void)0)
#define SDL_SetRelativeMouseMode(x) 0
#define SDL_ShowSimpleMessageBox(k, t, s, w) fprintf(stderr, "%s\n", s)
static inline Uint32 SDL_GetRelativeMouseState(int *x, int *y) { *x = *y = 0; return 0; }
static inline void SDL_Quit(void) {}
#define SDL_BUTTON(x) (1 << ((x) - 1))
#define KMOD_NUM 0x1000
enum { SDL_BUTTON_LEFT = 1, SDL_BUTTON_MIDDLE, SDL_BUTTON_RIGHT, SDL_HAT_UP = 1, SDL_HAT_RIGHT, SDL_HAT_DOWN = 4, SDL_HAT_LEFT = 8, SDL_DISABLE = 0, SDL_IGNORE = 0, SDL_MESSAGEBOX_ERROR = 1, SDL_MESSAGEBOX_INFORMATION = 2, SDL_WINDOW_FULLSCREEN = 1, SDL_WINDOW_OPENGL = 2, SDL_WINDOWPOS_UNDEFINED = 0, SDL_INIT_VIDEO = 1, SDL_INIT_AUDIO = 2, SDL_INIT_JOYSTICK = 4,
    SDL_RENDERER_ACCELERATED = 1, SDL_RENDERER_PRESENTVSYNC = 2, SDL_BLENDMODE_BLEND = 1, SDL_PIXELFORMAT_ARGB8888 = 1, SDL_TEXTUREACCESS_STREAMING = 1, SDL_QUIT = 0x100, SDL_KEYDOWN = 0x300, SDL_KEYUP, SDL_TEXTINPUT = 0x303, SDL_MOUSEMOTION = 0x400, SDL_JOYBUTTONDOWN = 0x603, SDL_JOYBUTTONUP };
#define SDL_HINT_RENDER_SCALE_QUALITY ""
#define SDL_TEXTINPUTEVENT_TEXT_SIZE 32
enum { SDL_SCANCODE_UNKNOWN, SDL_SCANCODE_A = 4, SDL_SCANCODE_B, SDL_SCANCODE_C, SDL_SCANCODE_D, SDL_SCANCODE_E, SDL_SCANCODE_F, SDL_SCANCODE_G, SDL_SCANCODE_H, SDL_SCANCODE_I, SDL_SCANCODE_J, SDL_SCANCODE_K, SDL_SCANCODE_L, SDL_SCANCODE_M, SDL_SCANCODE_N, SDL_SCANCODE_O, SDL_SCANCODE_P, SDL_SCANCODE_Q, SDL_SCANCODE_R, SDL_SCANCODE_S, SDL_SCANCODE_T, SDL_SCANCODE_U, SDL_SCANCODE_V, SDL_SCANCODE_W, SDL_SCANCODE_X, SDL_SCANCODE_Y, SDL_SCANCODE_Z,
    SDL_SCANCODE_1, SDL_SCANCODE_2, SDL_SCANCODE_3, SDL_SCANCODE_4, SDL_SCANCODE_5, SDL_SCANCODE_6, SDL_SCANCODE_7, SDL_SCANCODE_8, SDL_SCANCODE_9, SDL_SCANCODE_0, SDL_SCANCODE_RETURN, SDL_SCANCODE_ESCAPE, SDL_SCANCODE_BACKSPACE, SDL_SCANCODE_TAB, SDL_SCANCODE_SPACE, SDL_SCANCODE_MINUS, SDL_SCANCODE_EQUALS, SDL_SCANCODE_CAPSLOCK,
    SDL_SCANCODE_F1, SDL_SCANCODE_F2, SDL_SCANCODE_F3, SDL_SCANCODE_F4, SDL_SCANCODE_F5, SDL_SCANCODE_F6, SDL_SCANCODE_F7, SDL_SCANCODE_F8, SDL_SCANCODE_F9, SDL_SCANCODE_F10, SDL_SCANCODE_F11, SDL_SCANCODE_F12, SDL_SCANCODE_SCROLLLOCK, SDL_SCANCODE_PAUSE, SDL_SCANCODE_INSERT, SDL_SCANCODE_HOME, SDL_SCANCODE_PAGEUP, SDL_SCANCODE_DELETE, SDL_SCANCODE_END, SDL_SCANCODE_PAGEDOWN, SDL_SCANCODE_RIGHT, SDL_SCANCODE_LEFT, SDL_SCANCODE_DOWN, SDL_SCANCODE_UP,
    SDL_SCANCODE_KP_ENTER, SDL_SCANCODE_KP_2, SDL_SCANCODE_KP_4, SDL_SCANCODE_KP_5, SDL_SCANCODE_KP_6, SDL_SCANCODE_KP_8, SDL_SCANCODE_LCTRL, SDL_SCANCODE_LSHIFT, SDL_SCANCODE_LALT, SDL_SCANCODE_RCTRL, SDL_SCANCODE_RSHIFT, SDL_SCANCODE_RALT, SDL_NUM_SCANCODES = 512 };
