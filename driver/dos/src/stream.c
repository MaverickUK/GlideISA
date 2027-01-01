/* Staging buffer, flow control and frame pacing.
 * The card never holds the bus to stop us, so the driver counts what it sends and compares
 * that with the card's CONSUMED register. */
#include "drv.h"
#include "regs.h"

#define STAGE 256u                  /* dwords. Small, so that it stays in the processor's cache */
#define SLACK 512u                  /* the largest command cmd_begin is asked for */
#define RING  65536u                /* the card's buffer in dwords */
#define LIMIT (RING - 64u)
#define CHUNK 1024u
#define SPINS 6000000u              /* port reads before giving up: several seconds on any bus */

static u32 stage[STAGE + SLACK], pos;
static u32 sent, taken;             /* dwords since the reset */
static u16 last_units, swap_base, swaps;
static int dead;
static u16 last_ready; static u32 ready;             /* pixels waiting in the card */
static int back_dead;

static void give_up(const char *why) { if (!dead) { dead = 1; hw_log(why); } }
/* By the clock: 6 million port reads can be 2 seconds or 10, and the Pi may need several for a game's first picture. Not by the clock alone,
 * as Windows may have let something else run meanwhile. The count by itself is for a PC whose clock has stopped. */
#define PATIENCE 15
#define WAITED(spin) (!(++spin & 0xffff) && too_long(spin))
static int too_long(u32 spin) {
    static u32 t0;
    if (spin == 0x10000) t0 = hw_seconds();
    return spin > SPINS * 8u || (spin > SPINS / 8u && elapsed(t0) > PATIENCE);
}

static void update_taken(void) {
    u16 now = (u16)hw_in(REG_CONSUMED);
    taken += (u32)(u16)(now - last_units) * 4;      /* the register counts 16-byte units */
    last_units = now;
}

static void send(const u32 *p, u32 n) {
    while (n && !dead) {
        u32 k = n > CHUNK ? CHUNK : n, spin = 0;
        while (sent + k - taken > LIMIT) {
            update_taken();
            if (WAITED(spin)) { give_up("The card stopped taking data. Is glide_pi still running?"); return; }
        }
        hw_write(p, k);
        sent += k; p += k; n -= k;
    }
}

void out_flush(void) { prim_close(); if (pos) { send(stage, pos); pos = 0; } }

u32 *cmd_begin(int op, int flags, u32 len) {
    u32 *p;
    if (pos > STAGE) { send(stage, pos); pos = 0; }
    if (op == GS_CLEAR || op == GS_TRIS || op == GS_TRIS2 || op == GS_PACKED || op == GS_SHAPES || op == GS_WALLS || op == GS_FLOWS || op == GS_SPARKS) lfb_changed(drv.to_front ? BUF_FRONT : BUF_BACK);
    else if ((op == GS_LFB || op == GS_LFBAGAIN) && !(flags & GS_LFB_DEPTH)) lfb_changed(flags & 1 ? BUF_FRONT : BUF_BACK);
    else if (op == GS_COPY) lfb_changed(flags & 1 ? BUF_BACK : BUF_FRONT);
    else if (op == GS_SWAP) lfb_swapped();
    p = stage + pos;
    p[0] = (u32)GS_HDR(op, flags, len);
    pos += len + 1;
    return p + 1;
}

/* The primitive being built sits at the end of the stage and changes size. */
void stage_trim(u32 *end) { pos = (u32)(end - stage); }

void cmd_bulk(int op, int flags, const u32 *head, u32 nhead, u32 ndata) {
    u32 *p, i;
    out_flush();
    p = cmd_begin(op, flags, nhead);
    p[-1] = (u32)GS_HDR(op, flags, nhead + ndata);
    for (i = 0; i < nhead; i++) p[i] = head[i];
    send(stage, pos); pos = 0;
}
void out_data(const void *p, u32 dwords) { send((const u32 *)p, dwords); }

static int control(u32 bits) {
    static u8 token;
    u32 spin;
    token++;
    hw_out(REG_CONTROL, bits | (u32)token << 8);
    for (spin = 0; spin < SPINS; spin++) if ((hw_in(REG_STATUS) >> 8 & 0xff) == token) return 1;
    return 0;
}

u32 elapsed(u32 since) { u32 n = hw_seconds(); return n >= since ? n - since : n + 86400u - since; }

void stream_start(void) {
    u32 t0 = hw_seconds(), spin = 0;
    dead = 0; pos = 0; sent = taken = 0;
    if (!control(CTL_RESET)) { give_up("The card does not answer a reset."); return; }
    last_units = (u16)hw_in(REG_CONSUMED);
    /* The Pi may still be starting. The spin count covers a PC with a stopped clock. */
    while (!(hw_in(REG_STATUS) & ST_PI_READY)) {
        if (elapsed(t0) > (u32)settings.wait || ++spin > SPINS * 8u) { give_up("The Pi is not ready. Is glide_pi running?"); return; }
    }
    swap_base = (u16)hw_in(REG_SWAPS); swaps = 0;
    /* The card may still hold the last few pixels a program before us never fetched. */
    ready = 0; back_dead = !settings.readback || (spin = hw_in(REG_VERSION)) < 3 || spin == 0xffff;
    if (!back_dead) { u16 junk[8]; hw_take(junk, 8); last_ready = (u16)hw_in(REG_READABLE); }
}
int back_works(void) { return !dead && !back_dead; }
int back_take(u16 *d, u32 n) {
    u32 spin = 0, t0 = 0;
    while (n) {
        u16 now; u32 k;
        if (!back_works()) return 0;
        if (!ready) { now = (u16)hw_in(REG_READABLE); ready = (u16)(now - last_ready); last_ready = now; }
        if (!ready) {
            if (!spin) t0 = hw_seconds();
            if ((++spin & 1023) == 0 && (elapsed(t0) > 3 || spin > SPINS)) { back_dead = 1; hw_log("The picture did not come back. That needs card firmware 0.3 and glide_pi 0.9."); }
            continue;
        }
        spin = 0;
        k = ready > n ? n : ready;
        hw_take(d, k);
        d += k; n -= k; ready -= k;
    }
    return 1;
}
int stream_dead(void) { return dead; }

u32 swaps_waiting(void) {
    u16 n;
    if (dead) return 0;
    n = (u16)(swaps - (u16)(hw_in(REG_SWAPS) - swap_base));
    return n > 32767 ? 0 : n;       /* a late swap from an earlier session */
}
void swap_sent(void) {
    u32 spin = 0;
    out_flush();
    swaps++;
    while (swaps_waiting() > 2) if (WAITED(spin)) { give_up("The Pi stopped showing frames."); return; }
}
void wait_idle(void) {
    u32 spin = 0;
    out_flush();
    while (!dead && (!(hw_in(REG_STATUS) & ST_EMPTY) || swaps_waiting())) if (WAITED(spin)) give_up("The card did not finish.");
}
/* Formula 1 asks this until the answer is no, so what is still in the stage has to go first. */
int stream_busy(void) { out_flush(); return !dead && !(hw_in(REG_STATUS) & ST_EMPTY); }
u32 stream_sent(void) { return sent; }
