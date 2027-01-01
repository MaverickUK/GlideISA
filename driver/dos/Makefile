# Needs Open Watcom 2 (https://github.com/open-watcom/open-watcom-v2/releases): make WATCOM=/path/to/it
WATCOM ?= /opt/watcom
OW = env WATCOM=$(WATCOM) INCLUDE=$(WATCOM)/h PATH=$(WATCOM)/binl64:$(PATH)
SRC = stream draw tex lfb gu api
INC = -Isrc -I../../pi/src -I../../firmware/src
HDR = $(wildcard src/*.h ../../pi/src/glide_stream.h ../../firmware/src/regs.h)
# 5s: Pentium scheduling, arguments on the stack. No C library, so no start-up code is needed.
WFLAGS = -bt=dos -mf -5s -ox -s -fp5 -fpi87 -bd -zl -zls -zastd=c99 -zq -wx -we -ei -j $(subst -I,-i=,$(INC))
OBJ = $(patsubst %,build/%.obj,$(SRC) setup hw_dos)

all: build/GLIDE2X.OVL
build/GLIDE2X.OVL: $(OBJ) glide2x.lnk lefix.py
	$(OW) wlink @glide2x.lnk name $@ option map=build/GLIDE2X.MAP $(addprefix file ,$(OBJ))
	python3 lefix.py $@
build/%.obj: src/%.c $(HDR)
	@mkdir -p build
	$(OW) wcc386 $(WFLAGS) -fo=$@ $<

# The same code on a PC, with a pretend card, and the drawing checked with the Pi renderer.
HOSTC = gcc -std=gnu11 -O1 -g -fno-pie -no-pie -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover=undefined $(INC)
PKG = $(shell pkg-config --cflags --libs egl glesv2 gbm libdrm)
build/test_driver: tests/test_driver.c tests/hw_host.c $(SRC:%=src/%.c) ../windows/glide21.c ../../pi/src/render.c ../../pi/src/post.c ../../pi/src/night.c ../../pi/src/torch.c ../../pi/src/enlarge.c ../../pi/src/between.c ../../pi/src/output.c $(HDR)
	@mkdir -p build
	python3 tests/protos.py $(SRC:%=src/%.c) > build/protos.h
	$(HOSTC) -Itests -o $@ $(filter %.c,$^) $(PKG) -lm
test: build/test_driver
	ASAN_OPTIONS=detect_leaks=0 ./build/test_driver
clean:
	rm -rf build
.PHONY: all test test-ovl clean

# The real OVL on an emulated processor, against the PC build.
test-ovl: build/GLIDE2X.OVL
	gcc -std=gnu11 -O1 -w -shared -fPIC $(INC) -o build/driver.so $(SRC:%=src/%.c) tests/hw_capture.c -lm
	python3 tests/test_ovl.py build/GLIDE2X.OVL build/driver.so build/ovl.gs
