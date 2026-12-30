/* The settings, their choices and names, and GLIDEISA.CFG. Shared by the DOS and the Windows program. C89, no dependencies but the C library. */
#ifndef MODEL_H
#define MODEL_H
enum { K_AUTH, K_AA, K_SCALE, K_FILTER, K_SHARP, K_COLOR, K_DITHER, K_OUT, K_BLUR, K_DOF, K_BLOOM, K_VIB, K_STYLE, K_GAMMA, K_STATS,
       K_PORT, K_BOARD, K_TMUS, K_WAIT, K_READBACK, K_LOG, K_INTRO, K_SPEED, K_GRAPHICS, KEYS };
#define K_LOOK_END K_GAMMA                       /* the ones before it make up a preset */
typedef struct { short v[KEYS]; } set_t;         /* each is the number of a choice, from 0 */
typedef struct { const char *shown, *saved; } choice_t;
typedef struct { const char *name, *key; int n; const choice_t *c; const char *help; } option_t;
extern const option_t options[KEYS];
extern const char *const speed_text[3][2];       /* about overclocking the Pi: a heading and what it says */
extern const short speed_zone[2][4];             /* the processor and the graphics, MHz: normal, where green ends, where yellow ends, the most */
const char *speed_risk(int key, int value, int *zone);                    /* in words. zone: 0 = normal, 1 = green, 2 = yellow, 3 = red */

enum { P_STANDARD, P_AUTHENTIC, P_ENHANCED, P_MAXIMUM, PRESETS };
enum { CARDS = 7 };
extern const char *const preset_names[PRESETS + 1], *const card_names[CARDS + 1];     /* the last one is "Custom" */
void set_default(set_t *s);
void set_change(set_t *s, int key, int value);   /* as the player does it: some take others with them */
int  set_locked(const set_t *s, int key);        /* why it cannot be changed: 0 = it can, 1 = Authentic, 2 = needs 16 bit, 3 = the board type */
void set_seen(const set_t *s, set_t *out);       /* with Authentic's locks applied */
void set_preset(set_t *s, int which);
void set_card(set_t *s, int which);
int  set_preset_of(const set_t *s);              /* PRESETS or CARDS if none fits */
int  set_card_of(const set_t *s);
unsigned long set_look(const set_t *s);          /* GS_LOOK bits, as the driver makes them */

#define CFG_MAX 1024                             /* the driver reads no more */
void cfg_read(const char *text, set_t *s);       /* defaults for whatever is not there */
int  cfg_write(const char *old, const set_t *s, char *out, int size);   /* keeps comments and lines it does not know. Length, or -1 = too long */
int  cfg_lines(const set_t *s, char lines[][20], int max);              /* just the settings that differ. How many */
#endif
