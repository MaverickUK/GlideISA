#!/usr/bin/env python3
"""badge.py: makes src/badge.h, the "Glide ISA ON / OFF" badge for the monitor. Needs Google Chrome and ffmpeg; only to be run again when the badge changes.
16 colours, runs of up to 16: each byte is (run - 1) << 4 | colour. Colour 0 is see-through."""
import collections, os, re, subprocess, sys, tempfile
here = os.path.dirname(os.path.abspath(__file__)); H = 88; S = H / 68
chrome = os.environ.get('CHROME', '/Applications/Google Chrome.app/Contents/MacOS/Google Chrome')
path = re.search(r'<svg id="slice".*?</svg>', open(here + '/../web/page.html').read(), re.S).group(0).replace('id="slice"', 'class="s"')
css = '''body{margin:0;background:transparent}.b{display:inline-flex;align-items:center;height:68px;border-radius:5px;overflow:hidden;font-family:Arial}
.s{height:42px;margin:0 12px 0 16px}.n{font:900 30px Arial;letter-spacing:.5px;margin-right:18px;white-space:nowrap}.t{font:italic 900 46px Arial;height:68px;line-height:68px;padding:0 20px}
.off{background:#26282a;color:#a9acae}.off .s{fill:#a9acae}.off .t{background:#55585b;color:#d5d7d8}.on{background:#04160d;color:#f4f3ea}.on .s,.on b{fill:#e0b04a;color:#e0b04a}.on .t{background:#e0b04a;color:#04160d}'''
out = ['// Made by tools/badge.py. Do not edit.', '#pragma once', '#include <stdint.h>', '#define BADGE_H %d' % H]
for state, wide in (('off', 386), ('on', 364)):
    with tempfile.TemporaryDirectory() as t:
        W = int(wide * S) // 2 * 2
        open(t + '/b.html', 'w').write('<!doctype html><style>%s</style><div class="b %s" style="width:%dpx">%s<span class="n">GLIDE <b>ISA</b></span><span class="t" style="flex:1">%s</span></div>' % (css, state, wide, path, state.upper()))
        subprocess.run([chrome, '--headless', '--disable-gpu', '--hide-scrollbars', '--default-background-color=00000000', '--force-device-scale-factor=%f' % S, '--window-size=600,100', '--screenshot=' + t + '/b.png', 'file://' + t + '/b.html'], check=True, capture_output=True)
        px = subprocess.run(['ffmpeg', '-v', 'error', '-i', t + '/b.png', '-vf', 'crop=%d:%d:0:0' % (W, H), '-f', 'rawvideo', '-pix_fmt', 'rgba', '-'], check=True, capture_output=True).stdout
    assert len(px) == W * H * 4, len(px)
    P = [None if px[i + 3] < 128 else tuple(px[i:i + 3]) for i in range(0, len(px), 4)]
    far = lambda a, b: sum((x - y) ** 2 for x, y in zip(a, b))
    count = collections.Counter(c for c in P if c); pal = [count.most_common(1)[0][0]]
    while len(pal) < 15: pal.append(max(count, key=lambda c: min(far(c, p) for p in pal) * min(count[c], 60)))
    near = {c: 1 + min(range(15), key=lambda i: far(c, pal[i])) for c in count}; near[None] = 0
    runs = []
    for v in (near[c] for c in P):
        if runs and runs[-1][0] == v and runs[-1][1] < 16: runs[-1][1] += 1
        else: runs.append([v, 1])
    out += ['#define BADGE_%s_W %d' % (state.upper(), W), 'static const uint32_t badge_%s_colours[16] = { 0, %s };' % (state, ', '.join('0xff%02x%02x%02x' % (b, g, r) for r, g, b in pal)),
            'static const uint8_t badge_%s[] = { %s };' % (state, ','.join(str((n - 1) << 4 | v) for v, n in runs))]
    print(state, W, 'x', H, len(runs), 'bytes', file=sys.stderr)
open(here + '/../src/badge.h', 'w').write('\n'.join(out) + '\n')
