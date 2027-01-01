# The OpenGL layer, the driver and the Pi's renderer together on a PC, with a pretend card: make test
D = ../dos
P = ../../pi/src
HOSTC = gcc -std=gnu11 -O1 -g -w -fno-pie -no-pie -fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-sanitize=alignment -I. -I$(D)/src -I$(P) -I../../firmware/src -I$(D)/tests
SRC = tests/test_gl.c $(D)/tests/hw_host.c $(patsubst %,$(D)/src/%.c,stream draw tex lfb gu api) $(patsubst %,$(P)/%.c,render post night torch enlarge between output)
build/test_gl: $(SRC) minigl.c quick.h $(wildcard $(D)/src/*.h $(P)/*.h)
	@mkdir -p build
	grep -oE '\<gl[A-Z0-9][A-Za-z0-9]* *\(' minigl.c | tr -d ' (' | sort -u | sed 's/.*/#define & my_&/' > build/names.h
	$(HOSTC) -o $@ $(SRC) $(shell pkg-config --cflags --libs egl glesv2 gbm libdrm) -lm
test: build/test_gl
	ASAN_OPTIONS=detect_leaks=0 ./build/test_gl
clean:
	rm -rf build
.PHONY: test clean
