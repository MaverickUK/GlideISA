/* WAITER.EXE: runs test disks one after another, so that nobody has to sit at the PC. For DOS, from drive A:.
 * Every few seconds it looks for A:JOB.TXT. If its first line is not the last one it ran, it runs A:JOB.BAT, and then writes that line to A:DONE.TXT.
 * A drive that is empty or changing its disk is no error, just not ready. Esc stops it. */
#include <conio.h>
#include <dos.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define LINE 60
static char last[LINE], now[LINE];
/* What DOS would ask with "Abort, Retry, Fail?" */
static int __far failed(unsigned deverr, unsigned err, unsigned __far *dev) { (void)deverr; (void)err; (void)dev; return _HARDERR_FAIL; }
static int first_line(const char *name, char *to) {
    FILE *f = fopen(name, "r"); int n;
    if (!f) return 0;
    to[0] = 0; if (!fgets(to, LINE, f)) to[0] = 0;
    fclose(f); n = (int)strlen(to); while (n && (to[n - 1] == '\n' || to[n - 1] == '\r')) to[--n] = 0;
    return n;
}
/* Seconds by the clock. 1 = Esc */
static int wait(int seconds) {
    struct dostime_t t; int was; long spins = 0;
    _dos_gettime(&t); was = t.second;
    while (seconds) {
        if (kbhit() && getch() == 27) return 1;
        _dos_gettime(&t); if (t.second != was) { was = t.second; seconds--; spins = 0; }
        if (++spins > 3000000L) return 1;                        /* the clock stands still */
    }
    return 0;
}
int main(void) {
    FILE *f;
    _harderr(failed);
    printf("Waiting for test disks in drive A:. Esc stops.\n");
    for (;;) {
        if (first_line("A:\\JOB.TXT", now) && strcmp(now, last)) {
            char done[LINE];
            strcpy(last, now);
            if (!(first_line("A:\\DONE.TXT", done) && !strcmp(done, now))) {
                printf("\n--- %s ---\n", now);
                system("A:\\JOB.BAT");
                _harderr(failed);
                if ((f = fopen("A:\\DONE.TXT", "w")) != NULL) { fprintf(f, "%s\n", now); fclose(f); printf("--- done: %s. Waiting for the next. Esc stops ---\n", now); }
                else printf("Could not write to the disk\n");
            }
        }
        if (wait(8)) break;
    }
    return 0;
}
