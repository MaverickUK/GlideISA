/* Shared between the driver's own files. */
#ifndef DRV_H
#define DRV_H
#include "glide2x.h"
#include "glide_stream.h"
#include "hw.h"

#define DRIVER_VERSION "Glide ISA 0.21"
#define MAX_W 1024
#define MAX_H 768

/* Everything grGlideGetState has to bring back. Must fit GrState. */
typedef struct {
    u32 reg[GS_REGS];
    float delta0[3];
    int delta0_on, color_format, hints, ncc_sel[2], mm_current[2], lfb_format;
    float lod_bias;
} state_t;

typedef struct {
    int found, open, w, h, to_front;
    state_t s;
    u32 dirty;                 /* registers that may differ from the Pi's */
    u32 need;                  /* GS_V_* attributes the current state uses, and the two below */
    u32 tris_in, tris_out;
    u32 frames;
    int looks;                 /* see unseen() */
} drv_t;
#define NEED_UNIT1 0x100u         /* texture unit 1 is in use */
#define NEED_ST1   0x200u         /* and has an s and t of its own */
#define NEED_FOGW  0x400u         /* fog or depth uses a 1/w that is not the texture's */
#define NEED_FROMW 0x800u         /* fog's 1/w and 1/z are sent as following from 1/w (GS_K_FROMW) */
#define DIRTY_TABLES 0x80000000u  /* in drv.dirty: a palette or NCC table */
extern drv_t drv;

/* stream.c: commands into the staging buffer and out of the port */
u32 *cmd_begin(int op, int flags, u32 len);          /* room for a whole small command */
void cmd_bulk(int op, int flags, const u32 *head, u32 nhead, u32 ndata); /* the data follows with out_data */
void out_data(const void *p, u32 dwords);
void out_flush(void);
void stream_start(void);
void sent_all(void);                                  /* the Pi knows nothing: send every register */
int  stream_dead(void);
u32  elapsed(u32 since);                              /* seconds */
int  stream_busy(void);
u32  stream_sent(void);
u32  swaps_waiting(void);
void swap_sent(void);
void wait_idle(void);
int  back_works(void);                                /* the card can send the picture back */
int  back_take(u16 *d, u32 n);                        /* the next n pixels of it. 0 = they never came, and none ever will */

/* draw.c */
void prim_close(void);
void state_flush(void);
void settings_use(u32 nr);                            /* GS_USE, or its short form */
void set_reg(int r, u32 v);
void looks_again(void);                               /* at the start of a frame */
void state_changed(void);                             /* after replacing drv.s */
u32  to_argb(u32 c);

/* tex.c, lfb.c, gu.c */
void tex_reset(void);
void tex_flush(void);                                 /* palette or NCC table, if the texture uses one */
u32  tex_level_offset(int large, int lod, int aspect, int format);
u32  tex_mem(int small_lod, int large, int aspect, int format, u32 even_odd);
void tex_set_ncc(int tmu, const u32 *packed);
void lfb_reset(void);
void lfb_push(void);
#define HINT_COPY 0x49534143u                         /* grHints with this: the address of lfb_copy's numbers */
void lfb_copy(const u32 *from_x_y_w_h_to);
void lfb_changed(int buffer);                         /* something is drawn to it */
void lfb_swapped(void);
extern int lfb_region_pipe;
typedef struct { u32 reads, pixels; } back_stat_t;    /* what games read back */
extern back_stat_t back_stat;
void gutex_reset(void);

typedef union { u32 u; float f; } bits_t;
#endif
