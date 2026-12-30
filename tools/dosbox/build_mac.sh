#!/bin/bash
# build_mac.sh: build DOSBox with the virtual card on a Mac with Apple's own processor, into build/. Takes a few minutes. Needs: brew install sdl2 cmake autoconf automake
# 0.74-3 cannot translate programs for this processor, and is then too slow. So this is DOSBox's later source, with SDL 1.2 played by SDL 2.
set -e; cd "$(dirname "$0")"; here=$PWD; w=${WORK:-$here/build/source}; mkdir -p "$w" build/lib build/games; cd "$w"
get() { [ -d "$1" ] || { mkdir "$1.new"; curl -sSfL "$2" | tar xz --strip-components 1 -C "$1.new"; [ -z "$3" ] || patch -d "$1.new" -p1 < "$3"; mv "$1.new" "$1"; }; }
rm -rf ./*.new; get sdl12 https://github.com/libsdl-org/sdl12-compat/archive/refs/tags/release-1.2.68.tar.gz
get dosbox https://github.com/dosbox-staging/dosbox-staging/archive/refs/heads/svn/trunk.tar.gz "$here/dosbox-svn.patch"
[ -x sdl/bin/sdl-config ] || { cmake -S sdl12 -B sdl12/b -DCMAKE_BUILD_TYPE=Release -DSDL12TESTS=OFF -DCMAKE_INSTALL_PREFIX="$w/sdl"; cmake --build sdl12/b -j4; cmake --install sdl12/b; }
cp "$here/glideisa.cpp" dosbox/src/hardware/; cd dosbox; export PATH=$w/sdl/bin:$PATH
# configure cannot run its size tests with old C on a new compiler, so it is told the sizes
[ -f Makefile ] || { ./autogen.sh; ./configure --disable-opengl --disable-sdltest --with-sdl-prefix="$w/sdl" --build=aarch64-apple-darwin CFLAGS='-O3 -w -std=gnu89' CXXFLAGS='-O3 -std=gnu++98 -fpermissive -w' \
    ac_cv_sizeof_unsigned_char=1 ac_cv_sizeof_unsigned_short=2 ac_cv_sizeof_unsigned_int=4 ac_cv_sizeof_unsigned_long=8 ac_cv_sizeof_unsigned_long_long=8 ac_cv_sizeof_int_p=8; }
make -j4; cd "$here/build"; cp "$w/dosbox/src/dosbox" .; cp "$w/sdl/lib/libSDL-1.2.0.dylib" lib/; ln -sf "$(brew --prefix)/lib/libSDL2-2.0.0.dylib" lib/
install_name_tool -add_rpath @executable_path/lib dosbox; codesign -f -s - dosbox; echo "Built $PWD/dosbox"
