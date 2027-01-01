/* A virtual Glide ISA card for DOSBox: same ports and rules as the real one.
 * Everything the PC sends goes to the file or named pipe in the GLIDEISA_STREAM environment variable,
 * for glide_pi --play. Without the variable there is no card.
 * With GLIDEISA_ANSWERS as well, the picture can be read back. That needs the renderer running alongside:
 * glide_pi --play STREAM --follow --offscreen --answers ANSWERS
 *
 * Or live: GLIDEISA_USB=auto (or the serial port's name) sends it to an Olimex BB48R with bb48r_usb.uf2, and from there over the real
 * wires to the Pi. GLIDEISA_VIEW=host:port also shows the Pi's pictures (glide_pi --card --view PORT) in DOSBox's window.
 * For DOSBox 0.74-3 and its later source. DOSBox is GPL-2.0-or-later, and so is this file. */
#include "dosbox.h"
#include "inout.h"
#include "keyboard.h"
#include "regs.h"
#include "setup.h"
#include "timer.h"
#include "video.h"
#include <fcntl.h>
#include <glob.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

/* ------------------------------------------------------------------ live: the BB48R on USB. The words are in firmware/bench/usb_card.c */
#define RING 65536u                                                        /* dwords, as on the card: the driver never has more on its way */
static int usb = -1; static Bit32u to_go[RING], live_back[RING];            /* rings: one thread writes, another reads */
static volatile Bit32u put_at, sent_at, back_put, back_got, start_no, live_ready, live_swaps, live_taken, live_session;
static Bit32u made;                                                        /* dwords since the reset */
static pthread_mutex_t usb_lock = PTHREAD_MUTEX_INITIALIZER; static pthread_cond_t usb_more = PTHREAD_COND_INITIALIZER;
static bool wr(const void *b, size_t n) { const char *p = (const char *)b; while (n) { ssize_t k = write(usb, p, n); if (k <= 0) return false; p += k; n -= (size_t)k; } return true; }
static bool rd(void *b, size_t n) { char *p = (char *)b; while (n) { ssize_t k = read(usb, p, n); if (k <= 0) return false; p += k; n -= (size_t)k; } return true; }
static void *usb_writer(void *) {
	static Bit32u b[1025]; Bit32u session = 0;
	for (;;) {
		pthread_mutex_lock(&usb_lock);
		while (sent_at == put_at && session == start_no) { struct timespec t; clock_gettime(CLOCK_REALTIME, &t); t.tv_nsec += 2000000; if (t.tv_nsec >= 1000000000) { t.tv_nsec -= 1000000000; t.tv_sec++; } pthread_cond_timedwait(&usb_more, &usb_lock, &t); }
		Bit32u n = 0; bool start = session != start_no;
		if (start) session = start_no; else for (; n < 1024 && sent_at != put_at; sent_at++) b[1 + n++] = to_go[sent_at % RING];
		pthread_mutex_unlock(&usb_lock);
		b[0] = (start ? 2u : 1u) << 24 | (session & 255) << 16 | n;
		if (!wr(b, (n + 1) * 4)) break;
	}
	live_ready = 0; LOG_MSG("GLIDEISA: the BB48R has gone"); return 0;
}
static void *usb_reader(void *) {
	static Bit32u b[65536], h;
	while (rd(&h, 4) && rd(b, (h & 0xffff) * 4)) {
		Bit32u n = h & 0xffff;
		if (!((h >> 24 == 1 && n == 3) || (h >> 24 == 2 && n <= 256))) LOG_MSG("GLIDEISA: a damaged message from the BB48R: %08x", (unsigned)h);
		pthread_mutex_lock(&usb_lock); bool ours = (h >> 16 & 255) == (start_no & 255);      /* else from before a reset */
		if (h >> 24 == 1 && n == 3) { live_ready = b[0]; if (ours) { live_swaps = b[1]; live_taken = b[2]; } }
		if (h >> 24 == 2 && ours) for (Bit32u i = 0; i < n; i++) live_back[back_put++ % RING] = b[i];
		pthread_mutex_unlock(&usb_lock);
	}
	live_ready = 0; return 0;
}
static bool usb_open(const char *name) {
	glob_t g; memset(&g, 0, sizeof g);
	if (!strcmp(name, "auto")) { if (glob("/dev/cu.usbmodem*", 0, 0, &g) && glob("/dev/ttyACM*", 0, 0, &g)) { LOG_MSG("GLIDEISA: no BB48R on USB"); return false; } name = g.gl_pathv[0]; }
	usb = open(name, O_RDWR | O_NOCTTY | O_NONBLOCK); if (usb < 0) { LOG_MSG("GLIDEISA: cannot open %s", name); return false; }
	struct termios t; tcgetattr(usb, &t); cfmakeraw(&t); t.c_cflag |= CREAD | CLOCAL; t.c_cc[VMIN] = 1; t.c_cc[VTIME] = 0; cfsetspeed(&t, B115200); tcsetattr(usb, TCSANOW, &t);
	int dtr = TIOCM_DTR; ioctl(usb, TIOCMBIC, &dtr); usleep(100000); tcflush(usb, TCIOFLUSH); ioctl(usb, TIOCMBIS, &dtr); usleep(50000);      /* so that it forgets half a message */
	fcntl(usb, F_SETFL, 0); start_no = 1; pthread_t a, b; pthread_create(&a, 0, usb_writer, 0); pthread_create(&b, 0, usb_reader, 0);
	LOG_MSG("GLIDEISA: live, through %s", name); globfree(&g); return true;
}
static void live_reset(void) { pthread_mutex_lock(&usb_lock); start_no++; sent_at = put_at = 0; back_put = back_got = 0; live_swaps = live_taken = 0; made = 0; pthread_cond_signal(&usb_more); pthread_mutex_unlock(&usb_lock); }
static void live_put(Bit32u v) { to_go[put_at % RING] = v; __sync_synchronize(); put_at++; made++; if (!(put_at & 255)) pthread_cond_signal(&usb_more); }

/* The driver counts its looks at a register to know how long it has waited. A look takes a real PC about a microsecond, and DOSBox next to
 * nothing. So one that keeps finding the same is held up, which also leaves this computer's processor alone. It may look at two registers in turn. */
static void live_look(void) {
	static Bit32u same, ready, swaps, taken, back, given;
	if (given != made || ready != live_ready || swaps != live_swaps || taken != live_taken || back != back_put) { given = made; ready = live_ready; swaps = live_swaps; taken = live_taken; back = back_put; same = 0; return; }
	if (++same == 8) pthread_cond_signal(&usb_more);
	if (same > 32) usleep(20);
}

/* ------------------------------------------------------------------ the Pi's pictures in the window */
bool glideisa_view; void RENDER_Again(void); static char view_host[100], view_port[10] = "7300"; static Bit16u view_px[2][1024 * 1024]; static int view_w[2], view_h[2]; static volatile int view_new = -1; static volatile bool view_busy; static Bit32u view_quiet;
static void *viewer(void *) {
	for (int k = 0;; sleep(1)) {
		struct addrinfo want, *a = 0; memset(&want, 0, sizeof want); want.ai_socktype = SOCK_STREAM; if (getaddrinfo(view_host, view_port, &want, &a)) continue;
		int s = -1; for (struct addrinfo *i = a; i; i = i->ai_next) { s = socket(i->ai_family, SOCK_STREAM, 0); if (s >= 0 && !connect(s, i->ai_addr, i->ai_addrlen)) break; if (s >= 0) close(s); s = -1; }
		freeaddrinfo(a); if (s < 0) continue;
		LOG_MSG("GLIDEISA: showing the pictures of %s", view_host); struct { char id[4]; Bit16u w, h; } head;
		while (recv(s, &head, 8, MSG_WAITALL) == 8 && !memcmp(head.id, "GLVW", 4) && head.w && head.h && head.w <= 1024 && head.h <= 1024) {
			size_t n = (size_t)head.w * head.h * 2; if (recv(s, view_px[k], n, MSG_WAITALL) != (ssize_t)n) break;
			view_w[k] = head.w; view_h[k] = head.h; while (view_new >= 0 || view_busy) usleep(500);
			view_new = k; k ^= 1;
		}
		close(s);
	}
	return 0;
}
void GLIDEISA_NewMode(void) { if (glideisa_view) { glideisa_view = false; view_quiet = 0; } }      /* the game has gone back to VGA */
static void view_callback(GFX_CallBackFunctions_t) { }
/* For tests: GLIDEISA_KEYS="20:enter 24:up+" presses Enter after 20 seconds, and Up after 24, held down */
static void key_tick(void) {
	static const struct { const char *name; KBD_KEYS key; } names[] = { { "enter", KBD_enter }, { "esc", KBD_esc }, { "space", KBD_space }, { "ctrl", KBD_leftctrl }, { "up", KBD_up }, { "down", KBD_down }, { "left", KBD_left }, { "right", KBD_right } };
	static const char *next = getenv("GLIDEISA_KEYS"); static time_t t0 = time(0); static Bit32u ms, release_at; static KBD_KEYS down;
	if (++ms == release_at) KEYBOARD_AddKey(down, false);
	int at, n = 0; char name[16], plus = 0; if (!next || ms < release_at || ms % 100 || sscanf(next, " %d:%15[a-z]%n", &at, name, &n) != 2 || time(0) - t0 < at) return;
	next += n; if (*next == '+') plus = *next++;
	for (size_t i = 0; i < sizeof names / sizeof *names; i++) if (!strcmp(name, names[i].name)) { KEYBOARD_AddKey(down = names[i].key, true); if (!plus) release_at = ms + 100; }
}
static void live_tick(void) {      /* every emulated millisecond. A line now and then, while something moves */
	static Bit32u ms, swaps, taken; static time_t t0; if (++ms % 1000) return;
	time_t t = time(0); if (!t0) t0 = t; if (t - t0 < 10) return;
	Bit32u s = live_swaps, k = live_taken; if (s < swaps || k < taken) swaps = taken = 0;
	if (k != taken) LOG_MSG("GLIDEISA: %.1f frames/s, %.2f MB/s, %u frames, view %d, %u words waiting here, %u on the way", (double)(s - swaps) / (t - t0), (k - taken) * 4e-6 / (t - t0), (unsigned)s, (int)glideisa_view, (unsigned)(put_at - sent_at), (unsigned)(sent_at - k));
	else if (made != k) LOG_MSG("GLIDEISA: nothing moves. Given %u words, %u waiting here, the Pi had %u, %u frames, ready %u", (unsigned)made, (unsigned)(put_at - sent_at), (unsigned)k, (unsigned)s, (unsigned)live_ready);
	swaps = s; taken = k; t0 = t;
}
static void view_tick(void) {
	static int w, h; int k = view_new; Bit8u *to; Bitu pitch;
	if (k < 0) { if (glideisa_view && ++view_quiet > 5000) { glideisa_view = false; RENDER_Again(); } return; }
	view_busy = true; view_quiet = 0;
	if (!glideisa_view || w != view_w[k] || h != view_h[k]) { glideisa_view = true; w = view_w[k]; h = view_h[k]; GFX_SetSize(w, h, GFX_CAN_32 | GFX_CAN_RANDOM, 1, 1, view_callback); }
	if (GFX_StartUpdate(to, pitch)) {
		for (int y = 0; y < h; y++) { const Bit16u *p = view_px[k] + y * w; Bit32u *o = (Bit32u *)(to + y * pitch); for (int x = 0; x < w; x++) { Bit32u v = p[x]; o[x] = (v & 0xf800) << 8 | (v & 0xe000) << 3 | (v & 0x7e0) << 5 | (v & 0x600) >> 1 | (v & 0x1f) << 3 | (v & 0x1c) >> 2; } }
		const Bit16u lines[2] = { 0, (Bit16u)h }; GFX_EndUpdate(lines);
	}
	view_new = -1; view_busy = false;
}

/* ------------------------------------------------------------------ the card */
static FILE *out;
static Bit32u got, left_in_cmd, swaps, sum, partial, base = 0x300;
static bool have_low, in_cmd, is_swap, test;
static Bit16u scratch; static Bit8u token;

static FILE *answers; static const char *answers_path;
static Bit32u wanted, came, taken, first, offered, reset_at, args[2];      /* 16-bit words since the start; back[0] is number 'first' */ static bool is_read; static Bit16u back[1024 * 1024];
/* Waits for the renderer, however slow, as a real PC would find the Pi much quicker. */
static Bitu readable(void) {
	if (usb >= 0) {
		if (taken == offered) { Bit32u n = back_put * 2 - taken; offered = taken + (n > 2048 ? 2048 : n); }
		return offered & 0xffff;
	}
	if (!answers_path) return sum & 0xffff;
	if (!answers) answers = fopen(answers_path, "rb");
	fflush(out);
	for (int i = 0; answers && taken == came && came < wanted && i < 3000000; i++) {
		size_t n = fread(back, 2, wanted - came, answers);
		clearerr(answers);
		if (n) { first = came; came += n; } else usleep(100);
	}
	if (taken == offered) offered = came - taken > 2048 ? taken + 2048 : came;      /* like the real card, a piece at a time */
	return offered - reset_at & 0xffff;
}
static Bitu take(void) {
	if (usb >= 0) { if (taken >= back_put * 2) return 0; Bit32u v = live_back[taken / 2 % RING]; v = taken & 1 ? v >> 16 : v & 0xffff; taken++; return v; }
	return taken < came ? back[taken++ - first] : 0;
}

static void put(Bit32u v) { Bit8u b[4] = { (Bit8u)v, (Bit8u)(v >> 8), (Bit8u)(v >> 16), (Bit8u)(v >> 24) }; fwrite(b, 1, 4, out); }
static void dword(Bit32u v) {
	got++;
	if (test) { sum += v; return; }
	if (usb >= 0) { live_put(v); return; }
	put(v);
	if (!in_cmd) { if (!v) return; left_in_cmd = v & 0xffff; is_swap = v >> 24 == 2; is_read = v >> 24 == 0x10; in_cmd = left_in_cmd != 0; return; }
	if (is_read) { args[0] = args[1]; args[1] = v; }
	if (!--left_in_cmd) { in_cmd = false; if (is_read) wanted += ((args[1] & 0xffff) * (args[1] >> 16) + 1) & ~1u; if (is_swap) { swaps++; fflush(out); } }
}
static void reset(void) {
	if (usb >= 0) { live_reset(); have_low = false; got = sum = taken = offered = 0; return; }
	while (in_cmd) { put(0); if (!--left_in_cmd) in_cmd = false; }      /* finish a command cut short */
	have_low = false; got = sum = 0; taken = offered = reset_at = came; fflush(out);
}
static void write_port(Bitu port, Bitu val, Bitu len) {
	Bitu r = port - base;
	if (len == 1) { LOG_MSG("GLIDEISA: 8-bit write to %x: the real card needs 16-bit ones", (int)port); return; }
	if (r < 0x10) { if (!have_low) { partial = val & 0xffff; have_low = true; } else { have_low = false; dword(partial | (Bit32u)(val & 0xffff) << 16); } }
	else if (r == 0x10) { if (val & 1) reset(); test = (val & 2) != 0; token = (Bit8u)(val >> 8); }
	else if (r == 0x1A) scratch = (Bit16u)val;
}
static Bitu read_port(Bitu port, Bitu len) {
	if (port - base < 0x10) return take();
	if (usb >= 0) live_look();
	switch (port - base) {
	case 0x10: return 0x4733;
	case 0x12: return answers_path || usb >= 0 ? 3 : 2;
	case 0x14: if (usb >= 0) return (live_ready ? 1 : 0) | (live_taken == made ? 4 : 0) | (test ? 8 : 0) | token << 8; return 1 | 4 | (test ? 8 : 0) | token << 8;
	case 0x16: if (usb >= 0 && !test) return live_taken >> 2 & 0xffff; return got >> 2 & 0xffff;
	case 0x18: return usb >= 0 ? live_swaps & 0xffff : swaps & 0xffff;
	case 0x1A: return scratch;
	case 0x1C: return test ? sum & 0xffff : readable();
	case 0x1E: return sum >> 16;
	}
	return 0xffff;
}
#ifdef __APPLE__
#include <objc/message.h>
#include <objc/runtime.h>
/* macOS slows a program down while its window is not in use, to 3 frames a second here. This says that the work is urgent. */
static void stay_awake(void) {
	id info = ((id (*)(Class, SEL))objc_msgSend)(objc_getClass("NSProcessInfo"), sel_registerName("processInfo"));
	id why = ((id (*)(Class, SEL, const char *))objc_msgSend)(objc_getClass("NSString"), sel_registerName("stringWithUTF8String:"), "A game is running");
	id kept = ((id (*)(id, SEL, unsigned long long, id))objc_msgSend)(info, sel_registerName("beginActivityWithOptions:reason:"), 0xff00000000ull | 0x00ffffffull, why);
	((id (*)(id, SEL))objc_msgSend)(kept, sel_registerName("retain"));
}
#else
static void stay_awake(void) { }
#endif
void GLIDEISA_Init(Section *) {
	const char *path = getenv("GLIDEISA_STREAM"), *b = getenv("GLIDEISA_PORT"), *u = getenv("GLIDEISA_USB"), *v = getenv("GLIDEISA_VIEW");
	if (b) base = (Bit32u)strtoul(b, 0, 16);
	if (u || v) stay_awake();
	if (u) { if (!usb_open(u)) return; path = u; }
	if (!path) return;
	if (u) TIMER_AddTickHandler(live_tick);
	if (getenv("GLIDEISA_KEYS")) TIMER_AddTickHandler(key_tick);
	if (v) { pthread_t t; snprintf(view_host, sizeof view_host, "%s", v); char *c = strrchr(view_host, ':'); if (c) { *c = 0; snprintf(view_port, sizeof view_port, "%s", c + 1); } TIMER_AddTickHandler(view_tick); pthread_create(&t, 0, viewer, 0); }
	if (!u) out = fopen(path, "wb");
	if (!u && !out) { LOG_MSG("GLIDEISA: cannot write %s", path); return; }
	IO_RegisterWriteHandler(base, write_port, IO_MB | IO_MW, 0x20);
	IO_RegisterReadHandler(base, read_port, IO_MW, 0x20);
	answers_path = getenv("GLIDEISA_ANSWERS");
	LOG_MSG("GLIDEISA: card at %x, stream to %s", (int)base, path);
}
