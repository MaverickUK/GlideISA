#!/bin/bash
# Works GLIDMIND.EXE from the keyboard in DOSBox and checks the files it leaves. Needs DOSBox, Xvfb and xdotool.
cd "$(dirname "$0")/.." || exit 1
T=$(mktemp -d); export DISPLAY=:$((RANDOM % 300 + 500)) SDL_AUDIODRIVER=dummy HOME=$T; Xvfb $DISPLAY -screen 0 800x600x24 >/dev/null 2>&1 & X=$!; trap 'kill $X 2>/dev/null; rm -rf "$T"' EXIT; for i in 1 2 3 4 5 6 7 8 9; do sleep 1; xdotool getdisplaygeometry >/dev/null 2>&1 && break; done
mkdir -p $T/c/GLIDE $T/c/QUAKE $T/c/RAIDER; cp "${1:-build/GLIDMIND.EXE}" $T/c/GLIDE/GLIDMIND.EXE; printf '; Mine\r\nAA=TBUFFER\r\nMYLINE=7\r\n' > $T/c/RAIDER/GLIDEISA.CFG
n=0; fail=0
use() { local a=$1 m=$2 k; shift 2; printf '[sdl]\noutput=surface\n[dosbox]\nmachine=%s\n[cpu]\ncore=auto\ncycles=max\n[autoexec]\nmount c %s\nc:\ncd \\GLIDE\nGLIDMIND %s\necho LEFT > \\DONE.TXT\n' $m $T/c "$a" > $T/conf; rm -f $T/c/DONE.TXT
  dosbox -conf $T/conf >/dev/null 2>&1 & local P=$!; sleep 5; local W; W=$(xdotool search --class dosbox | tail -1); xdotool windowfocus $W 2>/dev/null; for k in "$@"; do xdotool key --window $W --delay 60 $k; sleep .4; done; for k in $(seq 40); do [ -f $T/c/DONE.TXT ] && break; sleep .5; done; n=$((n + 1)); [ -f $T/c/DONE.TXT ] || { echo "FAILED: did not return to DOS ($a)"; fail=$((fail + 1)); }; kill $P 2>/dev/null; wait $P 2>/dev/null; }
is() { n=$((n + 1)); local got=none; [ -f "$2" ] && got=$(tr '\r\n' ' |' < "$2"); [ "$got" = "$3" ] || { echo "FAILED: $1: expected '$3', got '$got'"; fail=$((fail + 1)); }; }
use 'C:\QUAKE' svga_s3 2 Down Right F10 F3;     is "one setting" $T/c/QUAKE/GLIDEISA.CFG "AA=FXAA |"
use 'C:\QUAKE /16' svga_s3 3 Right F10 F3;      is "in 16-bit colour" $T/c/QUAKE/GLIDEISA.CFG "AUTHENTIC=1 |"
use 'C:\RAIDER /8' svga_s3 2 Down Right F10 F3; is "the player's lines" $T/c/RAIDER/GLIDEISA.CFG "; Mine |MYLINE=7 |"
use 'C:\QUAKE' vgaonly 2 Down Right F3 n;       is "leaving without saving, plain VGA" $T/c/QUAKE/GLIDEISA.CFG "AUTHENTIC=1 |"
use 'C:\QUAKE' svga_s3 7 Left Right Right Right Down Right Right Right Right Right Left F10 F3; is "overclocking, and the sliders stop at their ends" $T/c/QUAKE/GLIDEISA.CFG "AUTHENTIC=1 |PISPEED=1075 |PIGRAPHICS=375 |"
use 'C:\QUAKE' svga_s3 7 F9 F10 F3;             is "and the defaults" $T/c/QUAKE/GLIDEISA.CFG ""
echo "GLIDMIND.EXE: $n checks, $fail failed"; exit $((fail > 0))
