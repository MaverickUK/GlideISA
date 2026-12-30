// Work whose result is known, to see whether the raised speed is right: three cores and the GPU, all at once, about 50 ms.
#include <GLES2/gl2.h>
#include <pthread.h>
#include <string.h>
#include "post.h"
#include "render.h"
#include "speed.h"
#define N 192
static uint32_t block[3][1 << 16];                       // 256 KB each: together more than the cache
static void *cpu(void *arg) {
    uint32_t *b = arg, h = 2166136261u; float f = 1.0f;
    for (int k = 0; k < 6; k++) for (unsigned i = 0; i < 1 << 16; i++) { b[i] = (k ? b[i] : i) * 2654435761u + h; h = (h ^ b[i]) * 16777619u; f = f * 0.999f + (float)(h >> 20) * 0.25f; }
    memcpy(b, &f, 4); b[1] = h; return NULL;
}
static uint32_t sum(uint32_t h, const void *p, size_t n) { const uint8_t *c = p; while (n--) h = (h ^ *c++) * 16777619u; return h; }
static const char vs[] = "attribute vec3 a_pos; varying highp vec2 v;\nvoid main() { v = a_pos.xy; gl_Position = vec4(a_pos.xy, 0.0, 1.0); }\n";
static const char fs[] = "precision highp float; varying highp vec2 v;\nvoid main() { vec2 z = v * 0.8; float s = 0.0; for (int i = 0; i < 12; i++) { z = vec2(z.x * z.x - z.y * z.y - 0.7, 2.0 * z.x * z.y + 0.27) * 0.9; s += fract(z.x * 3.1 + z.y); }\n gl_FragColor = vec4(fract(s), fract(z.x), fract(z.y), 1.0); }\n";
uint32_t speed_work(void) {
    static GLuint prog, tex, fbo; static uint32_t made; static uint8_t px[N * N * 4]; static const float q[4][3] = { { -1, -1, 0 }, { 1, -1, 0 }, { -1, 1, 0 }, { 1, 1, 0 } };
    static const GLenum flags[] = { GL_BLEND, GL_DEPTH_TEST, GL_SCISSOR_TEST, GL_CULL_FACE, GL_STENCIL_TEST, GL_DITHER }; GLboolean was[6], mask[4], on[4]; GLint f, p, buf, view[4], at, bound, a;
    pthread_t th[3]; int up = 0; uint32_t h = 2166136261u;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &f); glGetIntegerv(GL_CURRENT_PROGRAM, &p); glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &buf); glGetIntegerv(GL_VIEWPORT, view); glGetIntegerv(GL_ACTIVE_TEXTURE, &at); glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound); glGetBooleanv(GL_COLOR_WRITEMASK, mask);
    for (int i = 0; i < 6; i++) { was[i] = glIsEnabled(flags[i]); glDisable(flags[i]); }
    for (int i = 0; i < 4; i++) { glGetVertexAttribiv((GLuint)i, GL_VERTEX_ATTRIB_ARRAY_ENABLED, &a); on[i] = a != 0; if (i) glDisableVertexAttribArray((GLuint)i); }
    if (made != render_age()) {
        made = render_age(); prog = post_program(vs, fs); glGenTextures(1, &tex); glBindTexture(GL_TEXTURE_2D, tex); glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, N, N, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glGenFramebuffers(1, &fbo); glBindFramebuffer(GL_FRAMEBUFFER, fbo); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, fbo); glViewport(0, 0, N, N); glColorMask(1, 1, 1, 1); glUseProgram(prog); glBindBuffer(GL_ARRAY_BUFFER, 0); glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, q);
    glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT); glDrawArrays(GL_TRIANGLE_STRIP, 0, 4); glFlush();
    for (int i = 0; i < 3; i++) up += !pthread_create(&th[up], NULL, cpu, block[i]);
    glReadPixels(0, 0, N, N, GL_RGBA, GL_UNSIGNED_BYTE, px); for (int i = 0; i < up; i++) pthread_join(th[i], NULL);
    h = sum(sum(h, px, sizeof px), block, sizeof block);
    glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)f); glUseProgram((GLuint)p); glBindBuffer(GL_ARRAY_BUFFER, (GLuint)buf); glViewport(view[0], view[1], view[2], view[3]); glColorMask(mask[0], mask[1], mask[2], mask[3]);
    for (int i = 0; i < 6; i++) if (was[i]) glEnable(flags[i]);
    for (int i = 0; i < 4; i++) if (on[i]) glEnableVertexAttribArray((GLuint)i); else glDisableVertexAttribArray((GLuint)i);
    glActiveTexture((GLenum)at); glBindTexture(GL_TEXTURE_2D, (GLuint)bound); return h;
}
