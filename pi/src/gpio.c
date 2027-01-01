#include "gpio.h"
#include <fcntl.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>
volatile uint32_t *gpio_regs;
static void mode(int pin, int out) {               // 0 = in, 1 = out, 5 = SMI
    volatile uint32_t *r = &gpio_regs[pin / 10];
    int s = pin % 10 * 3;
    *r = (*r & ~(7u << s)) | (uint32_t)out << s;
}
void gpio_bus(bool out) { for (int i = 0; i < 8; i++) mode(P_D0 + i, out); }
bool gpio_open(void) {
    int fd = open("/dev/gpiomem", O_RDWR | O_SYNC);
    if (fd < 0) { perror("/dev/gpiomem"); return false; }
    void *p = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    close(fd);
    if (p == MAP_FAILED) { perror("mmap gpiomem"); return false; }
    gpio_regs = p;
    for (int i = 0; i < 8; i++) mode(P_D0 + i, 0);
    mode(P_DREQ, 0);
    gpio_clr(P_READY); gpio_clr(P_DACK); gpio_clr(P_SYNC); gpio_set(P_SOE); gpio_set(P_SWE); // levels before directions
    mode(P_READY, 1); mode(P_DACK, 1); mode(P_SYNC, 1); mode(P_SOE, 1); mode(P_SWE, 1);
    // Pull DREQ down, so that no card reads as no data (BCM2835-style pull control).
    gpio_regs[0x94 / 4] = 1; usleep(10); gpio_regs[0x98 / 4] = 1u << P_DREQ; usleep(10);
    gpio_regs[0x94 / 4] = 0; gpio_regs[0x98 / 4] = 0;
    return true;
}

// ---------------------------------------------------------------- SMI: the Pi's own parallel port
/* While it has nothing to do, or no room for more, SMI drives the data lines low, against the card. That is bad for both, and the noise can
   reach DACK and SOE#. So the lines are its own only in the middle of a transfer. Linux can stop a program at any moment, so the Pi's DMA
   does the whole block by itself, from the list in smi_open(). There is time to spare at both ends:
   - Start: the card already shows byte 0, so that is read from the pins. SMI goes slowly until it has the lines, well before byte 1.
   - End: it is asked for more bytes than there are. The card takes no notice of SOE# after a block's last byte. */
enum { S_CS, S_L, S_A, S_D, S_DSR0, S_DC = 12 };  // control, length, address, data, read timing, DMA
#define S_ENABLE 1u
#define S_ACTIVE (1u << 2)
#define S_START  (1u << 3)
#define S_CLEAR  (1u << 4)
#define S_PACK   (1u << 14)                       // four bytes to a dword
#define S_HAS    (1u << 29)                       // there is a dword to take
#define S_FULL   (1u << 31)                       // no room for another
#define SLOW     (63u << 24 | 63u << 16 | 63u)    // set-up, hold and low: 504 ns each
#define BYTES    512                              // a block
#define ALL      (BYTES + 240)                    // it can hold 248 before it has to stop
#define CLOCK    0x5a000000u                      // the clock registers want this with every write
#define TICK     8                                // ns: PLLD, 500 MHz, divided by 4
#define BUS_GPIO 0x7e200000u                      // where the DMA sees them
#define BUS_SMI  0x7e600000u
typedef struct { uint32_t info, from, to, bytes, stride, next, no[2]; } step_t;
typedef struct {                                  // shared with the DMA: memory that no cache holds
    step_t step[7];
    uint32_t start, mine[2], fast, back[2], state, pad, done[8];
    uint32_t data[BYTES / 4 + 8];                 // and some of the bytes after it
} shared_t;
typedef struct { uint32_t w[8]; } eight_t;
static volatile uint32_t *smi, *smi_clock, *dma;  // smi: set while it is in use
static volatile shared_t *shared;
static uint32_t shared_bus;
static uint32_t block[BYTES / 4 + 8];             // the last one, as it came
static bool late;                                // it began before it had the lines
static int smi_byte;                              // ns, as in the list

static void *map(int fd, uint32_t at) {
    char *p = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_SHARED, fd, (off_t)(at & ~4095u));
    return (void *)p == MAP_FAILED ? NULL : p + (at & 4095);
}
// The firmware gives out memory that stays in one place. 0 = it did not work.
static uint32_t firmware(uint32_t tag, int n, uint32_t a, uint32_t b, uint32_t c) {
    uint32_t m[9] __attribute__((aligned(16))) = { sizeof m, 0, tag, 12, (uint32_t)n * 4, a, b, c, 0 };
    int fd = open("/dev/vcio", O_RDWR); if (fd < 0) return 0;
    int r = ioctl(fd, _IOWR(100, 0, char *), m); close(fd);
    return r < 0 || m[1] != 0x80000000u ? 0 : m[5];
}
#define MEM_GET    0x3000c
#define MEM_LOCK   0x3000d
#define MEM_FREE   0x3000f
// The 4 KB from it, asked for once after the Pi starts and never given back. The file is in memory, so it goes with a restart, as the 4 KB do.
// Asking again after some ten minutes without has stopped the firmware for good, about every other time: docs/status.md.
static uint32_t firmware_page(uint32_t flags) {
    static const char kept[] = "/run/glide-smi"; unsigned at = 0;
    FILE *f = fopen(kept, "r"); if (f) { if (fscanf(f, "%x", &at) != 1 || at & 4095) at = 0; fclose(f); }
    if (at) return at;
    uint32_t h = firmware(MEM_GET, 3, 4096, 4096, flags); if (!h) return 0;
    if (!(at = firmware(MEM_LOCK, 1, h, 0, 0))) { firmware(MEM_FREE, 1, h, 0, 0); return 0; }
    if ((f = fopen(kept, "w"))) { fprintf(f, "%x\n", at); fclose(f); }
    return at;
}
// A DMA channel that Linux may use, but does not.
static int free_channel(void) {
    uint8_t m[4]; FILE *f = fopen("/proc/device-tree/soc/dma-controller@7e007000/brcm,dma-channel-mask", "rb"); if (!f) return -1;
    bool got = fread(m, 1, 4, f) == 4; fclose(f); if (!got) return -1;
    uint32_t mask = (uint32_t)m[0] << 24 | (uint32_t)m[1] << 16 | (uint32_t)m[2] << 8 | m[3];
    for (int c = 14, at = __builtin_popcount(mask & 0x7fff) - 1; c >= 0; c--) {
        if (!(mask >> c & 1)) continue;
        char name[64]; int used = 1; snprintf(name, sizeof name, "/sys/class/dma/dma0chan%d/in_use", at--);
        if ((f = fopen(name, "r"))) { if (fscanf(f, "%d", &used) != 1) used = 1; fclose(f); }
        if (!used) return c;
    }
    return -1;
}
static void step(int i, uint32_t info, uint32_t from, uint32_t to, uint32_t bytes) {
    volatile step_t *s = &shared->step[i];
    s->info = info | 1u << 3; s->from = from; s->to = to; s->bytes = bytes; s->stride = 0;     // bit 3: each write arrives before the next step
    s->next = i == 6 ? 0 : shared_bus + (uint32_t)(i + 1) * sizeof(step_t);
}
#define AT(what) (shared_bus + (uint32_t)offsetof(shared_t, what))
bool smi_open(void) {
    uint8_t r[8] = { 0 }; FILE *f = fopen("/proc/device-tree/soc/ranges", "rb"); if (!f) return false;
    bool got = fread(r, 1, sizeof r, f) == sizeof r; fclose(f);
    uint32_t base = (uint32_t)r[4] << 24 | (uint32_t)r[5] << 16 | (uint32_t)r[6] << 8 | r[7];
    if (!got || (base != 0x20000000 && base != 0x3f000000)) return false;      // later Pis have other clocks
    int c = free_channel(), fd = open("/dev/mem", O_RDWR | O_SYNC); if (fd < 0) return false;
    if (c < 0) { close(fd); return false; }
    volatile uint32_t *s = map(fd, base + 0x600000), *k = map(fd, base + 0x1010b0), *d = map(fd, base + 0x7000 + (uint32_t)c * 0x100);
    shared = NULL;
    if ((shared_bus = firmware_page(base == 0x20000000 ? 0xc : 4))) shared = map(fd, shared_bus & 0x3fffffff);
    close(fd);
    if (!s || !k || !d || !shared || d[0] & 1) return false;
    k[0] = CLOCK | 1 << 5; usleep(100);           // stop it, then PLLD / 4
    k[1] = CLOCK | 4 << 12; usleep(10); k[0] = CLOCK | 6; usleep(10); k[0] = CLOCK | 6 | 1 << 4; usleep(100);
    s[S_CS] = 0; s[S_A] = 0; s[S_CS] = 1u << 25 | 1u << 13;                    // and forget old errors
    s[S_DC] = 1u << 28 | 16u << 18 | 4u << 6;     // call the DMA when there are four dwords
    smi = s; smi_clock = k; dma = d; smi_byte = 0;
    gpio_bus(false);
    shared->start = S_PACK | S_START | S_ENABLE;
    shared->back[0] = (gpio_regs[0] & ~(7u << 18 | 077u << 24)) | 1u << 18;    // SOE# is pin 6, D0-1 are 8-9
    shared->back[1] = gpio_regs[1] & ~0777777u;                                // D2-7 are 10-15
    shared->mine[0] = (shared->back[0] & ~(7u << 18)) | 5u << 18 | 055u << 24;
    shared->mine[1] = shared->back[1] | 0555555u;
    const uint32_t two = 1u << 8 | 1u << 4;       // both addresses go up
    step(0, 0, AT(start), BUS_SMI + S_CS * 4, 4);
    step(1, two, AT(mine), BUS_GPIO, 8);
    step(2, 1u << 4, BUS_SMI + S_L * 4, AT(done), 32);                         // in time? And eight times, as a change of speed too soon can cost a byte
    step(3, 0, AT(fast), BUS_SMI + S_DSR0 * 4, 4);
    step(4, 1u << 4 | 1u << 10 | 4u << 16, BUS_SMI + S_D * 4, AT(data), BYTES + 32);              // when SMI calls, which is number 4
    step(5, 0, BUS_SMI + S_CS * 4, AT(state), 4); // did it have to stop?
    step(6, two, AT(back), BUS_GPIO, 8);
    return true;
}
void smi_close(void) {
    if (!smi) return;
    dma[0] = 1u << 31; usleep(10);
    smi[S_CS] = 0; smi[S_DC] = 0; smi = NULL;
    gpio_set(P_SOE); mode(P_SOE, 1); gpio_bus(false);
    smi_clock[0] = CLOCK | 1 << 5;
    munmap((void *)shared, 4096); shared = NULL;
}
// One block of 128 dwords. SOE# is low for half of a byte's time. SMI takes the byte at the end of that, so the card has the rest to change it.
bool smi_read(uint32_t *b, int ns) {
    if (ns != smi_byte) { uint32_t low = (uint32_t)(ns / TICK / 2); shared->fast = 1u << 24 | ((uint32_t)(ns / TICK) - low - 1) << 16 | low; smi_byte = ns; }
    uint8_t first = (uint8_t)(gpio_lev() >> P_D0);
    late = false;
    smi[S_DSR0] = SLOW; smi[S_L] = ALL;
    smi[S_CS] = S_PACK | S_CLEAR | S_ENABLE;
    for (int i = 0; i < 100 && smi[S_CS] & S_HAS; i++) (void)smi[S_D];      // the end of the last one can arrive late
    __sync_synchronize();
    dma[1] = shared_bus; dma[0] = 1u << 28 | 15u << 20 | 15u << 16 | 7;      // first in the queue for the bus, forget the last end, go
    int i = 0; while (dma[0] & 1 && ++i < 100000) {}
    if (i == 100000) {
        dma[0] = 1u << 31; gpio_regs[0] = shared->back[0]; gpio_regs[1] = shared->back[1];
        __sync_synchronize(); smi[S_CS] = 0; return false;
    }
    __sync_synchronize();
    smi[S_CS] = 0;
    for (i = 0; i < 100 && smi[S_CS] & S_ACTIVE; i++) {}
    for (i = 0; i < BYTES / 32 + 1; i++) {
        eight_t e = ((const eight_t *)shared->data)[i];
        for (int k = 0; k < 8; k++) block[i * 8 + k] = (e.w[k] & 0x00ff00ff) << 8 | (e.w[k] >> 8 & 0x00ff00ff);      // it packs them in pairs, the first one higher
    }
    block[0] = (block[0] & ~255u) | first;
    memcpy(b, block, BYTES);
    if (shared->state & S_FULL) return false;
    late = shared->done[0];                       // it counts bytes, once the first has begun
    return true;
}
// If the lines came to SMI late, the card missed the first pulses, and the bytes are that many places too far on.
bool smi_late(uint32_t *b, int places) {
    if (!late || places > 4) return false;
    memcpy((uint8_t *)b + 1, (uint8_t *)block + 1 + places, BYTES - 1);
    return true;
}

void gpio_close(void) {
    if (!gpio_regs) return;
    smi_close();
    gpio_clr(P_READY); gpio_clr(P_DACK); gpio_clr(P_SYNC); gpio_set(P_SOE); gpio_set(P_SWE);
    gpio_bus(false);
    usleep(1000);
    static const int pins[] = { P_READY, P_DACK, P_SYNC, P_SOE, P_SWE };
    for (unsigned i = 0; i < sizeof pins / sizeof *pins; i++) mode(pins[i], 0);
}
