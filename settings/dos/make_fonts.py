#!/usr/bin/env python3
"""make_fonts.py FOLDER > fonts.c: X11's Adobe Helvetica (xfonts-100dpi, its licence is in the output) as C tables."""
import gzip, io, sys
from PIL import PcfFontFile
print('/* Made by make_fonts.py from X11\'s 100 dpi Helvetica.\n * Copyright 1984-1989, 1994 Adobe Systems Incorporated. Copyright 1988, 1994 Digital Equipment Corporation.\n'
      ' * Adobe is a trademark of Adobe Systems Incorporated which may be registered in certain jurisdictions.\n'
      ' * Permission to use these trademarks is hereby granted only in association with the images described in this file.\n'
      ' * Permission to use, copy, modify, distribute and sell this software and its documentation for any purpose and without fee is hereby\n'
      ' * granted, provided that the above copyright notices appear in all copies and that both those copyright notices and this permission\n'
      ' * notice appear in supporting documentation, and that the names of Adobe Systems and Digital Equipment Corporation not be used in\n'
      ' * advertising or publicity pertaining to distribution of the software without specific, written prior permission. Adobe Systems and\n'
      ' * Digital Equipment Corporation make no representations about the suitability of this software for any purpose. It is provided "as is"\n'
      ' * without express or implied warranty. */\n#include "fonts.h"')
for name, f in (('plain', 'helvR08'), ('bold', 'helvB08'), ('big', 'helvB14')):
    p = PcfFontFile.PcfFontFile(io.BytesIO(gzip.open(f'{sys.argv[1]}/{f}-ISO8859-1.pcf.gz').read())); g = [p.glyph[c] for c in range(32, 127)]
    up = max(-x[1][1] for x in g); down = max(x[1][3] for x in g); data = []; at = []; w = []
    for (dx, _), (x0, y0, x1, y1), _, im in g:
        at.append(len(data)); w.append(dx); n = (dx + 7) // 8
        for y in range(-up, down):
            bits = 0
            for x in range(dx):
                sx, sy = x - x0, y - y0
                if 0 <= sx < x1 - x0 and 0 <= sy < y1 - y0 and im.getpixel((sx, sy)): bits |= 1 << (n * 8 - 1 - x)
            data += bits.to_bytes(n, 'big')
    print(f'static const unsigned char {name}_w[95] = {{ {", ".join(map(str, w))} }};\nstatic const unsigned short {name}_at[95] = {{ {", ".join(map(str, at))} }};\nstatic const unsigned char {name}_bits[] = {{')
    for i in range(0, len(data), 40): print('  ' + ','.join(map(str, data[i:i + 40])) + ',')
    print(f'}};\nconst font_t font_{name} = {{ {up + down}, {up}, {name}_w, {name}_at, {name}_bits }};')
