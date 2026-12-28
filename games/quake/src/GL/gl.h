/* The part of OpenGL 1.1 that GLQuake uses, as implemented by minigl.c. */
#ifndef MINIGL_H
#define MINIGL_H
#ifndef APIENTRY
#define APIENTRY
#endif
typedef unsigned int GLenum, GLuint; typedef int GLint, GLsizei; typedef float GLfloat, GLclampf; typedef double GLdouble, GLclampd;
typedef unsigned char GLboolean, GLubyte; typedef unsigned int GLbitfield; typedef void GLvoid;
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
void glAlphaFunc(GLenum f, GLclampf r); void glBegin(GLenum m); void glEnd(void); void glBindTexture(GLenum t, GLuint n);
void glBlendFunc(GLenum s, GLenum d); void glClear(GLbitfield m); void glClearColor(GLclampf r, GLclampf g, GLclampf b, GLclampf a);
void glColor3f(GLfloat r, GLfloat g, GLfloat b); void glColor4f(GLfloat r, GLfloat g, GLfloat b, GLfloat a); void glColor4fv(const GLfloat *v); void glColor3ubv(const GLubyte *v);
void glCullFace(GLenum f); void glDepthFunc(GLenum f); void glDepthMask(GLboolean m); void glDepthRange(GLclampd n, GLclampd f);
void glDisable(GLenum c); void glEnable(GLenum c); void glDrawBuffer(GLenum b); void glReadBuffer(GLenum b); void glFinish(void); void glFlush(void);
void glFrustum(GLdouble l, GLdouble r, GLdouble b, GLdouble t, GLdouble n, GLdouble f); void glOrtho(GLdouble l, GLdouble r, GLdouble b, GLdouble t, GLdouble n, GLdouble f);
void glGetFloatv(GLenum p, GLfloat *v); const GLubyte *glGetString(GLenum n); void glHint(GLenum t, GLenum m);
void glLoadIdentity(void); void glLoadMatrixf(const GLfloat *m); void glMatrixMode(GLenum m); void glPopMatrix(void); void glPushMatrix(void);
void glPolygonMode(GLenum f, GLenum m); void glReadPixels(GLint x, GLint y, GLsizei w, GLsizei h, GLenum f, GLenum t, GLvoid *p);
void glRotatef(GLfloat a, GLfloat x, GLfloat y, GLfloat z); void glScalef(GLfloat x, GLfloat y, GLfloat z); void glTranslatef(GLfloat x, GLfloat y, GLfloat z);
void glShadeModel(GLenum m); void glTexCoord2f(GLfloat s, GLfloat t); void glTexCoord2fv(const GLfloat *v); void glTexEnvf(GLenum t, GLenum p, GLfloat v);
void glTexImage2D(GLenum t, GLint l, GLint i, GLsizei w, GLsizei h, GLint b, GLenum f, GLenum ty, const GLvoid *p);
void glTexSubImage2D(GLenum t, GLint l, GLint x, GLint y, GLsizei w, GLsizei h, GLenum f, GLenum ty, const GLvoid *p);
void glTexParameterf(GLenum t, GLenum p, GLfloat v); void glVertex2f(GLfloat x, GLfloat y); void glVertex3f(GLfloat x, GLfloat y, GLfloat z); void glVertex3fv(const GLfloat *v);
void glViewport(GLint x, GLint y, GLsizei w, GLsizei h); void glFogi(GLenum p, GLint v); void glFogf(GLenum p, GLfloat v); void glFogfv(GLenum p, const GLfloat *v);
/* ours */
int  mgl_open(int w, int h); void mgl_close(void); void mgl_swap(int interval); void mgl_palette(const unsigned char *rgb);
#endif
