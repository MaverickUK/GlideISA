/* The Glide calls minigl.c makes. The addresses come from GLIDE2X.OVL at start-up, or from a PC build of the driver. */
#include "../../../driver/dos/src/glide2x.h"
#ifdef __WATCOMC__
#define GC __stdcall
#else
#define GC
#endif
#define GLIDE_CALLS(X) \
 X(void, grGlideInit, (void)) X(void, grGlideShutdown, (void)) X(FxBool, grSstQueryHardware, (GrHwConfiguration *)) X(void, grSstSelect, (int)) \
 X(FxBool, grSstWinOpen, (u32, u32, u32, int, int, int, int)) X(void, grBufferClear, (u32, u8, u16)) X(void, grBufferSwap, (int)) \
 X(void, grDrawTriangle, (const GrVertex *, const GrVertex *, const GrVertex *)) X(void, grDrawPolygonVertexList, (int, const GrVertex *)) \
 X(void, grColorCombine, (int, int, int, int, FxBool)) X(void, grAlphaCombine, (int, int, int, int, FxBool)) X(void, grConstantColorValue, (u32)) \
 X(void, grAlphaBlendFunction, (int, int, int, int)) X(void, grAlphaTestFunction, (int)) X(void, grAlphaTestReferenceValue, (u8)) \
 X(void, grDepthBufferMode, (int)) X(void, grDepthBufferFunction, (int)) X(void, grDepthMask, (FxBool)) X(void, grColorMask, (FxBool, FxBool)) X(void, grCullMode, (int)) \
 X(void, grClipWindow, (u32, u32, u32, u32)) X(void, guTexCombineFunction, (int, int)) \
 X(u32, grTexTextureMemRequired, (u32, GrTexInfo *)) X(u32, grTexMaxAddress, (int)) X(void, grTexSource, (int, u32, u32, GrTexInfo *)) \
 X(void, grTexDownloadMipMapLevel, (int, u32, int, int, int, int, u32, void *)) X(void, grTexDownloadMipMapLevelPartial, (int, u32, int, int, int, int, u32, void *, int, int)) \
 X(void, grTexDownloadTable, (int, u32, void *)) X(void, grTexFilterMode, (int, int, int)) X(void, grTexClampMode, (int, int, int)) X(void, grTexMipMapMode, (int, int, FxBool))
#ifdef __WATCOMC__
#define X(r, n, a) typedef r (GC *n##_t) a; extern n##_t p_##n;
GLIDE_CALLS(X)
#undef X
#define G(n) p_##n
#else
#define X(r, n, a) extern r n a;
GLIDE_CALLS(X)
#undef X
#define G(n) n
#endif
