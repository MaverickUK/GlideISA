/* The calls Glide 2.1 had and 2.2 dropped. With the rest of the driver they make glide.dll, which the first Voodoo
 * games (1996 to early 1997) load in place of glide2x.dll. Direct drawing had no lock then: a game asked for a pointer
 * once and could go on using it, with grLfbBegin and grLfbEnd around the writes. Both become our lock here. */
#include "drv.h"

extern FxBool GAPI grSstWinOpen(u32, u32, u32, int, int, int, int);
extern FxBool GAPI grLfbLock(u32, int, int, int, FxBool, GrLfbInfo_t *);
extern FxBool GAPI grLfbUnlock(u32, int);

#define NONE (-1)
static void *last_ptr;
static int mode, bypass, origin, last = NONE, locked = NONE;     /* buffers, or NONE */

static void unlock(void) { if (locked != NONE) grLfbUnlock(1, locked); locked = NONE; }
static void *lock(int buffer) {
    GrLfbInfo_t i;
    if (locked == buffer) return last_ptr;
    unlock();
    i.size = sizeof i; last_ptr = 0;
    if (!grLfbLock(1, buffer, buffer == BUF_AUX ? LFB_ZA16 : mode, origin, !bypass, &i)) return 0;
    locked = last = buffer;
    return last_ptr = i.lfbPtr;
}
/* A new setting is for what is written next; what was written before goes out the old way. */
static void change(int *what, int to) {
    int b = locked;
    if (*what == to) return;
    unlock(); *what = to;
    if (b != NONE) lock(b);
}

FxBool GAPI grSstOpen(u32 res, u32 refresh, int color_format, int org, int smoothing, int buffers) {
    (void)smoothing;
    unlock();
    mode = LFB_565; bypass = 0; lfb_region_pipe = 1; origin = 0; last = NONE;
    return grSstWinOpen(0, res, refresh, color_format, org, buffers, 1);
}
/* Switched the monitor between the PC's own picture and the Voodoo's. Ours has an output of its own. */
void GAPI grSstPassthruMode(int m) { (void)m; }

void GAPI grLfbBegin(void) { if (drv.open && last != NONE) lock(last); }
void GAPI grLfbEnd(void) { unlock(); }
void *GAPI grLfbGetWritePtr(int buffer) { return drv.open ? lock(buffer) : 0; }
/* The picture as it is now: a game that goes on using the pointer later sees that same one. */
const u32 *GAPI grLfbGetReadPtr(int buffer) {
    GrLfbInfo_t i;
    if (!drv.open) return 0;
    unlock();
    i.size = sizeof i;
    if (!grLfbLock(0, buffer, LFB_ANY, origin, 0, &i)) return 0;
    grLfbUnlock(0, buffer);
    return (const u32 *)i.lfbPtr;
}
void GAPI grLfbWriteMode(int m) { change(&mode, m); }
void GAPI grLfbBypassMode(int m) { change(&bypass, m); lfb_region_pipe = !m; }          /* 0 = through the pixel pipeline, as at the start */
void GAPI grLfbOrigin(int o) { change(&origin, o); }
