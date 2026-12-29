#!/bin/bash
# d3dcompare.sh [SCENES]: the same Direct3D program on Wine's own Direct3D and on our ddraw.dll, side by side. Needs OpenGL for Wine,
# pi/glide_pi, Python with numpy and Pillow. Pictures (Wine, ours, difference times 4) go to build/d3d/cmp*.png.
[ "$DISPLAY" ] || exec xvfb-run -a -s '-screen 0 1024x768x24 +extension GLX' "$0" "$@"
cd "$(dirname "$0")/.." || exit 1; B=$PWD/build; PI=$PWD/../../pi/glide_pi; O=$B/d3d; rm -rf "$O"; mkdir -p "$O/wine" "$O/ours"
export WINEPREFIX=$B/wine WINEARCH=win32 WINEDEBUG=-all WINE_D3D_CONFIG="renderer=gl" XDG_RUNTIME_DIR=${XDG_RUNTIME_DIR:-$O}; W=$(command -v wine); [ -x /usr/lib/wine/wine ] && W=/usr/lib/wine/wine
cp "$B/d3dtest.exe" "$O/wine"; cp "$B"/{d3dtest.exe,run.exe,card.dll,glide2x.dll,ddraw.dll} "$O/ours"
$W reg add 'HKCU\Software\Wine\Explorer' /v Desktop /d Default /f >/dev/null 2>&1; $W reg add 'HKCU\Software\Wine\Explorer\Desktops' /v Default /d 1024x768 /f >/dev/null 2>&1     # it changes the screen mode
for n in ${@:-0 1 2 3 4 5 6 7}; do
    cd "$O/wine"; WINEDLLOVERRIDES="ddraw=b" timeout 60 $W d3dtest.exe $n $n.raw >>../log.txt 2>&1
    cd "$O/ours"; GLIDEISA_STREAM="Z:$(tr / '\\' <<<"$PWD/$n.gs")" WINEDLLOVERRIDES="ddraw=n,b" timeout 60 $W run.exe d3dtest.exe $n >/dev/null 2>&1; "$PI" --play $n.gs --offscreen --frames 2 --shot $n.ppm
    cd "$O"; python3 - $n <<'P'
import sys, numpy as np
from PIL import Image
n = sys.argv[1]; a = np.fromfile('wine/%s.raw' % n, '<u2').reshape(480, 640)
r = np.stack([(a >> 11) * 255 // 31, (a >> 5 & 63) * 255 // 63, (a & 31) * 255 // 31], 2).astype(int)
o = np.array(Image.open('ours/%s.ppm' % n).convert('RGB')).astype(int); d = abs(r - o).max(2)
print('scene %s: %.1f%% of the pixels are off by more than 16 of 255' % (n, (d > 16).mean() * 100))
Image.fromarray(np.hstack([r, o, np.repeat(np.minimum(d * 4, 255)[:, :, None], 3, 2)]).astype('uint8')).save('cmp%s.png' % n)
P
done
