# The DOS driver's code with a Windows front end. Needs Open Watcom 2: make WATCOM=/path/to/it
WATCOM ?= /opt/watcom
OW = env WATCOM=$(WATCOM) INCLUDE=$(WATCOM)/h:$(WATCOM)/h/nt PATH=$(WATCOM)/binl64:$(PATH)
SRC = stream draw tex lfb gu api setup
INC = -i=../dos/src -i=../../pi/src -i=../../firmware/src
HDR = $(wildcard ../dos/src/*.h ../../pi/src/glide_stream.h ../../firmware/src/regs.h)
WFLAGS = -bt=nt -mf -5s -ox -s -fp5 -fpi87 -bd -zl -zls -zastd=c99 -zq -wx -we -ei -j $(INC)
OBJ = $(patsubst %,build/%.obj,$(SRC) hw_win)

all: build/glide2x.dll build/glide.dll build/opengl32.dll build/ddraw.dll
build/glide2x.dll: $(OBJ) glide2x.lnk
	$(OW) wlink @glide2x.lnk libpath $(WATCOM)/lib386/nt name $@ option map=build/glide2x.map $(addprefix file ,$(OBJ))
# Glide 2.1, for the first Voodoo games: the same driver and the calls that 2.2 dropped.
build/glide.dll: $(OBJ) build/glide21.obj glide.lnk
	$(OW) wlink @glide.lnk libpath $(WATCOM)/lib386/nt name $@ option map=build/glide.map $(addprefix file ,$(OBJ) build/glide21.obj)
build/glide21.obj: glide21.c $(HDR)
	@mkdir -p build
	$(OW) wcc386 $(WFLAGS) -fo=$@ $<
build/%.obj: ../dos/src/%.c $(HDR)
	@mkdir -p build
	$(OW) wcc386 $(WFLAGS) -fo=$@ $<
build/hw_win.obj: hw_win.c $(HDR)
	@mkdir -p build
	$(OW) wcc386 $(WFLAGS) -wcd=202 -fo=$@ $<

# OpenGL for Quake-family games, on top of glide2x.dll. This one uses the C library.
GLFLAGS = -bt=nt -bd -mf -5s -otexl+ -s -fp5 -fpi87 -zq -w3 -ei -j -dMGL_DLL -i=../opengl -i=../dos/src -i=../../pi/src
build/glide2x.lib: build/glide2x.dll
	cd build && $(OW) wlib -q -n -b glide2x.lib +glide2x.dll
build/opengl32.dll: ../opengl/minigl.c ../opengl/quick.h ../dos/src/shape_api.h ../../pi/src/glide_stream.h ../opengl/glide_calls.h ../opengl/GL/gl.h wgl.c glexports.py opengl32.lnk build/glide2x.lib
	@mkdir -p build/gl
	python3 ./glexports.py $(WATCOM)/lib386/nt/opengl32.lib build/gl
	$(OW) wcc386 $(GLFLAGS) -fo=build/gl/minigl.obj ../opengl/minigl.c
	$(OW) wcc386 $(GLFLAGS) -fo=build/gl/wgl.obj wgl.c
	$(OW) wcc386 $(GLFLAGS) -w0 -fo=build/gl/stubs.obj build/gl/stubs.c
	$(OW) wlink @opengl32.lnk libpath $(WATCOM)/lib386/nt libpath $(WATCOM)/lib386 name $@ file build/gl/minigl.obj,build/gl/wgl.obj,build/gl/stubs.obj library build/glide2x.lib
# Direct3D for games that never had a Glide version.
D3DFLAGS = $(patsubst -dMGL_DLL,,$(GLFLAGS)) -i=$(WATCOM)/h/nt/directx
build/ddraw.dll: ../direct3d/ddraw.c ../direct3d/d3d.c ../direct3d/dx.h ddraw.lnk build/glide2x.lib
	@mkdir -p build/dd
	$(OW) wcc386 $(D3DFLAGS) -fo=build/dd/ddraw.obj ../direct3d/ddraw.c
	$(OW) wcc386 $(D3DFLAGS) -fo=build/dd/d3d.obj ../direct3d/d3d.c
	$(OW) wlink @ddraw.lnk libpath $(WATCOM)/lib386/nt libpath $(WATCOM)/lib386 name $@ file build/dd/ddraw.obj,build/dd/d3d.obj library build/glide2x.lib

# The real DLL under Wine, set to act as Windows 98.
build/%.exe: tests/%.c build/glide2x.lib
	cd build && $(OW) wcl386 -q -s -l=nt -bt=nt -wcd=202 -fe=$*.exe ../$< glide2x.lib
build/d3dtest.exe: tests/d3dtest.c build/ddraw.dll
	cd build && $(OW) wcl386 -q -s -l=nt -bt=nt -i=$(WATCOM)/h/nt/directx -fe=d3dtest.exe ../$< $(WATCOM)/lib386/nt/ddraw.lib
build/card.dll: tests/card.c build/glide2x.lib
	cd build && $(OW) wcl386 -q -s -l=nt_dll -bt=nt -bd -wcd=202 -fe=card.dll ../$<
# The same DLLs in build/direct, calling the virtual card instead of using ports: for recording games where Wine cannot catch port instructions.
direct: all build/card.dll
	@mkdir -p build/direct/src && cp ../dos/src/*.[ch] hw_win.c build/direct/src/ && cp tests/direct/ports.h build/direct/src/
	cd build/direct && for f in $(SRC) hw_win; do $(OW) wcc386 $(filter-out $(INC),$(WFLAGS)) -wcd=202 -i=src -i=../../../../pi/src -i=../../../../firmware/src -fo=$$f.obj src/$$f.c || exit 1; done
	cd build/direct && $(OW) wlink @../../glide2x.lnk libpath $(WATCOM)/lib386/nt name glide2x.dll $(addprefix file ,$(SRC:%=%.obj) hw_win.obj) && cp ../card.dll ../ddraw.dll ../opengl32.dll .
test: all build/card.dll build/run.exe build/life.exe build/d3dtest.exe
	./tests/run_tests.sh build
test-direct: direct build/life.exe build/d3dtest.exe
	cp build/life.exe build/d3dtest.exe build/direct/
	DIRECT=1 ./tests/run_tests.sh build/direct
clean:
	rm -rf build
.PHONY: all direct test test-direct clean
