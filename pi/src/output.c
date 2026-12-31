#include "output.h"
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2.h>
#include <errno.h>
#include <fcntl.h>
#include <gbm.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <drm_fourcc.h>
#include <xf86drm.h>
#include <xf86drmMode.h>

static EGLDisplay dpy; static EGLContext ctx; static EGLSurface surf = EGL_NO_SURFACE; static EGLConfig config;
int output_force_samples;

static bool make_context(EGLenum platform, void *native, EGLint surface_type, uint32_t visual, EGLConfig *out) {
    PFNEGLGETPLATFORMDISPLAYEXTPROC get = (PFNEGLGETPLATFORMDISPLAYEXTPROC)eglGetProcAddress("eglGetPlatformDisplayEXT");
    dpy = get ? get(platform, native, NULL) : EGL_NO_DISPLAY;
    if (dpy == EGL_NO_DISPLAY || !eglInitialize(dpy, NULL, NULL)) { fprintf(stderr, "EGL did not start\n"); return false; }
    eglBindAPI(EGL_OPENGL_ES_API);
    EGLint want[] = { EGL_SURFACE_TYPE, surface_type, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_NONE };
    EGLConfig all[64]; EGLint n = 0; bool ok = false;
    eglChooseConfig(dpy, want, all, 64, &n);
    for (int i = 0; i < n && !ok; i++) {
        EGLint id = 0; eglGetConfigAttrib(dpy, all[i], EGL_NATIVE_VISUAL_ID, &id);
        if (!visual || (uint32_t)id == visual) { *out = all[i]; ok = true; }
    }
    if (!ok) { fprintf(stderr, "no EGL config fits\n"); return false; }
    config = *out;
    static const EGLint attr[] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE };
    ctx = eglCreateContext(dpy, *out, EGL_NO_CONTEXT, attr);
    return ctx != EGL_NO_CONTEXT;
}

void *output_proc(const char *n) { return (void *)eglGetProcAddress(n); }

static int off_w, off_h;
static bool offscreen_fbo(unsigned *fbo) {
    GLuint t, f;
    glGenTextures(1, &t); glBindTexture(GL_TEXTURE_2D, t);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, off_w, off_h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glGenFramebuffers(1, &f); glBindFramebuffer(GL_FRAMEBUFFER, f);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t, 0);
    *fbo = f;
    return glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
}
bool offscreen_open(int w, int h, unsigned *fbo) {
    EGLConfig c;
    if (!make_context(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, EGL_PBUFFER_BIT, 0, &c)) return false;
    if (!eglMakeCurrent(dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, ctx)) { fprintf(stderr, "eglMakeCurrent failed\n"); return false; }
    off_w = w; off_h = h;
    return offscreen_fbo(fbo);
}

static bool desktop;                                     // the context is OpenGL, not OpenGL ES
static bool has(const char *ext) { const char *e = (const char *)glGetString(GL_EXTENSIONS); return e && strstr(e, ext); }
static bool four_samples(void) { GLint n = 0; while (glGetError()) {} glGetIntegerv(0x8D57 /* GL_MAX_SAMPLES */, &n); while (glGetError()) {} return n >= 4; }
static bool es_samples(void) { return !desktop && has("GL_EXT_multisampled_render_to_texture") && four_samples(); }
// Mesa's driver for the Pi's GPU has 4 samples only in desktop OpenGL 2.1, as renderbuffers. That can also run ES shaders.
static EGLContext try_desktop(void) {                    // current afterwards, if there is one
    EGLint bits = 0;
    if (!eglBindAPI(EGL_OPENGL_API)) return EGL_NO_CONTEXT;
    eglGetConfigAttrib(dpy, config, EGL_RENDERABLE_TYPE, &bits);
    EGLContext c = bits & EGL_OPENGL_BIT ? eglCreateContext(dpy, config, EGL_NO_CONTEXT, NULL) : EGL_NO_CONTEXT;
    if (c != EGL_NO_CONTEXT && eglMakeCurrent(dpy, surf, surf, c) && has("GL_ARB_ES2_compatibility") && has("GL_EXT_framebuffer_multisample") && has("GL_EXT_framebuffer_blit") && four_samples()) return c;
    if (c != EGL_NO_CONTEXT) eglDestroyContext(dpy, c);
    eglBindAPI(EGL_OPENGL_ES_API); eglMakeCurrent(dpy, surf, surf, ctx);
    return EGL_NO_CONTEXT;
}
bool output_can_sample(int way) {
    if (way == 1) return es_samples();
    if (desktop) return true;
    EGLContext c = try_desktop(); if (c == EGL_NO_CONTEXT) return false;
    eglDestroyContext(dpy, c); eglBindAPI(EGL_OPENGL_ES_API); eglMakeCurrent(dpy, surf, surf, ctx);
    return true;
}
bool output_desktop(void) { return desktop; }
bool output_go_desktop(unsigned *fbo) {
    EGLContext c = try_desktop(); if (c == EGL_NO_CONTEXT) return false;
    eglDestroyContext(dpy, ctx); ctx = c; desktop = true;
    if (surf == EGL_NO_SURFACE && !offscreen_fbo(fbo)) fprintf(stderr, "no off-screen picture in the new context\n");
    return true;
}
int output_samples(bool *new_context, unsigned *fbo) {
    *new_context = false;
    if (output_force_samples < 0) return 0;
    if (output_force_samples != 2 && es_samples()) return 1;
    if (output_force_samples == 1) return 0;
    if (desktop) return 2;
    *new_context = output_go_desktop(fbo);
    return *new_context ? 2 : 0;
}

// ---------------------------------------------------------------- HDMI through KMS
static int fd = -1;
static uint32_t conn_id, crtc_id;
static unsigned crtc_index;
static drmModeModeInfo mode;
static drmModeCrtc *saved;
static struct gbm_device *gbm; static struct gbm_surface *gs;
static struct gbm_bo *shown, *next;
static bool flip_pending, first = true;
static struct gbm_surface *old_gs; static EGLSurface old_surf; static struct gbm_bo *old_shown;      // from before kms_size()

static bool find_output(int want_w, int want_h) {
    drmModeRes *res = drmModeGetResources(fd);
    if (!res) return false;
    bool ok = false;
    for (int i = 0; i < res->count_connectors && !ok; i++) {
        drmModeConnector *c = drmModeGetConnector(fd, res->connectors[i]);
        if (!c) continue;
        if (c->connection == DRM_MODE_CONNECTED && c->count_modes) {
            // 640x480 leaves the scaling to the monitor, which costs the Pi least.
            static const int sizes[][2] = { { 640, 480 }, { 800, 600 }, { 1024, 768 }, { 1280, 720 } };
            int best = -1;
            for (int s = want_w ? -1 : 0; s < 4 && best < 0; s++) {
                int w = s < 0 ? want_w : sizes[s][0], h = s < 0 ? want_h : sizes[s][1];
                for (int m = 0; m < c->count_modes; m++) {
                    drmModeModeInfo *k = &c->modes[m];
                    if (k->hdisplay != w || k->vdisplay != h || k->flags & DRM_MODE_FLAG_INTERLACE) continue;
                    if (best < 0 || (k->vrefresh == 60 && c->modes[best].vrefresh != 60)) best = m;
                }
                if (s < 0 && best < 0) fprintf(stderr, "the display does not offer %dx%d\n", w, h);
            }
            mode = c->modes[best < 0 ? 0 : best];
            conn_id = c->connector_id;
            for (int e = 0; e < c->count_encoders && !ok; e++) {
                drmModeEncoder *en = drmModeGetEncoder(fd, c->encoders[e]);
                if (!en) continue;
                for (int k = 0; k < res->count_crtcs && !ok; k++)
                    if (en->possible_crtcs & 1u << k) { crtc_id = res->crtcs[k]; crtc_index = (unsigned)k; ok = true; }
                drmModeFreeEncoder(en);
            }
        }
        drmModeFreeConnector(c);
    }
    drmModeFreeResources(res);
    return ok;
}

bool kms_open(int want_w, int want_h, int *w, int *h) {
    for (int i = 0; i < 8 && fd < 0; i++) {
        char path[32]; snprintf(path, sizeof path, "/dev/dri/card%d", i);
        fd = open(path, O_RDWR | O_CLOEXEC);
        if (fd >= 0 && !find_output(want_w, want_h)) { close(fd); fd = -1; }
    }
    if (fd < 0) { fprintf(stderr, "no connected display found under /dev/dri\n"); return false; }
    if (!drmIsMaster(fd) && drmSetMaster(fd)) { fprintf(stderr, "something else is using the display: stop the desktop first\n"); return false; }
    saved = drmModeGetCrtc(fd, crtc_id);
    gbm = gbm_create_device(fd);
    EGLConfig c;
    if (!gbm || !make_context(EGL_PLATFORM_GBM_KHR, gbm, EGL_WINDOW_BIT, GBM_FORMAT_XRGB8888, &c)) return false;
    gs = gbm_surface_create(gbm, mode.hdisplay, mode.vdisplay, GBM_FORMAT_XRGB8888, GBM_BO_USE_SCANOUT | GBM_BO_USE_RENDERING);
    if (!gs) { perror("gbm surface"); return false; }
    surf = eglCreateWindowSurface(dpy, c, (EGLNativeWindowType)gs, NULL);
    if (surf == EGL_NO_SURFACE || !eglMakeCurrent(dpy, surf, surf, ctx)) { fprintf(stderr, "no EGL window surface: %x\n", eglGetError()); return false; }
    *w = mode.hdisplay; *h = mode.vdisplay;
    fprintf(stderr, "display %dx%d at %u Hz\n", *w, *h, mode.vrefresh);
    return true;
}

static void wait_flip(void);
bool kms_size(int want_w, int want_h, int *w, int *h) {
    drmModeConnector *c = drmModeGetConnectorCurrent(fd, conn_id); if (!c) return false;
    int best = -1;
    for (int m = 0; m < c->count_modes; m++) {
        const drmModeModeInfo *k = &c->modes[m], *b = best < 0 ? NULL : &c->modes[best];
        if (k->hdisplay > want_w || k->vdisplay > want_h || k->hdisplay * 3 < k->vdisplay * 4 - 3 || k->flags & DRM_MODE_FLAG_INTERLACE) continue;      // 5:4 would leave the sides out
        if (!b || k->vdisplay > b->vdisplay || (k->vdisplay == b->vdisplay && (k->hdisplay < b->hdisplay || (k->hdisplay == b->hdisplay && k->vrefresh == 60 && b->vrefresh != 60)))) best = m;
    }
    drmModeModeInfo to = best < 0 ? mode : c->modes[best]; drmModeFreeConnector(c);
    if (best < 0 || (to.hdisplay == mode.hdisplay && to.vdisplay == mode.vdisplay)) return false;
    struct gbm_surface *g = gbm_surface_create(gbm, to.hdisplay, to.vdisplay, GBM_FORMAT_XRGB8888, GBM_BO_USE_SCANOUT | GBM_BO_USE_RENDERING);
    EGLSurface s = g ? eglCreateWindowSurface(dpy, config, (EGLNativeWindowType)g, NULL) : EGL_NO_SURFACE;
    wait_flip();
    if (s == EGL_NO_SURFACE || !eglMakeCurrent(dpy, s, s, ctx)) { fprintf(stderr, "the display cannot change to %dx%d\n", to.hdisplay, to.vdisplay); if (s != EGL_NO_SURFACE) { eglMakeCurrent(dpy, surf, surf, ctx); eglDestroySurface(dpy, s); } if (g) gbm_surface_destroy(g); return false; }
    old_gs = gs; old_surf = surf; old_shown = shown; shown = NULL;                      // the monitor shows the old picture until the first new one is there
    gs = g; surf = s; mode = to; first = true; *w = mode.hdisplay; *h = mode.vdisplay;
    fprintf(stderr, "display %dx%d at %u Hz\n", *w, *h, mode.vrefresh); return true;
}

static void fb_gone(struct gbm_bo *bo, void *data) { (void)bo; drmModeRmFB(fd, (uint32_t)(uintptr_t)data); }
static uint32_t fb_for(struct gbm_bo *bo) {
    uint32_t id = (uint32_t)(uintptr_t)gbm_bo_get_user_data(bo);
    if (id) return id;
    uint32_t hnd[4] = { gbm_bo_get_handle(bo).u32 }, pitch[4] = { gbm_bo_get_stride(bo) }, off[4] = { 0 };
    uint64_t mod[4] = { gbm_bo_get_modifier(bo) };
    int r = -1;
    if (mod[0] != DRM_FORMAT_MOD_INVALID)
        r = drmModeAddFB2WithModifiers(fd, mode.hdisplay, mode.vdisplay, GBM_FORMAT_XRGB8888, hnd, pitch, off, mod, &id, DRM_MODE_FB_MODIFIERS);
    if (r) r = drmModeAddFB2(fd, mode.hdisplay, mode.vdisplay, GBM_FORMAT_XRGB8888, hnd, pitch, off, &id, 0);
    if (r) { perror("drmModeAddFB2"); return 0; }
    gbm_bo_set_user_data(bo, (void *)(uintptr_t)id, fb_gone);
    return id;
}
static void flipped(int f, unsigned seq, unsigned s, unsigned us, void *data) {
    (void)f; (void)seq; (void)s; (void)us; (void)data;
    if (shown) gbm_surface_release_buffer(gs, shown);
    shown = next; next = NULL; flip_pending = false;
}
static void wait_flip(void) {
    drmEventContext ev = { .version = 2, .page_flip_handler = flipped };
    for (int tries = 0; flip_pending && tries < 10; ) {
        struct pollfd p = { .fd = fd, .events = POLLIN };
        int r = poll(&p, 1, 100);
        if (r > 0) drmHandleEvent(fd, &ev);
        else if (r == 0 || errno != EINTR) tries++;
    }
    if (flip_pending) flipped(0, 0, 0, 0, NULL);          // the display went away: carry on
}

void kms_present(int vsyncs) {
    static int hold;                                      // what the frame before asked for
    eglSwapBuffers(dpy, surf);
    wait_flip();                                          // at most one frame is ever waiting
    if (hold > 1) {
        drmVBlank vb = { .request = { .type = DRM_VBLANK_RELATIVE, .sequence = (unsigned)hold - 1 } };
        if (crtc_index) vb.request.type |= crtc_index == 1 ? DRM_VBLANK_SECONDARY : (crtc_index << DRM_VBLANK_HIGH_CRTC_SHIFT) & DRM_VBLANK_HIGH_CRTC_MASK;
        if (drmWaitVBlank(fd, &vb)) hold = 1;             // not supported: carry on at full speed
    }
    hold = vsyncs;
    next = gbm_surface_lock_front_buffer(gs);
    uint32_t fb = next ? fb_for(next) : 0;
    if (!fb) { if (next) gbm_surface_release_buffer(gs, next); next = NULL; return; }
    if (first) {
        if (drmModeSetCrtc(fd, crtc_id, fb, 0, 0, &conn_id, 1, &mode)) perror("drmModeSetCrtc");
        shown = next; next = NULL; first = false;
        if (old_gs) { if (old_shown) gbm_surface_release_buffer(old_gs, old_shown); eglDestroySurface(dpy, old_surf); gbm_surface_destroy(old_gs); old_gs = NULL; }
        return;
    }
    if (drmModePageFlip(fd, crtc_id, fb, DRM_MODE_PAGE_FLIP_EVENT, NULL)) {
        perror("drmModePageFlip"); gbm_surface_release_buffer(gs, next); next = NULL;
    } else flip_pending = true;
}

void kms_close(void) {
    if (fd < 0) return;
    if (gs) wait_flip();
    if (saved) { drmModeSetCrtc(fd, saved->crtc_id, saved->buffer_id, saved->x, saved->y, &conn_id, 1, &saved->mode); drmModeFreeCrtc(saved); }
    drmDropMaster(fd);
    close(fd); fd = -1;
}
