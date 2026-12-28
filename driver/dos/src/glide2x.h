/* The Glide 2.x interface as DOS games see it: types, constants and structure layouts.
 * Written for this project. Only names, numbers and layouts are Glide's own. */
#ifndef GLIDE2X_H
#define GLIDE2X_H

#ifdef __WATCOMC__
#define GAPI __export __stdcall          /* exported as _NAME@bytes */
#else
#define GAPI
#endif

typedef unsigned char  u8;
typedef unsigned short u16;
typedef unsigned int   u32;
typedef signed short   s16;
typedef int            FxBool;

typedef struct { float sow, tow, oow; } GrTmuVertex;
typedef struct {
    float x, y, z, r, g, b, ooz, a, oow;  /* colours 0-255, ooz = 65535/z, oow = 1/w */
    GrTmuVertex tmuvtx[2];
} GrVertex;

typedef struct { int size; void *lfbPtr; u32 strideInBytes; int writeMode, origin; } GrLfbInfo_t;
typedef struct { int smallLod, largeLod, aspectRatio, format; void *data; } GrTexInfo;
typedef struct { char pad[312]; } GrState;

typedef struct { int tmuRev, tmuRam; } GrTMUConfig_t;
typedef struct { int fbRam, fbiRev, nTexelfx; FxBool sliDetect; GrTMUConfig_t tmu[2]; } GrVoodooConfig_t;
typedef struct { int fbRam, nTexelfx; GrTMUConfig_t tmu; } GrSst96Config_t;
typedef struct {
    int num_sst;
    struct { int type; union { GrVoodooConfig_t voodoo; GrSst96Config_t rush; } u; } sst[4];
} GrHwConfiguration;
typedef struct { u32 pixelsIn, chromaFail, zFuncFail, aFuncFail, pixelsOut; } GrSstPerfStats_t;

typedef struct { u8 y[16]; s16 i[4][3], q[4][3]; u32 packed[12]; } GuNccTable;
typedef struct {
    u32 width, height;
    int small_lod, large_lod, aspect_ratio, format;
    union { GuNccTable ncc; u32 palette[256]; } table;
    void *data;
    u32 mem_required;
} Gu3dfInfo;
typedef struct {
    int sst; FxBool valid; int width, height, aspect_ratio;
    void *data;
    int format, mipmap_mode, magfilter_mode, minfilter_mode, s_clamp_mode, t_clamp_mode;
    u32 tLOD, tTextureMode, lod_bias;
    int lod_min, lod_max, tmu;
    u32 odd_even_mask, tmu_base_address;
    FxBool trilinear;
    GuNccTable ncc_table;
} GrMipMapInfo;

typedef void (*GrErrorCallbackFnc_t)(const char *string, FxBool fatal);

/* What the driver itself needs to recognise. The numbers are Glide's. */
enum { FN_ZERO, FN_LOCAL, FN_LOCAL_ALPHA, FN_SCALE, FN_SCALE_ADD, FN_SCALE_ADD_A, FN_SCALE_SUB, FN_BLEND, FN_BLEND_A, FN_BLEND_LOCAL };
enum { FAC_NONE = 0, FAC_LOCAL = 1, FAC_OTHER_A = 2, FAC_LOCAL_A = 3, FAC_TEX_A = 4, FAC_TEX_RGB = 5, FAC_ONE = 8 };
enum { ITERATED = 0, CONSTANT = 1 };                          /* local */
enum { OTHER_ITERATED, OTHER_TEXTURE, OTHER_CONSTANT };
enum { DEPTH_OFF, DEPTH_Z, DEPTH_W, DEPTH_Z_BIAS, DEPTH_W_BIAS };
enum { BUF_FRONT, BUF_BACK, BUF_AUX };
enum { FMT_YIQ = 1, FMT_P8 = 5, FMT_AYIQ = 9, FMT_AP88 = 14 };
enum { TAB_NCC0, TAB_NCC1, TAB_PALETTE };
enum { LFB_565, LFB_555, LFB_1555, LFB_888 = 4, LFB_8888 = 5, LFB_565_Z = 12, LFB_555_Z, LFB_1555_Z, LFB_ZA16, LFB_ANY = 0xff };
#define CMP_ALWAYS 7
#define NULL_MIPMAP ((u32)-1)
#define HINT_W_DIFF_TMU0 2u
#define HINT_W_DIFF_TMU1 8u
#define HINT_ST_DIFF_TMU1 16u
#endif
