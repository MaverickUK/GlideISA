/* A virtual Glide ISA card for DOSBox: same ports and rules as the real one.
 * Everything the PC sends goes to the file or named pipe in the GLIDEISA_STREAM environment variable,
 * for glide_pi --play. Without the variable there is no card.
 * With GLIDEISA_ANSWERS as well, the picture can be read back. That needs the renderer running alongside:
 * glide_pi --play STREAM --follow --offscreen --answers ANSWERS
 * For DOSBox 0.74-3. DOSBox is GPL-2.0-or-later, and so is this file. */
#include "dosbox.h"
#include "inout.h"
#include "regs.h"
#include "setup.h"
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

static FILE *out;
static Bit32u got, left_in_cmd, swaps, sum, partial, base = 0x300;
static bool have_low, in_cmd, is_swap, test;
static Bit16u scratch; static Bit8u token;

static FILE *answers; static const char *answers_path;
static Bit32u wanted, came, taken, first, offered, reset_at, args[2];      /* 16-bit words since the start; back[0] is number 'first' */ static bool is_read; static Bit16u back[1024 * 1024];
/* Waits for the renderer, however slow, as a real PC would find the Pi much quicker. */
static Bitu readable(void) {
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
static Bitu take(void) { return taken < came ? back[taken++ - first] : 0; }

static void put(Bit32u v) { Bit8u b[4] = { (Bit8u)v, (Bit8u)(v >> 8), (Bit8u)(v >> 16), (Bit8u)(v >> 24) }; fwrite(b, 1, 4, out); }
static void dword(Bit32u v) {
	got++;
	if (test) { sum += v; return; }
	put(v);
	if (!in_cmd) { if (!v) return; left_in_cmd = v & 0xffff; is_swap = v >> 24 == 2; is_read = v >> 24 == 0x10; in_cmd = left_in_cmd != 0; return; }
	if (is_read) { args[0] = args[1]; args[1] = v; }
	if (!--left_in_cmd) { in_cmd = false; if (is_read) wanted += ((args[1] & 0xffff) * (args[1] >> 16) + 1) & ~1u; if (is_swap) { swaps++; fflush(out); } }
}
static void reset(void) {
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
	switch (port - base) {
	case 0x10: return 0x4733;
	case 0x12: return answers_path ? 3 : 2;
	case 0x14: return 1 | 4 | (test ? 8 : 0) | token << 8;
	case 0x16: return got >> 2 & 0xffff;
	case 0x18: return swaps & 0xffff;
	case 0x1A: return scratch;
	case 0x1C: return test ? sum & 0xffff : readable();
	case 0x1E: return sum >> 16;
	}
	return 0xffff;
}
void GLIDEISA_Init(Section *) {
	const char *path = getenv("GLIDEISA_STREAM"), *b = getenv("GLIDEISA_PORT");
	if (!path) return;
	if (b) base = (Bit32u)strtoul(b, 0, 16);
	out = fopen(path, "wb");
	if (!out) { LOG_MSG("GLIDEISA: cannot write %s", path); return; }
	IO_RegisterWriteHandler(base, write_port, IO_MB | IO_MW, 0x20);
	IO_RegisterReadHandler(base, read_port, IO_MW, 0x20);
	answers_path = getenv("GLIDEISA_ANSWERS");
	LOG_MSG("GLIDEISA: card at %x, stream to %s", (int)base, path);
}
