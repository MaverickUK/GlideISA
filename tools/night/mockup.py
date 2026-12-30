#!/usr/bin/env python3
"""mockup.py RECORDING.gs FRAME OUT: draws one frame of GTA's 3dfx demo as OUT-day.png, OUT-heads.png and OUT-town.png. Needs numpy.
The street lamps and signs of the two frames below were placed by hand, for one recording."""
import sys
from night import *
LAMPS = {412: [(206, 30), (206, 205), (206, 372), (394, 118), (394, 290)], 500: [(328, 142), (144, 142), (144, 325), (330, 322), (455, 142), (455, 322), (328, 8), (20, 140)]}
SIGNS = {412: [(150, 10), (148, 365)]}
path, fr, out = sys.argv[1], int(sys.argv[2]), sys.argv[3]
q = Stream(path)
for _, c in q.frames([fr]):
    g = prepare(q, c); g['lamps'] = LAMPS.get(fr, []); g['signs'] = [g['names'][g['pic'][y * 2, x * 2]] for x, y in SIGNS.get(fr, [])]
    for name, o in ('day', g['alb']), ('heads', night(g, True, False)), ('town', night(g)): png('%s-%s.png' % (out, name), o)
    print(len(g['cars']), 'cars')
