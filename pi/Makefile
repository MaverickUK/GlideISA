# On the Pi: sudo apt install build-essential pkg-config libegl-dev libgles-dev libgbm-dev libdrm-dev
CC ?= gcc
PKG ?= pkg-config
CFLAGS ?= -O2 -g
CFLAGS += -std=gnu11 -Wall -Wextra $(shell $(PKG) --cflags egl glesv2 gbm libdrm)
LIBS = $(shell $(PKG) --libs egl glesv2 gbm libdrm) -lpthread -lm
SRC = src/main.c src/render.c src/post.c src/output.c src/link.c src/gpio.c tools/demo.c
glide_pi: $(SRC) $(wildcard src/*.h tools/*.h)
	$(CC) $(CFLAGS) -o $@ $(SRC) $(LDFLAGS) $(LIBS)
test: tests/test_render tests/test_link
	./tests/test_link
	./tests/test_render
	./tests/test_flash.sh
	./tests/test_setup.sh
tests/test_render: tests/test_render.c src/render.c src/post.c src/output.c tools/demo.c $(wildcard src/*.h tools/*.h)
	$(CC) $(CFLAGS) -fsanitize=address,undefined -fno-sanitize-recover=undefined -o $@ $(filter %.c,$^) $(LIBS)
tests/test_link: tests/test_link.c src/link.c $(wildcard src/*.h) $(wildcard ../firmware/src/stream.*)
	$(CC) $(CFLAGS) -DLINK_TEST -fsanitize=address,undefined -fno-sanitize-recover=undefined -o $@ tests/test_link.c src/link.c $(FW)/stream.c -I$(FW) $(LIBS)
FW ?= ../firmware/src
cut: tools/cut.c src/glide_stream.h
	$(CC) -O2 -Wall -Wextra -o $@ $<
install: glide_pi
	install -m 755 glide_pi /usr/local/bin/
	install -m 644 install/glide_pi.service /etc/systemd/system/
	systemctl daemon-reload
clean:
	rm -f glide_pi cut tests/test_render tests/test_link
.PHONY: test install clean
