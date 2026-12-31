/* GLSPEED.EXE: what Quake's models cost this PC through our OpenGL layer and driver together, with and without shapes that the Pi remembers.
 * PCSPEED's pretend card and clock, and the loop that GLQuake draws its models with: ten of them, 360 corners each, in strips and fans.
 * Each has PASS poses that follow each other as in a walk, one step every second frame, and half of them turn, which changes their light. */
#define main pcspeed_main
#include "pcspeed.c"
#undef main
#define MGL_DLL                         /* called as opengl32.dll is */
#include "GL/gl.h"
int mgl_open(int w, int h); void mgl_swap(int n);
#define MODELS 10
#define PASS 6
#define CORNERS 360
#define NEW_EVERY 5                     /* frames until two models get a pose never seen before: 4% of the corners are new, as in recorded play */
typedef struct { u8 v[3], n; } vert_;
static vert_ (*pose)[PASS][CORNERS]; static float light_of[16][256], st_of[CORNERS][2]; static int strip[80], nstrips, frame_nr, fresh_poses; static GLuint name[MODELS + 1];
static void make_model(int m, int p) {
    int i, k = 0, s; float x = 0, y = 0, z = 0;
    for (s = 0; s < nstrips; s++) { x = rnd(60, 190); y = rnd(60, 190); z = rnd(20, 230);
        for (i = 0; i < abs(strip[s]); i++, k++) { vert_ *v = &pose[m][p][k]; v->v[0] = (u8)(x + rnd(-14, 14)); v->v[1] = (u8)(y + rnd(-14, 14)); v->v[2] = (u8)(z + rnd(-14, 14)); v->n = (u8)rnd(0, 161); } }
}
static float idle;
static void a_frame(int n) {
    while (n--) {
        int m, k, s, i;
        if (fresh_poses && frame_nr % NEW_EVERY == 0) for (i = 0; i < 2; i++) { m = (frame_nr / NEW_EVERY * 2 + i) % MODELS; make_model(m, (frame_nr / 2 + m) % PASS); }
        glClear(GL_DEPTH_BUFFER_BIT);
        for (m = 0; m < MODELS; m++) {
            const vert_ *v = pose[m][(frame_nr / 2 + m) % PASS]; const float *dots = light_of[m & 1 ? frame_nr & 15 : 3], *st = st_of[0]; float shade = 0.7f + m * 0.03f;
            if (draw) { glPushMatrix(); glTranslatef((float)(m * 60 - 270), 0, -300 - m * 20.0f); glRotatef((float)(m * 36 + (m & 1 ? frame_nr : 0)), 0, 1, 0); glTranslatef(-32, -32, -32); glScalef(0.25f, 0.25f, 0.25f); glBindTexture(GL_TEXTURE_2D, name[m]); }
            for (s = k = 0; s < nstrips; s++) {
                i = strip[s];
                if (!draw) { for (i = abs(i); i--; v++, st += 2) idle += dots[v->n] * shade + v->v[0] + v->v[1] + v->v[2] + st[0] + st[1]; continue; }
                if (i < 0) { i = -i; glBegin(GL_TRIANGLE_FAN); } else glBegin(GL_TRIANGLE_STRIP);
                do { float l; glTexCoord2f(st[0], st[1]); st += 2; l = dots[v->n] * shade; glColor3f(l, l, l); glVertex3f(v->v[0], v->v[1], v->v[2]); v++; } while (--i);
                glEnd();
            }
            if (draw) glPopMatrix();
        }
        if (draw) mgl_swap(0);
        frame_nr++;
    }
}
static float wall[160][5][5];
static void gl_walls(int n) {
    int i, k; if (draw) glColor3f(1, 1, 1);
    for (i = 0; i < n; i++) { const float *p = wall[i][0]; if (!draw) { for (k = 0; k < 25; k++) idle += p[k]; continue; }
        glBegin(GL_POLYGON); for (k = 0; k < 5; k++, p += 5) { glTexCoord2f(p[3], p[4]); glVertex3fv(p); } glEnd(); }
    if (draw) mgl_swap(0);
}
static void gl_test(const char *what, int shapes) {
    static u8 px[64 * 64 * 4]; int i, m; char t[64];
    settings.shapes = (u32)shapes; if (!mgl_open(640, 480)) { say("The driver did not start\n"); return; }
    glMatrixMode(GL_PROJECTION); glLoadIdentity(); glFrustum(-4, 4, -3, 3, 4, 4096); glMatrixMode(GL_MODELVIEW); glLoadIdentity();
    glEnable(GL_TEXTURE_2D); glEnable(GL_DEPTH_TEST); glEnable(GL_CULL_FACE); glCullFace(GL_FRONT); glShadeModel(GL_SMOOTH); glTexEnvf(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    for (m = 0; m <= MODELS; m++) { for (i = 0; i < 64 * 64 * 4; i++) px[i] = (u8)(i * 7 + m * 31); name[m] = (GLuint)m + 1; glBindTexture(GL_TEXTURE_2D, name[m]); glTexImage2D(GL_TEXTURE_2D, 0, 3, 64, 64, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
        glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); }
    frame_nr = 0; draw = 1; a_frame(24);
    fresh_poses = 0; sprintf(t, "%s, poses all known", what); result(t, a_frame, 12, MODELS * CORNERS * 12, "corner");
    fresh_poses = 1; sprintf(t, "%s, 4%% new", what); result(t, a_frame, 10, MODELS * CORNERS * 10, "corner"); 
    sprintf(t, "%s, walls", what); result(t, gl_walls, 160, 160, "wall");
}
int main(void) {
    int i, k; char *all = (char *)malloc((4u << 20) + 64);
    pose = malloc(sizeof *pose * MODELS); if (!all || !pose) { printf("Needs 6 MB of memory\n"); return 1; }
    big = (u32 *)(((u32)all + 31) & ~31u);
    say("\nGLSPEED 1: %s\n", BUILD); if (!edge() || !edge()) { say("The PC's clock stands still\n"); return 1; }
    look_at_processor(); if (!has_tsc) { say("Needs a Pentium\n"); return 1; }
    say("Processor %.1f MHz%s\n", mhz, has_counters ? ", with its counters" : "");
    for (k = 0; k < CORNERS;) { int n = 3 + (int)rnd(0, 1) + (int)(rnd(0, 4.6f) * rnd(0, 4.6f)); if (n > CORNERS - k - 3) n = CORNERS - k; strip[nstrips] = nstrips % 4 == 3 ? -n : n; nstrips++; k += n; }
    for (i = 0; i < CORNERS; i++) { st_of[i][0] = rnd(0, 1); st_of[i][1] = rnd(0, 1); }
    for (i = 0; i < 16; i++) for (k = 0; k < 256; k++) light_of[i][k] = rnd(0.7f, 1.4f);
    for (i = 0; i < MODELS; i++) for (k = 0; k < PASS; k++) make_model(i, k);
    for (i = 0; i < 160; i++) { float x = rnd(-300, 300), y = rnd(-200, 200), z = rnd(-900, -400); static const float px[5] = { 0, 50, 70, 40, -10 }, py[5] = { 0, -5, 30, 60, 40 };
        for (k = 0; k < 5; k++) { float *p = wall[i][4 - k]; p[0] = x + px[k]; p[1] = y + py[k]; p[2] = z + k; p[3] = px[k] / 64; p[4] = py[k] / 64; } }
    say("%d strips and fans of %.1f corners a model, %d models\n", nstrips, (double)CORNERS / nstrips, MODELS);
    gl_test("as now", 0); gl_test("shapes", 1);
    say("Done\n"); return idle == 1.2345f;
}
