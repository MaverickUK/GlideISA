# The settings programs: GLIDMIND.EXE for DOS and GLIDESET.EXE for Windows 95, 98 and Me. Needs Open Watcom 2: make WATCOM=/path/to/it
WATCOM ?= /opt/watcom
OW = env WATCOM=$(WATCOM) PATH=$(WATCOM)/binl64:$(PATH)
INC = -i=common -i=../pi/src
COMMON = model topics scene
HDR = Makefile $(wildcard common/*.h dos/*.h windows/*.h ../pi/src/glide_stream.h)
all: build/GLIDMIND.EXE build/GLIDESET.EXE build/GLIDEISA.CPL

# 16-bit code, large model. -2: the coprocessor emulator does not know the 386's extra segments.
D16 = $(OW) INCLUDE=$(WATCOM)/h wcc -q -ml -2 -fpi -ox -s -zastd=c99 -w3 -bt=dos $(INC)
DOSOBJ = $(COMMON:%=build/d_%.obj) build/d_fonts.obj build/d_video.obj build/d_glidmind.obj
build/d_%.obj: common/%.c $(HDR)
	@mkdir -p build
	$(D16) -fo=$@ $<
build/d_%.obj: dos/%.c $(HDR)
	@mkdir -p build
	$(D16) -fo=$@ $<
build/GLIDMIND.EXE: $(DOSOBJ)
	$(OW) wlink option quiet system dos option stack=16k name $@ $(addprefix file ,$^)
# Windows, with the C library linked in. Runs on a Pentium or a 486 with a coprocessor.
W32 = $(OW) INCLUDE=$(WATCOM)/h:$(WATCOM)/h/nt wcc386 -q -bt=nt -4s -fpi87 -fp3 -ox -s -zastd=c99 -w3 $(INC)
WRC = $(OW) INCLUDE=$(WATCOM)/h:$(WATCOM)/h/nt wrc -q -bt=nt
WINOBJ = $(COMMON:%=build/w_%.obj) build/w_glideset.obj
build/w_%.obj: common/%.c $(HDR)
	@mkdir -p build
	$(W32) -fo=$@ $<
build/w_%.obj: windows/%.c $(HDR)
	@mkdir -p build
	$(W32) -fo=$@ $<
build/%.res: windows/%.rc windows/glideset.ico
	cd windows && $(WRC) -r -fo=../$@ $*.rc
build/GLIDESET.EXE: $(WINOBJ) build/glideset.res
	$(OW) wlink option quiet system nt_win name $@ $(addprefix file ,$(WINOBJ)) library comctl32.lib,comdlg32.lib,shell32.lib,advapi32.lib
	cd build && $(WRC) glideset.res GLIDESET.EXE
build/GLIDEISA.CPL: build/w_cpl.obj build/cpl.res
	$(OW) wlink option quiet system nt_dll name build/cpl.dll file build/w_cpl.obj export CPlApplet="'_CPlApplet@16'"
	cd build && $(WRC) cpl.res cpl.dll && mv cpl.dll GLIDEISA.CPL
clean:
	rm -rf build
.PHONY: all clean

test: build/test_model build/GLIDMIND.EXE build/GLIDESET.EXE
	./build/test_model
	./tests/run_dos.sh
	./tests/run_win.sh
build/test_model: tests/test_model.c common/model.c ../driver/dos/src/setup.c $(HDR)
	@mkdir -p build
	gcc -O1 -g -Wall -Wextra -Wno-unused-function -Wno-unknown-pragmas -fsanitize=address,undefined -Icommon -I../pi/src -I../driver/dos/src -I../firmware/src -o $@ tests/test_model.c common/model.c
.PHONY: test
