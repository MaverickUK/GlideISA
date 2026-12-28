/* life.exe [hold]: opens the card, shows five frames and quits WITHOUT closing Glide, as badly behaved games do. */
#include <windows.h>
#include <stdio.h>
void __stdcall grGlideInit(void); int __stdcall grSstQueryHardware(int *); int __stdcall grSstWinOpen(int, int, int, int, int, int, int);
void __stdcall grBufferClear(int, int, int); void __stdcall grBufferSwap(int);
int main(int argc, char **argv) {
    int c[64], i; (void)argv;
    grGlideInit();
    if (!grSstQueryHardware(c)) { puts("no card"); return 0; }
    if (!grSstWinOpen(0, 7, 0, 0, 0, 2, 1)) { puts("not opened"); return 0; }
    for (i = 0; i < 5; i++) { grBufferClear(0xff, 0, 0); grBufferSwap(1); }
    if (argc > 1) Sleep(4000);
    puts("opened"); return 0;
}
