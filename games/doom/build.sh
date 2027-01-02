#!/bin/bash
# Builds doomsim on Linux from Doom's released source (by way of doomgeneric) and our renderer in src/.
#   ./build.sh [folder]        default folder: build
set -e; HERE=$(cd "$(dirname "$0")" && pwd); OUT=${1:-$HERE/build}; PI=$HERE/../../pi/src; REV=e257a09527062bfb986b6e5e0780839b6cbd5b71
mkdir -p "$OUT/o"
if [ ! -d "$OUT/dg" ]; then curl -fsSL https://github.com/ozkl/doomgeneric/archive/$REV.tar.gz -o "$OUT/dg.tgz"; mkdir "$OUT/dg.new"; tar xzf "$OUT/dg.tgz" -C "$OUT/dg.new" --strip-components=1; mv "$OUT/dg.new" "$OUT/dg"; fi
G=$OUT/dg/doomgeneric; export G OUT
grep '^SRC_DOOM' "$G/Makefile" | tr ' ' '\n' | grep '\.o$' | sed 's/\.o$//' | grep -v doomgeneric_xlib |
    xargs -P "$(nproc)" -I{} sh -c '[ -f "$OUT/o/{}.o" ] || gcc -O2 -w -DNORMALUNIX -DLINUX -D_DEFAULT_SOURCE -I"$G" -c "$G/{}.c" -o "$OUT/o/{}.o"'
gcc -O2 -Wall -I/usr/include/libdrm -c "$PI/output.c" -o "$OUT/o/output_.o"
python3 - "$HERE/../lit/page.html" "$PI/../web/icon.png" > "$OUT/page.h" <<'P'
import json, sys
print('static const char web_page[] =\n' + '\n'.join(json.dumps(l) for l in open(sys.argv[1], encoding='utf-8')) + ';')
print('static const unsigned char web_icon[] = { %s };' % ','.join(map(str, open(sys.argv[2], 'rb').read())))
P
gcc -O2 -Wall -I"$OUT" -c "$HERE/../lit/tune.c" -o "$OUT/o/tune.o"
gcc -O2 -Wall -Wno-unused -Wno-misleading-indentation -I"$G" -I"$PI" -c "$HERE/src/doomsim.c" -o "$OUT/o/doomsim.o"
gcc -Wl,--wrap=R_RenderPlayerView -Wl,--wrap=D_DoAdvanceDemo -o "$OUT/doomsim" "$OUT"/o/*.o -lEGL -lGLESv2 -lgbm -ldrm -lm -lpthread; ls -la "$OUT/doomsim"
