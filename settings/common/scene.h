/* The preview: a small ray-traced scene that goes through the same steps as the picture on the card, so each setting can be seen without one.
 * It works a row at a time, so that a slow PC stays usable. C89 and floating point; a coprocessor helps a lot. */
#ifndef SCENE_H
#define SCENE_H
#define SCENE_W 224
#define SCENE_H_ 168
int  scene_open(void);                             /* takes about 400 KB. 0 = no memory */
void scene_set(unsigned long look, int gamma10);   /* GS_LOOK bits, and the brightness times ten (0 = the game's) */
void scene_step(void);                             /* on to the next moment */
/* Does one row's work. -1 = nothing left to do, -2 = busy, nothing to show yet, or the number of a row that is ready. */
int  scene_work(void);
const unsigned char *scene_row(int y);             /* R, G, B for each pixel */
int  scene_progress(void);                         /* 0 to 100 */
#endif
