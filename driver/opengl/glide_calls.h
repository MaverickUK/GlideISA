/* The Glide calls minigl.c makes. DOS: the addresses come from GLIDE2X.OVL at start-up. Windows: imported from glide2x.dll. */
#include "glide2x.h"
#ifdef __WATCOMC__
#define GC __stdcall
#else
#define GC
#endif
#define GLIDE_CALLS(X) \
 X(void, grGlideInit, (void)) X(void, grGlideShutdown, (void)) X(FxBool, grSstQueryHardware, (GrHwConfiguration *)) X(void, grSstSelect, (int)) \
 X(FxBool, grSstWinOpen, (u32, u32, u32, int, int, int, int)) X(void, grBufferClear, (u32, u8, u16)) X(void, grBufferSwap, (int)) \
 X(void, grDrawTriangle, (const GrVertex *, const GrVertex *, const GrVertex *)) X(void, grDrawPolygonVertexList, (int, const GrVertex *)) X(void, grDrawPolygon, (int, const int *, const GrVertex *)) \
 X(void, grColorCombine, (int, int, int, int, FxBool)) X(void, grAlphaCombine, (int, int, int, int, FxBool)) X(void, grConstantColorValue, (u32)) \
 X(void, grAlphaBlendFunction, (int, int, int, int)) X(void, grAlphaTestFunction, (int)) X(void, grAlphaTestReferenceValue, (u8)) \
 X(void, grDepthBufferMode, (int)) X(void, grDepthBufferFunction, (int)) X(void, grDepthMask, (FxBool)) X(void, grColorMask, (FxBool, FxBool)) X(void, grCullMode, (int)) \
 X(void, grClipWindow, (u32, u32, u32, u32)) X(void, grTexCombine, (int, int, int, int, int, FxBool, FxBool)) X(void, grHints, (int, u32)) \
 X(u32, grTexTextureMemRequired, (u32, GrTexInfo *)) X(u32, grTexMaxAddress, (int)) X(void, grTexSource, (int, u32, u32, GrTexInfo *)) \
 X(void, grTexDownloadMipMapLevel, (int, u32, int, int, int, int, u32, void *)) X(void, grTexDownloadMipMapLevelPartial, (int, u32, int, int, int, int, u32, void *, int, int)) \
 X(void, grRenderBuffer, (int)) X(void, grDepthBiasLevel, (s16)) X(void, grFogMode, (int)) X(void, grFogColorValue, (u32)) X(void, grFogTable, (const u8 *)) \
 X(void, guFogGenerateExp, (u8 *, float)) X(void, guFogGenerateExp2, (u8 *, float)) X(void, guFogGenerateLinear, (u8 *, float, float)) \
 X(void, grDrawPoint, (const GrVertex *)) X(void, grDrawLine, (const GrVertex *, const GrVertex *)) \
 X(void, grTexDownloadTable, (int, u32, void *)) X(void, grTexFilterMode, (int, int, int)) X(void, grTexClampMode, (int, int, int)) X(void, grTexMipMapMode, (int, int, FxBool))
#ifdef MGL_DLL
#define X(r, n, a) extern r __declspec(dllimport) GC n a;
GLIDE_CALLS(X)
#undef X
#define G(n) n
#elif defined __WATCOMC__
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
