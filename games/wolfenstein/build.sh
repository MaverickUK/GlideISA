#!/bin/bash
# Builds wolfsim on Linux from Wolfenstein 3D's released source (by way of Wolf4SDL) and our renderer in ../lit.
#   ./build.sh DATA            DATA: the folder with your own copy of the game (*.wl6, names in small letters). Builds into ./build
set -e; HERE=$(cd "$(dirname "$0")" && pwd); OUT=$HERE/build; DATA=${1:?the folder with the .wl6 files}; PI=$HERE/../../pi; REV=dc8b250af35fb0ace68db5eb879490b50068c20e
mkdir -p "$OUT/o"
if [ ! -d "$OUT/wolf" ]; then curl -fsSL https://github.com/KS-Presto/Wolf4SDL/archive/$REV.tar.gz -o "$OUT/wolf.tgz"; mkdir "$OUT/wolf.new"; tar xzf "$OUT/wolf.tgz" -C "$OUT/wolf.new" --strip-components=1; mv "$OUT/wolf.new" "$OUT/wolf"; fi
# The engine's own routine reads only the demos of 1.4. Ours reads the older ones too
sed -i 's/^void PollControls (void)/void PollControls_1_4 (void)/' "$OUT/wolf/wl_play.c"
# It also measures a buffer that nothing has been written to yet, which leaves numbers blank in the status bar
sed -i 's/int len = strlen(string) + 1;/int len = 10;/' "$OUT/wolf/wl_def.h"
# The names of the pictures differ between releases, so the data decides which to build
case $(wc -c < "$DATA/vgahead.wl6" | tr -d ' ') in 477) VER=-DAPOGEE_1_1;; 486) VER=;; 450) VER=-DGOODTIMES;; *) echo "Not a full Wolfenstein 3D 1.1, 1.2 or 1.4"; exit 1;; esac
[ "$(cat "$OUT/ver" 2>/dev/null)" = "v$VER" ] || rm -f "$OUT"/o/*.o; echo "v$VER" > "$OUT/ver"
export W=$OUT/wolf OUT CF="-O2 -w -fsigned-char -std=gnu99 -DVERSIONALREADYCHOSEN -DCARMACIZED $VER -I$HERE/src -I$OUT/wolf"
(cd "$W" && ls id_*.c wl_*.c signon.c) | grep -v '^id_sd' | sed 's/\.c$//' | xargs -P "$(nproc)" -I{} sh -c 'm=; [ {} = wl_main ] && m=-Dmain=wolf_main; [ -f "$OUT/o/{}.o" ] || gcc $CF $m -c "$W/{}.c" -o "$OUT/o/{}.o"'
python3 - "$HERE/../lit/page.html" "$PI/web/icon.png" > "$OUT/page.h" <<'P'
import json, sys
print('static const char web_page[] =\n' + '\n'.join(json.dumps(l) for l in open(sys.argv[1], encoding='utf-8')) + ';')
print('static const unsigned char web_icon[] = { %s };' % ','.join(map(str, open(sys.argv[2], 'rb').read())))
P
gcc -O2 -Wall -I/usr/include/libdrm -c "$PI/src/output.c" -o "$OUT/o/output_.o"
gcc -O2 -Wall -I"$OUT" -c "$HERE/../lit/tune.c" -o "$OUT/o/tune.o"
gcc $CF -c "$HERE/src/wolfsim.c" -o "$OUT/o/wolfsim.o"
gcc -Wl,--wrap=ThreeDRefresh -Wl,--wrap=PlayDemo -Wl,--wrap=IN_Ack -Wl,--wrap=IN_UserInput -o "$OUT/wolfsim" "$OUT"/o/*.o -lEGL -lGLESv2 -lgbm -ldrm -lm -lpthread; ls -la "$OUT/wolfsim"
