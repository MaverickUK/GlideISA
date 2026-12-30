#!/bin/bash
# Works GLIDESET.EXE with a mouse under Wine set to Windows 98, and checks the files it leaves. Needs Wine (32-bit), Xvfb and xdotool.
# WAIT=15 gives a slow computer more seconds to open the window.
cd "$(dirname "$0")/.." || exit 1
T=$(mktemp -d); D=:$((RANDOM % 300 + 100)); WINE=${WINE:-$(command -v wine || echo /usr/lib/wine/wine)}; SRV=${WINESERVER:-$(command -v wineserver || echo /usr/lib/wine/wineserver)}
export HOME=$T DISPLAY=$D WINEPREFIX=$T/w WINEARCH=win32 WINEDEBUG=-all
Xvfb $D -screen 0 800x600x24 -noreset -extension MIT-SHM >/dev/null 2>&1 & X=$!; trap '"$SRV" -k 2>/dev/null; kill $X 2>/dev/null; sleep 1; rm -rf "$T"' EXIT; for i in 1 2 3 4 5 6 7 8 9; do sleep 1; xdotool getdisplaygeometry >/dev/null 2>&1 && break; done; xdotool getdisplaygeometry >/dev/null || { echo "Xvfb does not start: nothing tested"; exit 2; }
W() { env -i HOME=$HOME PATH=$PATH DISPLAY=$DISPLAY WINEPREFIX=$WINEPREFIX WINEARCH=win32 WINEDEBUG=-all "$WINE" "$@" >/dev/null 2>&1; }
W wineboot -i; W reg add 'HKCU\Software\Wine' /v Version /d win98 /f
C=$T/w/drive_c; mkdir -p $C/glide $C/quake $C/raider; cp build/GLIDESET.EXE $C/glide/
printf '; Mine\r\nAA=TBUFFER\r\nMYLINE=7\r\n' > $C/raider/GLIDEISA.CFG; printf '[Games]\r\n1=C:\\quake\r\n2=C:\\raider\r\n' > $C/windows/GLIDEISA.INI
fail=0; n=0
use() { local a=$1 s; shift; (cd $C/glide && W explorer /desktop=g,800x600 'C:\glide\GLIDESET.EXE' $a) & sleep ${WAIT:-6}; for s in "$@"; do case $s in key:*) xdotool key ${s#key:};; *) xdotool mousemove ${s%,*} ${s#*,} click 1;; esac; sleep .7; done; [ -n "$SHOTS" ] && import -window root "$SHOTS/win$n.png"; "$SRV" -k; sleep 1; }
is() { n=$((n + 1)); local got=none; [ -f "$2" ] && got=$(tr "\r\n" " |" < "$2"); [ "$got" = "$3" ] || { echo "FAILED: $1: expected '$3', got '$got'"; fail=$((fail + 1)); }; }
QUALITY=163,118 COLOUR=266,118 APPLY=652,508 CANCEL=571,508 QUAKE=200,196 RAIDER=200,209 FOR_ALL=396,373
use /page:1 305,231 $APPLY;                          is "All games, T-Buffer" $C/windows/GLIDEISA.CFG "AA=TBUFFER |"
use /page:9 $QUAKE $COLOUR 138,178 $APPLY;           is "a game starts from the shared ones" $C/quake/GLIDEISA.CFG "AUTHENTIC=1 |"; is "and leaves them alone" $C/windows/GLIDEISA.CFG "AA=TBUFFER |"
use /page:9 $RAIDER $QUALITY 305,196 $APPLY;         is "keeps the player's lines" $C/raider/GLIDEISA.CFG "; Mine |MYLINE=7 |AA=FXAA |"
use /page:9 $RAIDER $QUALITY 305,213 $CANCEL;        is "Cancel" $C/raider/GLIDEISA.CFG "; Mine |MYLINE=7 |AA=FXAA |"
use /page:4 362,180 key:Down key:Down key:Down key:Return $APPLY; is "picture style" $C/windows/GLIDEISA.CFG "AA=TBUFFER |STYLE=AMBER |"
use /page:9 $QUAKE $FOR_ALL $APPLY;                  is "back to the shared ones" $C/quake/GLIDEISA.CFG none
use /page:9 $RAIDER $FOR_ALL $APPLY;                 is "nothing left in the way" $C/raider/GLIDEISA.CFG none; is "the player's file is kept" $C/raider/GLIDEISA.OLD "; Mine |MYLINE=7 |AA=FXAA |"
use /page:8 350,199 key:Right 640,199 key:Right $APPLY; is "overclocking" $C/windows/GLIDEISA.CFG "AA=TBUFFER |STYLE=AMBER |PISPEED=1125 |PIGRAPHICS=350 |"
use /page:8 163,508 $APPLY;                          is "and back to normal" $C/windows/GLIDEISA.CFG "AA=TBUFFER |STYLE=AMBER |"
use /page:1 163,508 $APPLY;                          is "Restore Defaults, this page only" $C/windows/GLIDEISA.CFG "STYLE=AMBER |"
echo "GLIDESET.EXE: $n checks, $fail failed"; exit $((fail > 0))
