#include "gpio.h"
#include <fcntl.h>
#include <stdio.h>
#include <sys/mman.h>
#include <unistd.h>
volatile uint32_t *gpio_regs;
static void mode(int pin, int out) {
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
void gpio_close(void) {
    if (!gpio_regs) return;
    gpio_clr(P_READY); gpio_clr(P_DACK); gpio_clr(P_SYNC); gpio_set(P_SOE); gpio_set(P_SWE);
    gpio_bus(false);
    usleep(1000);
    static const int pins[] = { P_READY, P_DACK, P_SYNC, P_SOE, P_SWE };
    for (unsigned i = 0; i < sizeof pins / sizeof *pins; i++) mode(pins[i], 0);
}
