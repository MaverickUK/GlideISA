#ifndef TOPICS_H
#define TOPICS_H
enum { T_PRESET, T_AA, T_SCALE, T_FILTER, T_SHARP, T_AUTH, T_COLOR, T_DITHER, T_OUT, T_NVIDIA, T_TBUF, T_BLUR, T_DOF, T_V5, T_LOOK, T_VIB, T_BLOOM, T_STYLE, T_GAMMA, T_STATS, TOPICS };
typedef struct { const char *title, *how, *history, *here; } topic_t;
extern const topic_t topics[TOPICS];
#endif
