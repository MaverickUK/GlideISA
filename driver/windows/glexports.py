#!/usr/bin/env python3
"""glexports.py OPENGL32.LIB OUTDIR: every OpenGL 1.1 function has to be in opengl32.dll or some games will not start.
Writes stubs.c for the ones minigl.c does not have, and exports.lnk with the plain names Windows uses."""
import re, sys
here = __file__.rsplit('/', 1)[0] if '/' in __file__ else '.'
want = {n: int(b) for n, b in re.findall(rb'_(w?gl[A-Za-z0-9]+)@(\d+)', open(sys.argv[1], 'rb').read())}
want = {n.decode(): b if b % 4 == 0 and b < 100 else b // 10 for n, b in want.items()}      # the next byte can look like another digit
have = set(re.findall(r'\b(gl[A-Z0-9]\w*)\(', open(here + '/../opengl/GL/gl.h').read())) | set(re.findall(r'^W .*?\b(wgl\w+)\(', open(here + '/wgl.c').read(), re.M))
ext = {'glColorTableEXT': 24, 'gl3DfxSetPaletteEXT': 4, 'glLockArraysEXT': 8, 'glUnlockArraysEXT': 0, 'glSelectTextureSGIS': 4, 'glMTexCoord2fSGIS': 12, 'glActiveTextureARB': 4,
       'glClientActiveTextureARB': 4, 'glMultiTexCoord2fARB': 12, 'glMultiTexCoord2fvARB': 8, 'wglSwapIntervalEXT': 4,
       'wglChoosePixelFormat': 8, 'wglDescribePixelFormat': 16, 'wglGetPixelFormat': 4, 'wglSetPixelFormat': 12, 'wglSwapBuffers': 4, 'wglGetDefaultProcAddress': 4}      # for GDI32
lost = sorted(n for n in want if n not in have)
with open(sys.argv[2] + '/stubs.c', 'w') as f:
    f.write('/* Made by glexports.py: OpenGL calls that do nothing. */\n')
    for n in lost:
        f.write('int __stdcall %s(%s) { return 0; }\n' % (n, ', '.join('int a%d' % i for i in range(want[n] // 4)) or 'void'))
with open(sys.argv[2] + '/exports.lnk', 'w') as f:
    for n, b in sorted({**want, **ext}.items()): f.write("export %s='_%s@%d'\n" % (n, n, b))
print('opengl32: %d calls, %d of them do nothing' % (len({**want, **ext}), len(lost)))
