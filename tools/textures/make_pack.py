#!/usr/bin/env python3
"""make_pack.py MODEL IN OUT: enlarges a game's textures four times with a Real-ESRGAN network, on a PC, into a pack for glide_pi.

  glide_pi --play game.gs --offscreen --lab DUMP=in      saves the textures a recording uses (or play the game with it)
  make_pack.py models/realesrgan-x4plus in out           MODEL without .param and .bin, from Real-ESRGAN's ncnn release (BSD-3-Clause)
  glide_pi ... --lab PACK=out

Needs numpy, pillow and ncnn. The files are PAM (RGBA), named after the contents of the game's own texture, so they can also be repainted by hand."""
import os, sys, time
import numpy as np, ncnn
from PIL import Image
PAD = 12
def load(p):
    d = open(p, 'rb').read(); head, px = d.split(b'ENDHDR\n', 1); h = dict(l.split(b' ', 1) for l in head.split(b'\n')[1:] if b' ' in l)
    return np.frombuffer(px, np.uint8).reshape(int(h[b'HEIGHT']), int(h[b'WIDTH']), 4)
def save(p, a):
    open(p, 'wb').write(b'P7\nWIDTH %d\nHEIGHT %d\nDEPTH 4\nMAXVAL 255\nTUPLTYPE RGB_ALPHA\nENDHDR\n' % (a.shape[1], a.shape[0]) + a.astype(np.uint8).tobytes())
def main(model, src, out):
    net = ncnn.Net(); net.opt.num_threads = os.cpu_count(); net.load_param(model + '.param'); net.load_model(model + '.bin'); os.makedirs(out, exist_ok=True)
    for f in sorted(os.listdir(src)):
        a = load(os.path.join(src, f)); h, w = a.shape[:2]
        if os.path.exists(os.path.join(out, f)) or h * w < 4096 or a[..., :3].std() < 1: continue          # nothing to gain
        t = time.time(); x = np.pad(a[..., :3], ((PAD, PAD), (PAD, PAD), (0, 0)), 'wrap').astype(np.float32) / 255      # textures repeat: no seam
        x = np.ascontiguousarray(x.transpose(2, 0, 1)); m = ncnn.Mat(x).clone()          # a copy: ncnn does not keep x alive
        ex = net.create_extractor(); ex.input('data', m); _, y = ex.extract('output')
        y = np.array(y).transpose(1, 2, 0)[PAD * 4:-PAD * 4, PAD * 4:-PAD * 4]; o = np.zeros((h * 4, w * 4, 4)); o[..., :3] = np.clip(y, 0, 1) * 255 + 0.5
        small = o[..., :3].reshape(h, 4, w, 4, 3).mean((1, 3)); wrong = np.abs(small - a[..., :3]).mean()
        if not wrong < 14: print(f, 'left out: the result does not look like the original (%.0f)' % wrong, flush=True); continue
        # Keep the game's own colours: only the detail is new.
        fix = np.asarray(Image.fromarray(np.clip((a[..., :3] - small) / 2 + 128, 0, 255).astype(np.uint8)).resize((w * 4, h * 4), Image.BICUBIC), float) - 128
        o[..., :3] = np.clip(o[..., :3] + fix * 2 * 0.7, 0, 255); o[..., 3] = np.asarray(Image.fromarray(a[..., 3]).resize((w * 4, h * 4), Image.BICUBIC))
        save(os.path.join(out, f), o); print(f, '%dx%d' % (w, h), '%.1f s' % (time.time() - t), flush=True)
if __name__ == '__main__':
    if len(sys.argv) != 4: sys.exit(__doc__)
    main(*sys.argv[1:])
