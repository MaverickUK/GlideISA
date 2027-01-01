#!/bin/bash
# The real glide2x.dll under Wine set to Windows 98, with a virtual card. Needs 32-bit Wine and xvfb. Usage: run_tests.sh BUILD_FOLDER
# With a "make direct" build, for a Wine that cannot catch port instructions: DIRECT=1 run_tests.sh build/direct. The no-card step is left out there.
# The answer is the tests' own: an emulated X server may crash as it closes, and xvfb-run would report that.
if [ ! "$DISPLAY" ]; then export ANSWER=$(mktemp); xvfb-run -a "$0" "$1"; bad=$(<"$ANSWER"); rm "$ANSWER"; [ "$bad" ] || echo "FAIL the tests did not reach the end"; exit ${bad:-1}; fi
cd "$1" || exit 1; export WINEPREFIX=$PWD/wine WINEARCH=win32 WINEDEBUG=-all XDG_RUNTIME_DIR=${XDG_RUNTIME_DIR:-$PWD}; bad=0
W=$(command -v wine); [ -x /usr/lib/wine/wine ] && W=/usr/lib/wine/wine
w() { "$W" "$@" 2>/dev/null | tr -d '\r'; }
RUN=run.exe; [ "$DIRECT" ] && { RUN=; export WINEDLLOVERRIDES="ddraw,glide2x=n,b"; }
version() { w reg add 'HKCU\Software\Wine' /v Version /d "$1" /f >/dev/null; }
want() { if grep -q "$2" <<<"$3"; then echo "ok   $1"; else echo "FAIL $1: $3"; bad=1; fi; }
stream() { export GLIDEISA_STREAM="Z:$(tr / '\\' <<<"$PWD/$1")"; }
version win98; echo LOG=1 > GLIDEISA.CFG
[ "$DIRECT" ] || { unset GLIDEISA_STREAM;             want "no card, answer" "no card" "$(w life.exe)"; want "no card, log" "No Glide ISA card" "$(<GLIDEISA.LOG)"; }
stream a.gs;                       want "opens" "opened" "$(w $RUN life.exe)"; want "log" "frames 5" "$(<GLIDEISA.LOG)"
want "leaves a black screen after a game that just quits" "^5 clears and swaps, then black: True" "$(python3 - a.gs <<'P'
import struct, sys
d = open(sys.argv[1], 'rb').read(); i = 0; o = []
while i + 4 <= len(d):
    h = struct.unpack_from('<I', d, i)[0]; n = h & 0xffff
    if h >> 24 in (2, 3): o.append((h >> 24, struct.unpack_from('<I', d, i + 4)[0] & 0xffffff))
    i += 4 + 4 * n
print(len(o) // 2 - 1, 'clears and swaps, then black:', o[-2:] == [(3, 0), (2, 0)] and i == len(d))
P
)"
cp GLIDEISA.CFG keep.cfg; rm GLIDEISA.CFG; printf 'AA=4\r\nBLOOM=1\r\n' > wine/drive_c/windows/GLIDEISA.CFG; stream c.gs; w $RUN life.exe >/dev/null
want "settings for all games, from the Windows folder" "13000001 00010002" "$(od -An -tx4 -j16 -N8 c.gs)"
printf 'AA=FXAA\r\n' > GLIDEISA.CFG; stream c.gs; w $RUN life.exe >/dev/null; want "a game's own settings come first" "13000001 00000001" "$(od -An -tx4 -j16 -N8 c.gs)"
want "the start-up animation, after them" "14000001 00000001" "$(od -An -tx4 -j24 -N8 c.gs)"; printf 'INTRO=OFF\r\n' > GLIDEISA.CFG; rm -f c.gs; stream c.gs; w $RUN life.exe >/dev/null; want "and without it" "^[1-9][0-9]* bytes, 0$" "$(echo $(wc -c < c.gs) bytes, $(od -An -v -tx4 -w4 c.gs | grep -c 14000001))"
printf 'AA=FXAA\r\nPISPEED=FAST\r\n' > GLIDEISA.CFG; stream c.gs; w $RUN life.exe >/dev/null; want "the Pi's speed" "15000001 0000044c" "$(od -An -tx4 -j24 -N8 c.gs)"
rm wine/drive_c/windows/GLIDEISA.CFG; mv keep.cfg GLIDEISA.CFG
(w $RUN life.exe hold >/dev/null &); sleep 2; stream b.gs
want "a second program is refused" "not opened" "$(w $RUN life.exe)"; want "and told why" "Another program" "$(<GLIDEISA.LOG)"; sleep 4
want "then allowed" "opened" "$(w $RUN life.exe)"
for n in 0 1 2 3 4 5 6 7; do stream d.gs; want "Direct3D, scene $n" "scene $n ok" "$(WINEDLLOVERRIDES="ddraw,glide2x=n,b" w $RUN d3dtest.exe $n)"; done
version nt40;                      want "Windows NT, answer" "no card" "$(w $RUN life.exe)"; want "Windows NT, log" "needs Windows 95" "$(<GLIDEISA.LOG)"; version win98
[ "$ANSWER" ] && echo $bad > "$ANSWER"
exit $bad
