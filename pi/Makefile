# On the Pi: sudo apt install build-essential pkg-config libegl-dev libgles-dev libgbm-dev libdrm-dev
CC ?= gcc
PKG ?= pkg-config
CFLAGS ?= -O2 -g
# Shown on the screen before the first game: which commit this is, or else the day it was built
BUILD ?= $(or $(shell git rev-parse --short HEAD 2>/dev/null),$(shell date +%Y-%m-%d))
CFLAGS += -std=gnu11 -Wall -Wextra $(shell $(PKG) --cflags egl glesv2 gbm libdrm)
LIBS = $(shell $(PKG) --libs egl glesv2 gbm libdrm) -lpthread -lm
SRC = src/main.c src/intro.c src/speed.c src/speed_work.c src/render.c src/post.c src/night.c src/torch.c src/enlarge.c src/between.c src/web.c src/view.c src/output.c src/link.c src/gpio.c src/trace.c tools/demo.c
src/web_page.h: web/page.html web/icon.png web/icon-big.png
	python3 -c "import json; print('static const char web_page[] =\n' + '\n'.join(json.dumps(l) for l in open('web/page.html')) + ';'); [print('static const unsigned char %s[] = { %s };' % (n, ','.join(map(str, open(f, 'rb').read())))) for n, f in (('web_icon', 'web/icon.png'), ('web_icon_big', 'web/icon-big.png'))]" > $@
glide_pi: $(SRC) src/web_page.h $(wildcard src/*.h tools/*.h)
	$(CC) $(CFLAGS) -DBUILD='"$(BUILD)"' -o $@ $(SRC) $(LDFLAGS) $(LIBS)
test: tests/test_page.ok tests/test_render tests/test_link tests/test_lab tests/test_intro tests/test_speed tests/test_trace
	./tests/test_trace
	LSAN_OPTIONS=suppressions=tests/mesa.supp:print_suppressions=0 ./tests/test_speed
	LSAN_OPTIONS=suppressions=tests/mesa.supp:print_suppressions=0 ./tests/test_lab
	./tests/test_link
	LSAN_OPTIONS=suppressions=tests/mesa.supp:print_suppressions=0 ./tests/test_render
	LSAN_OPTIONS=suppressions=tests/mesa.supp:print_suppressions=0 ./tests/test_intro
	./tests/test_flash.sh
	./tests/test_setup.sh
tests/test_render: tests/test_render.c src/render.c src/post.c src/night.c src/torch.c src/enlarge.c src/between.c src/output.c tools/demo.c $(wildcard src/*.h tools/*.h)
	$(CC) $(CFLAGS) -fsanitize=address,undefined -fno-sanitize-recover=undefined -o $@ $(filter %.c,$^) $(LIBS)
tests/test_intro: tests/test_intro.c src/intro.c src/render.c src/post.c src/night.c src/torch.c src/enlarge.c src/between.c src/output.c tools/demo.c $(wildcard src/*.h tools/*.h)
	$(CC) $(CFLAGS) -fsanitize=address,undefined -fno-sanitize-recover=undefined -o $@ $(filter %.c,$^) $(LIBS)
tests/test_speed: tests/test_speed.c src/speed.c src/speed_work.c src/render.c src/post.c src/night.c src/torch.c src/enlarge.c src/between.c src/output.c tools/demo.c $(wildcard src/*.h tools/*.h)
	$(CC) $(CFLAGS) -fsanitize=address,undefined -fno-sanitize-recover=undefined -o $@ $(filter %.c,$^) $(LIBS)
# make tests/damage && ASAN_OPTIONS=detect_leaks=0 tests/damage RECORDING SECONDS SEED: after a change to the commands
tests/damage: tests/damage.c src/render.c src/post.c src/night.c src/torch.c src/enlarge.c src/between.c src/output.c tools/demo.c $(wildcard src/*.h tools/*.h)
	$(CC) $(CFLAGS) -fsanitize=address,undefined -fno-sanitize-recover=undefined -o $@ $(filter %.c,$^) $(LIBS)
tests/test_lab: tests/test_lab.c src/between.c src/enlarge.c src/lab.h
	$(CC) $(CFLAGS) -Isrc -fsanitize=address,undefined -fno-sanitize-recover=undefined -o $@ $(filter %.c,$^) -lm
tests/test_trace: tests/test_trace.c src/trace.c src/trace.h src/render.h src/glide_stream.h
	$(CC) $(CFLAGS) -fsanitize=address,undefined -fno-sanitize-recover=undefined -o $@ $(filter %.c,$^) -lpthread
tests/test_link: tests/test_link.c src/link.c $(wildcard src/*.h) $(wildcard ../firmware/src/stream.*)
	$(CC) $(CFLAGS) -DLINK_TEST -fsanitize=address,undefined -fno-sanitize-recover=undefined -o $@ tests/test_link.c src/link.c $(FW)/stream.c -I$(FW) $(LIBS)
FW ?= ../firmware/src
cut: tools/cut.c src/glide_stream.h
	$(CC) -O2 -Wall -Wextra -o $@ $<
install: glide_pi
	install -m 755 glide_pi /usr/local/bin/
	install -m 755 install/glide_banner /usr/local/bin/
	install -m 644 install/glide_pi.service install/glide_banner.service /etc/systemd/system/
	systemctl daemon-reload
tests/test_page.ok: tests/test_page.py web/page.html src/web.c src/post.c
	python3 tests/test_page.py && touch $@
clean:
	rm -f tests/test_page.ok glide_pi cut src/web_page.h tests/test_render tests/test_link tests/test_lab tests/test_intro tests/test_speed tests/test_trace tests/damage
.PHONY: test install clean
