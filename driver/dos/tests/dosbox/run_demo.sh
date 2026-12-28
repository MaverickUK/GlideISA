#!/bin/bash
# Runs an independent 3dfx program with our real OVL, under real DOS/4GW, in DOSBox with the virtual card.
#   WATCOM=/path DOSBOX=/path/to/patched/dosbox ./run_demo.sh
# Fetches the demo (GPL) and 3dfx's headers from GitHub. Also needs xvfb, xdotool, python3-pil.
set -e; HERE=$(cd "$(dirname "$0")" && pwd); ROOT=$(cd "$HERE/../../../.." && pwd); W=$(mktemp -d); cd "$W"
export PATH=$WATCOM/binl64:$PATH INCLUDE=$WATCOM/h
git clone -q --depth 1 https://github.com/efliks/nostalgic-glide-demo d; git clone -q --depth 1 https://github.com/sezero/glide g; cd d
for h in glide.h glidesys.h glideutl.h 3dfx.h fxdll.h fxglob.h fxos.h sst1vid.h; do cp "$(find ../g/glide2x/sst1 ../g/swlibs -name $h | head -1)" glide/include/; done
rm -f glide2x.ovl; cp "$ROOT/prebuilt/GLIDE2X.OVL" .; cp "$WATCOM/binw/dos4gw.exe" DOS4GW.EXE; printf 'LOG=1\r\n' > GLIDEISA.CFG
python3 - <<'P'
from PIL import Image, ImageDraw
c = [(230,60,60),(60,200,90),(70,110,240),(240,190,40),(200,80,220),(60,210,220)]
for i, n in enumerate(['camino2','floor_g','metal','trak_g','univ42','univ43']):
    im = Image.new('P', (256, 256), i); im.putpalette(sum(map(list, c), []) + [255]*3 + [20,20,30] + [0]*744); d = ImageDraw.Draw(im)
    for k in range(64):
        if (k + k // 8) & 1: d.rectangle([k % 8 * 32, k // 8 * 32, k % 8 * 32 + 31, k // 8 * 32 + 31], fill=7)
    d.rectangle([80, 80, 176, 176], fill=6); im.save(f'assets/textures/{n}.pcx')
P
SRC="bitmap bumpmain bumpobj sys math3d rsglide template texman texglide envmap"
FN=$(for f in $SRC; do cat $f.c; done | grep -oE '\b(gr|gu)[A-Z0-9][A-Za-z0-9]*\s*\(' | tr -d ' (' | sort -u)
python3 "$HERE/make_stubs.py" "$HERE/../exports.txt" $FN > stubs.asm; wasm -q -fo=stubs.obj stubs.asm
for f in $SRC; do wcc386 -s -otexan -D__DOS32__ -w0 -fp5 -zq -5s -ei -mf -bt=dos -I./glide/include -I. -DGLIDE_BUILD -fo=$f.obj $f.c; done
for f in demo_main loadovl; do wcc386 -s -w1 -fp5 -zq -5s -ei -mf -bt=dos -I"$HERE" -I. -fo=$f.obj "$HERE/$f.c"; done
wlink option quiet option stack=64k option nocaseexact sys dos4g name cube2 $(for f in demo_main loadovl stubs $SRC; do echo file $f.obj; done)
printf '[sdl]\noutput=surface\n[dosbox]\nmemsize=16\n[cpu]\ncore=normal\ncycles=60000\n[mixer]\nnosound=true\n[autoexec]\nmount c .\nc:\ncube2.exe > OUT.TXT\nexit\n' > db.conf
export SDL_AUDIODRIVER=dummy GLIDEISA_STREAM=$PWD/cube.gs DOSBOX
xvfb-run -a bash -c '"$DOSBOX" -conf db.conf -noconsole >db.log 2>&1 & P=$!; sleep 6; xdotool key space; sleep 7; xdotool key space; sleep 7; xdotool key Escape; wait $P'
cat GLIDEISA.LOG; tail -1 OUT.TXT; echo "Now: $ROOT/pi/glide_pi --play $PWD/cube.gs"
