#!/usr/bin/env python3
"""compare.py REFERENCE_PREFIX STREAM.gs [SHEET.png]
Compares frames saved by dump_swap.c on another Glide driver with what glide_pi draws from our driver's stream.
Colours are averaged over 4x4 pixels first, because a Voodoo dithers. Needs opencv-python and numpy."""
import glob, os, subprocess, sys, tempfile
import cv2, numpy as np
def raw(p):
    d = np.fromfile(p, np.uint8); w, h = np.frombuffer(d[:8], np.uint32); v = np.frombuffer(d[8:], np.uint16).reshape(h, w).astype(int)
    return np.dstack([(v & 31) * 255 // 31, (v >> 5 & 63) * 255 // 63, (v >> 11) * 255 // 31]).astype(np.uint8)
pi = os.path.join(os.path.dirname(os.path.abspath(__file__)), '../../pi/glide_pi'); rows = []
with tempfile.TemporaryDirectory() as t:
    subprocess.run([pi, '--play', sys.argv[2], '--offscreen', '--shots', t + '/'], check=True)
    for p in sorted(glob.glob(sys.argv[1] + '*.raw')):
        n = int(p.split('.')[-2]); a = raw(p); b = cv2.imread(f'{t}/{n:04d}.ppm')
        if b is None or a.shape != b.shape: print(f'frame {n}: no match'); continue
        s = np.abs(cv2.blur(a, (4, 4)).astype(int) - cv2.blur(b, (4, 4)).astype(int)).max(2)
        print(f'frame {n}: {100 * (s > 20).mean():.2f}% of pixels differ'); rows.append(np.hstack([a, b, np.dstack([np.clip(s * 4, 0, 255).astype(np.uint8)] * 3)]))
if len(sys.argv) > 3 and rows: cv2.imwrite(sys.argv[3], np.vstack(rows[:12]))
