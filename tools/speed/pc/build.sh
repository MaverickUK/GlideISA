#!/bin/sh
# WATCOM=/path/to/watcom [BUS=-DWITH_BUS] ./build.sh [NAME [driver source folder [label]]]: builds build/NAME.EXE from the driver's own source. One file, with its extender (DOS/32A) inside.
set -e
cd "$(dirname "$0")"; NAME=${1:-PCSPEED}; TOP=$(cd ../../.. && pwd); SRC=${2:-$TOP/driver/dos/src}; LABEL=${3:-"this version"}
export WATCOM INCLUDE="$WATCOM/h" PATH="$WATCOM/binl64:$PATH:$WATCOM/binw"
B=build/$NAME; mkdir -p "$B"
python3 "$TOP/driver/dos/tests/protos.py" "$SRC"/stream.c "$SRC"/draw.c "$SRC"/tex.c "$SRC"/lfb.c "$SRC"/gu.c "$SRC"/api.c | sed -E 's/(_?g[ru][A-Z][A-Za-z0-9]*\()/__stdcall \1/' > "$B/protos.h"
I="-i=$SRC -i=$TOP/pi/src -i=$TOP/firmware/src -i=$B"; F="-bt=dos -mf -5s -ox -s -fp5 -fpi87 -zastd=c99 -zq -wx -we -ei -j"
for f in stream draw tex lfb gu api; do wcc386 $F -bd -zl -zls $I -fo="$B/$f.obj" "$SRC/$f.c"; done
wcc386 $F $I $BUS "-DBUILD=\"$LABEL\"" -fo="$B/pcspeed.obj" pcspeed.c
MAIN="$B/pcspeed.obj"
if [ -n "$GL" ]; then           # GL=1: GLSPEED, the driver with our OpenGL layer on top, compiled in as well. The layer comes from GLSRC
    GLSRC=${GLSRC:-$TOP/driver/opengl}; printf '#define MGL_DLL\n#define __declspec(x)\n#include "%s"\n' "$GLSRC/minigl.c" > "$B/mgl.c"
    G="-bt=dos -mf -5s -otexl+ -s -fp5 -fpi87 -zq -w3 -ei -j -i=$GLSRC $I"
    wcc386 $G -fo="$B/mgl.obj" "$B/mgl.c"; wcc386 $F -w0 -i="$GLSRC" $I "-DBUILD=\"$LABEL\"" -fo="$B/glspeed.obj" glspeed.c; MAIN="$B/glspeed.obj","$B/mgl.obj"
fi
wlink option quiet option map="$B/$NAME.map" system dos32a option stack=32k name "build/$NAME.EXE" file $MAIN,"$B/stream.obj","$B/draw.obj","$B/tex.obj","$B/lfb.obj","$B/gu.obj","$B/api.obj"
