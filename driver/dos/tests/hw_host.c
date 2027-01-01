// A pretend card for the tests. It is strict: anything the real card could not cope with stops the test.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "hw_host.h"
#include "regs.h"
#include "render.h"

settings_t settings = { 0, 0, 0, 20, 0.0f, 2, 1, 0, 1 };
host_t host = { .present = 1 };
static uint32_t ring[65536], token, swaps; static uint64_t reads, late_from;
static uint64_t wr, rd, reset_wr;

static u16 back[2 * 1024 * 768]; static uint32_t back_n, back_at, offered, shown;     // the picture coming back, a piece at a time
static void answer(const uint32_t *p, uint32_t n) { if (back_n != back_at) printf("CARD: a second picture was asked for before the first was taken\n"), abort(); memcpy(back, p, n * 4); back_n = n * 2; back_at = offered = 0; host.answers++; }
static void die(const char *m) { printf("CARD: %s\n", m); fflush(stdout); abort(); }
// The card and the Pi get on with it a little each time the PC looks, so waiting really happens.
static void work(uint64_t n) {
    if (host.stuck) return;
    if (host.late) { if (!late_from) late_from = reads; if (reads - late_from < (uint64_t)host.late * host.clock) return; host.late = 0; late_from = 0; }
    while (rd < wr && n) {
        uint32_t at = (uint32_t)(rd % 65536), k = 65536 - at;
        if (k > wr - rd) k = (uint32_t)(wr - rd);
        if (k > n) k = (uint32_t)n;
        if (host.record) fwrite(ring + at, 4, k, host.record);
        uint32_t before = rstats.swaps;
        render_feed(ring + at, k);
        swaps += rstats.swaps - before;
        rd += k; n -= k;
    }
}
u32 hw_in(int reg) {
    reads++; render_answer = answer;
    if (!host.present) return 0xffff;
    work(host.speed ? host.speed : 700);
    uint64_t c = rd - reset_wr;
    switch (reg) {
    case REG_ID: return CARD_ID;
    case REG_VERSION: return host.old_card ? 2 : FW_VERSION;
    case REG_READABLE:
        if (host.old_card) die("an old card has no such register");
        if (back_at == offered && !host.no_answer) { uint32_t k = back_n - back_at < 2048 ? back_n - back_at : 2048; offered += k; shown += k; }
        return shown & 0xffff;
    case REG_STATUS: return (host.no_pi ? 0 : ST_PI_READY) | (rd == wr ? ST_EMPTY : 0) | token << 8;
    case REG_CONSUMED: return (u32)(c / 4) & 0xffff;
    case REG_SWAPS: return swaps & 0xffff;
    }
    die("read of an unknown register"); return 0;
}
void hw_out(int reg, u32 v) {
    if (reg != REG_CONTROL) die("write to an unknown register");
    token = v >> 8 & 0xff;
    if (v & CTL_RESET) { rd = wr; reset_wr = wr; render_reset(); back_n = back_at = offered = shown = 0; }
}
void hw_write(const void *p, u32 n) {
    host.writes++; host.dwords += n;
    if (wr + n - rd > 65536) die("the PC sent more than the buffer holds");
    for (u32 i = 0; i < n; i++) memcpy(&ring[(wr + i) % 65536], (const char *)p + 4 * i, 4);
    wr += n;
}
void hw_take(u16 *p, u32 n) {
    if (back_at == back_n) { memset(p, 0, n * 2); return; }      // an empty port gives zeros
    if (n > offered - back_at) die("read more than there is");
    memcpy(p, back + back_at, n * 2); back_at += n;
}
u32 hw_seconds(void) { return (u32)((86390 + reads / (host.clock ? host.clock : 2000)) % 86400); }   // passes midnight during the tests
void *hw_alloc(u32 n) { return malloc(n); }
static FILE *files[4];
int hw_open(const char *n) { for (int i = 0; i < 4; i++) if (!files[i]) { files[i] = fopen(n, "rb"); return files[i] ? i : -1; } return -1; }
int hw_read(int f, void *p, u32 n) { return (int)fread(p, 1, n, files[f]); }
void hw_close(int f) { fclose(files[f]); files[f] = NULL; }
void hw_log(const char *t) { snprintf(host.log, sizeof host.log, "%s", t); }
int hw_find(void) { return hw_in(REG_ID) == CARD_ID; }
int hw_claim(void) { return 1; }
void hw_release(void) { }
int hw_name(char *to, int room) { int n = host.name ? (int)strlen(host.name) : 0; if (n >= room) return 0; memcpy(to, host.name ? host.name : "", (size_t)n); return n; }
