/* scene_shot OUT.ppm LOOK [GAMMA10]: the preview, for looking at and comparing. */
#include <stdio.h>
#include <stdlib.h>
#include "scene.h"
int main(int c, char **v) { FILE *f; int y; if (c < 3 || !scene_open()) return 1; scene_set(strtoul(v[2], 0, 0), c > 3 ? atoi(v[3]) : 0); while (scene_work() != -1) {}
    if (!(f = fopen(v[1], "wb"))) return 1; fprintf(f, "P6\n%d %d\n255\n", SCENE_W, SCENE_H_); for (y = 0; y < SCENE_H_; y++) fwrite(scene_row(y), 3, SCENE_W, f); return fclose(f); }
