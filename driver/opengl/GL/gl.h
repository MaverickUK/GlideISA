/* The part of OpenGL 1.1 that minigl.c implements. */
#ifndef MINIGL_H
#define MINIGL_H
#ifndef APIENTRY
#ifdef MGL_DLL
#define APIENTRY __stdcall
#else
#define APIENTRY
#endif
#endif
typedef unsigned int GLenum, GLuint; typedef int GLint, GLsizei; typedef float GLfloat, GLclampf; typedef double GLdouble, GLclampd;
typedef unsigned char GLboolean, GLubyte; typedef unsigned short GLushort; typedef short GLshort; typedef signed char GLbyte; typedef unsigned int GLbitfield; typedef void GLvoid;
#define GL_FALSE 0
#define GL_TRUE 1
#define GL_POINTS 0
#define GL_LINES 1
#define GL_LINE_LOOP 2
#define GL_LINE_STRIP 3
#define GL_TRIANGLES 4
#define GL_TRIANGLE_STRIP 5
#define GL_TRIANGLE_FAN 6
#define GL_QUADS 7
#define GL_QUAD_STRIP 8
#define GL_POLYGON 9
#define GL_ZERO 0
#define GL_ONE 1
#define GL_SRC_COLOR 0x300
#define GL_ONE_MINUS_SRC_COLOR 0x301
#define GL_SRC_ALPHA 0x302
#define GL_ONE_MINUS_SRC_ALPHA 0x303
#define GL_NEVER 0x200
#define GL_LESS 0x201
#define GL_EQUAL 0x202
#define GL_LEQUAL 0x203
#define GL_GREATER 0x204
#define GL_NOTEQUAL 0x205
#define GL_GEQUAL 0x206
#define GL_ALWAYS 0x207
#define GL_DEPTH_BUFFER_BIT 0x100
#define GL_COLOR_BUFFER_BIT 0x4000
#define GL_FRONT 0x404
#define GL_BACK 0x405
#define GL_FRONT_AND_BACK 0x408
#define GL_CULL_FACE 0xB44
#define GL_DEPTH_TEST 0xB71
#define GL_ALPHA_TEST 0xBC0
#define GL_BLEND 0xBE2
#define GL_ADD 0x104
#define GL_TEXTURE_2D 0xDE1
#define GL_MODELVIEW_MATRIX 0xBA6
#define GL_PERSPECTIVE_CORRECTION_HINT 0xC50
#define GL_FASTEST 0x1101
#define GL_NICEST 0x1102
#define GL_UNSIGNED_BYTE 0x1401
#define GL_FLOAT 0x1406
#define GL_COLOR_INDEX 0x1900
#define GL_RGB 0x1907
#define GL_RGBA 0x1908
#define GL_LUMINANCE 0x1909
#define GL_INTENSITY 0x8049
#define GL_ALPHA 0x1906
#define GL_RGBA4 0x8056
#define GL_MODELVIEW 0x1700
#define GL_PROJECTION 0x1701
#define GL_FILL 0x1B02
#define GL_LINE 0x1B01
#define GL_FLAT 0x1D00
#define GL_SMOOTH 0x1D01
#define GL_VENDOR 0x1F00
#define GL_RENDERER 0x1F01
#define GL_VERSION 0x1F02
#define GL_EXTENSIONS 0x1F03
#define GL_MODULATE 0x2100
#define GL_DECAL 0x2101
#define GL_REPLACE 0x1E01
#define GL_TEXTURE_ENV_MODE 0x2200
#define GL_TEXTURE_ENV 0x2300
#define GL_NEAREST 0x2600
#define GL_LINEAR 0x2601
#define GL_NEAREST_MIPMAP_NEAREST 0x2700
#define GL_LINEAR_MIPMAP_NEAREST 0x2701
#define GL_NEAREST_MIPMAP_LINEAR 0x2702
#define GL_LINEAR_MIPMAP_LINEAR 0x2703
#define GL_TEXTURE_MAG_FILTER 0x2800
#define GL_TEXTURE_MIN_FILTER 0x2801
#define GL_TEXTURE_WRAP_S 0x2802
#define GL_TEXTURE_WRAP_T 0x2803
#define GL_CLAMP 0x2900
#define GL_REPEAT 0x2901
#define GL_FOG 0xB60
#define GL_FOG_MODE 0xB65
#define GL_FOG_COLOR 0xB66
#define GL_FOG_END 0xB64
#define GL_FOG_START 0xB63
#define GL_FOG_DENSITY 0xB62
#define GL_EXP 0x800
#define GL_EXP2 0x801
#define GL_FRONT_LEFT 0x400
#define GL_DST_ALPHA 0x304
#define GL_DST_COLOR 0x306
#define GL_ONE_MINUS_DST_COLOR 0x307
#define GL_SCISSOR_TEST 0xC11
#define GL_POLYGON_OFFSET_FILL 0x8037
#define GL_PROJECTION_MATRIX 0xBA7
#define GL_MAX_TEXTURE_SIZE 0xD33
#define GL_VIEWPORT 0xBA2
#define GL_UNPACK_ALIGNMENT 0xCF5
#define GL_UNPACK_ROW_LENGTH 0xCF2
#define GL_UNSIGNED_SHORT 0x1403
#define GL_UNSIGNED_INT 0x1405
#define GL_LUMINANCE_ALPHA 0x190A
#define GL_VERTEX_ARRAY 0x8074
#define GL_COLOR_ARRAY 0x8076
#define GL_TEXTURE_COORD_ARRAY 0x8078
#define GL_SHARED_TEXTURE_PALETTE_EXT 0x81FB
void APIENTRY glAlphaFunc(GLenum f, GLclampf r); void APIENTRY glBegin(GLenum m); void APIENTRY glEnd(void); void APIENTRY glBindTexture(GLenum t, GLuint n);
void APIENTRY glBlendFunc(GLenum s, GLenum d); void APIENTRY glClear(GLbitfield m); void APIENTRY glClearColor(GLclampf r, GLclampf g, GLclampf b, GLclampf a);
void APIENTRY glColor3f(GLfloat r, GLfloat g, GLfloat b); void APIENTRY glColor4f(GLfloat r, GLfloat g, GLfloat b, GLfloat a); void APIENTRY glColor4fv(const GLfloat *v); void APIENTRY glColor3ubv(const GLubyte *v);
void APIENTRY glCullFace(GLenum f); void APIENTRY glDepthFunc(GLenum f); void APIENTRY glDepthMask(GLboolean m); void APIENTRY glDepthRange(GLclampd n, GLclampd f);
void APIENTRY glDisable(GLenum c); void APIENTRY glEnable(GLenum c); void APIENTRY glDrawBuffer(GLenum b); void APIENTRY glReadBuffer(GLenum b); void APIENTRY glFinish(void); void APIENTRY glFlush(void);
void APIENTRY glFrustum(GLdouble l, GLdouble r, GLdouble b, GLdouble t, GLdouble n, GLdouble f); void APIENTRY glOrtho(GLdouble l, GLdouble r, GLdouble b, GLdouble t, GLdouble n, GLdouble f);
void APIENTRY glGetFloatv(GLenum p, GLfloat *v); const GLubyte *APIENTRY glGetString(GLenum n); void APIENTRY glHint(GLenum t, GLenum m);
void APIENTRY glLoadIdentity(void); void APIENTRY glLoadMatrixf(const GLfloat *m); void APIENTRY glMatrixMode(GLenum m); void APIENTRY glPopMatrix(void); void APIENTRY glPushMatrix(void);
void APIENTRY glPolygonMode(GLenum f, GLenum m); void APIENTRY glReadPixels(GLint x, GLint y, GLsizei w, GLsizei h, GLenum f, GLenum t, GLvoid *p);
void APIENTRY glRotatef(GLfloat a, GLfloat x, GLfloat y, GLfloat z); void APIENTRY glScalef(GLfloat x, GLfloat y, GLfloat z); void APIENTRY glTranslatef(GLfloat x, GLfloat y, GLfloat z);
void APIENTRY glShadeModel(GLenum m); void APIENTRY glTexCoord2f(GLfloat s, GLfloat t); void APIENTRY glTexCoord2fv(const GLfloat *v); void APIENTRY glTexEnvf(GLenum t, GLenum p, GLfloat v);
void APIENTRY glTexImage2D(GLenum t, GLint l, GLint i, GLsizei w, GLsizei h, GLint b, GLenum f, GLenum ty, const GLvoid *p);
void APIENTRY glTexSubImage2D(GLenum t, GLint l, GLint x, GLint y, GLsizei w, GLsizei h, GLenum f, GLenum ty, const GLvoid *p);
void APIENTRY glTexParameterf(GLenum t, GLenum p, GLfloat v); void APIENTRY glVertex2f(GLfloat x, GLfloat y); void APIENTRY glVertex3f(GLfloat x, GLfloat y, GLfloat z); void APIENTRY glVertex3fv(const GLfloat *v);
void APIENTRY glViewport(GLint x, GLint y, GLsizei w, GLsizei h); void APIENTRY glFogi(GLenum p, GLint v); void APIENTRY glFogf(GLenum p, GLfloat v); void APIENTRY glFogfv(GLenum p, const GLfloat *v);
void APIENTRY glVertex2fv(const GLfloat *v); void APIENTRY glVertex3d(GLdouble x, GLdouble y, GLdouble z); void APIENTRY glVertex2i(GLint x, GLint y);
void APIENTRY glColor3fv(const GLfloat *v); void APIENTRY glColor4ub(GLubyte r, GLubyte g, GLubyte b, GLubyte a); void APIENTRY glColor3ub(GLubyte r, GLubyte g, GLubyte b); void APIENTRY glColor4ubv(const GLubyte *v);
void APIENTRY glTexParameteri(GLenum t, GLenum p, GLint v); void APIENTRY glTexParameterfv(GLenum t, GLenum p, const GLfloat *v); void APIENTRY glTexEnvi(GLenum t, GLenum p, GLint v);
void APIENTRY glGenTextures(GLsizei n, GLuint *t); void APIENTRY glDeleteTextures(GLsizei n, const GLuint *t); GLboolean APIENTRY glIsTexture(GLuint t);
GLenum APIENTRY glGetError(void); void APIENTRY glGetIntegerv(GLenum p, GLint *v); GLboolean APIENTRY glIsEnabled(GLenum c); void APIENTRY glPixelStorei(GLenum p, GLint v);
void APIENTRY glScissor(GLint x, GLint y, GLsizei w, GLsizei h); void APIENTRY glPolygonOffset(GLfloat f, GLfloat u); void APIENTRY glPointSize(GLfloat s); void APIENTRY glLineWidth(GLfloat w);
void APIENTRY glMultMatrixf(const GLfloat *m); void APIENTRY glLoadMatrixd(const GLdouble *m); void APIENTRY glClearDepth(GLclampd d); void APIENTRY glColorMask(GLboolean r, GLboolean g, GLboolean b, GLboolean a);
void APIENTRY glVertexPointer(GLint n, GLenum t, GLsizei s, const GLvoid *p); void APIENTRY glColorPointer(GLint n, GLenum t, GLsizei s, const GLvoid *p); void APIENTRY glTexCoordPointer(GLint n, GLenum t, GLsizei s, const GLvoid *p);
void APIENTRY glEnableClientState(GLenum a); void APIENTRY glDisableClientState(GLenum a); void APIENTRY glArrayElement(GLint i);
void APIENTRY glDrawArrays(GLenum m, GLint f, GLsizei n); void APIENTRY glDrawElements(GLenum m, GLsizei n, GLenum t, const GLvoid *i);
void APIENTRY glSelectTextureSGIS(GLenum t); void APIENTRY glMTexCoord2fSGIS(GLenum t, GLfloat a, GLfloat b); void APIENTRY glActiveTextureARB(GLenum t); void APIENTRY glClientActiveTextureARB(GLenum t);
void APIENTRY glMultiTexCoord2fARB(GLenum t, GLfloat a, GLfloat b); void APIENTRY glMultiTexCoord2fvARB(GLenum t, const GLfloat *v);
void APIENTRY glLockArraysEXT(GLint f, GLsizei n); void APIENTRY glUnlockArraysEXT(void);
void APIENTRY glColorTableEXT(GLenum t, GLenum i, GLsizei n, GLenum f, GLenum ty, const GLvoid *p); void APIENTRY gl3DfxSetPaletteEXT(const GLuint *p);
/* ours */
int  mgl_open(int w, int h);                 /* the size of the game's window; the picture is the nearest size the card has */
 void mgl_close(void); void mgl_swap(int interval); void mgl_palette(const unsigned char *rgb);
#endif
