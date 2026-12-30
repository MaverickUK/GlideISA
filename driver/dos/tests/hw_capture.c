// For test_ovl.py: a card that takes everything at once and keeps it.
#include <string.h>
#include "hw.h"
#include "regs.h"
settings_t settings = { 0, 0, 0, 20, 0.0f, 2, 1, 0, 1 };
u32 cap[4000000], cap_n; static u32 total, token, swaps; static char arena[8 << 20]; static u32 used;
u32 hw_in(int r) {
    switch (r) { case REG_ID: return CARD_ID; case REG_STATUS: return ST_PI_READY | ST_EMPTY | token << 8; case REG_CONSUMED: return total / 4 & 0xffff;
    case REG_SWAPS: return swaps & 0xffff; } return 0xffff; }
void hw_out(int r, u32 v) { if (r == REG_CONTROL) token = v >> 8 & 0xff; }
void hw_write(const void *p, u32 n) { memcpy(cap + cap_n, p, n * 4); 
    for (u32 i = 0; i < n; i++) {                 // count the SWAP commands going past
        static u32 left; u32 v = cap[cap_n + i];
        if (left) left--; else { left = v & 0xffff; swaps += v >> 24 == 2; }
    }
    cap_n += n; total += n;
}
void hw_take(u16 *p, u32 n) { (void)p; (void)n; }
u32 hw_seconds(void) { return 0; }
void *hw_alloc(u32 n) { void *p = arena + used; used += n; return p; }
int hw_open(const char *n) { (void)n; return -1; }
int hw_read(int f, void *p, u32 n) { (void)f; (void)p; (void)n; return 0; }
void hw_close(int f) { (void)f; }
void hw_log(const char *t) { (void)t; }
int hw_find(void) { return 1; }
int hw_name(char *to, int room) { (void)room; memcpy(to, "QGLIDE.EXE", 10); return 10; }
int hw_claim(void) { return 1; }
void hw_release(void) { }
