#!/usr/bin/env python3
"""Makes src/logo3d.h, the solid logo of the start-up animation, from the board's artwork (art/ideas/slice.svg).
It holds the outlines, the same moved inwards for the bevel, and the fronts as triangles. src/intro.c makes the depth from them.
    python3 tools/logo3d.py > src/logo3d.h"""
import os, re, sys
HERE = os.path.dirname(os.path.abspath(__file__))
svg = open(os.path.join(HERE, '../../art/ideas/slice.svg')).read()
SCALE, CX, CY = 1 / 30.5, 30.3, 8.6          # so that the logo is about 2 wide and in the middle
BEVEL = 0.13                                 # mm, as on the board

def area(p): return sum(a[0] * b[1] - b[0] * a[1] for a, b in zip(p, p[1:] + p[:1])) / 2
def inside(q, p):
    r = False
    for a, b in zip(p, p[1:] + p[:1]):
        if (a[1] > q[1]) != (b[1] > q[1]) and q[0] < (b[0] - a[0]) * (q[1] - a[1]) / (b[1] - a[1]) + a[0]: r = not r
    return r
def tidy(p):                                 # no doubled points, none on a straight line
    again = True
    while again:
        again = False
        for i in range(len(p)):
            a, b, c = p[i - 1], p[i], p[(i + 1) % len(p)]
            if abs(b[0] - c[0]) + abs(b[1] - c[1]) < 1e-3 or abs((b[0] - a[0]) * (c[1] - b[1]) - (b[1] - a[1]) * (c[0] - b[0])) < 1e-3: p = p[:i] + p[i + 1:]; again = True; break
    return p
def inset(p, d):                             # every edge moved to its left by d: into the shape, for an outline as for a hole
    out = []
    for i in range(len(p)):
        a, b, c = p[i - 1], p[i], p[(i + 1) % len(p)]
        def left(u, v):
            x, y = v[0] - u[0], v[1] - u[1]; l = (x * x + y * y) ** .5; return -y / l, x / l
        m, n = left(a, b), left(b, c); k = max(0.35, 1 + m[0] * n[0] + m[1] * n[1])
        out.append((b[0] + (m[0] + n[0]) * d / k, b[1] + (m[1] + n[1]) * d / k))
    return out
def cross(a, b, c): return (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])
def meet(a, b, c, d): return cross(a, b, c) * cross(a, b, d) < -1e-12 and cross(c, d, a) * cross(c, d, b) < -1e-12
def triangles(rings, pts):                   # ear clipping. rings: numbers of points, the outline first, then the holes
    poly = list(rings[0])
    for h in rings[1:]:                      # a cut from the hole to the nearest corner it can see
        edges = [(r[i - 1], r[i]) for r in [poly, h] for i in range(len(r))]
        best = min(((pts[a][0] - pts[b][0]) ** 2 + (pts[a][1] - pts[b][1]) ** 2, i, j) for i, a in enumerate(poly) for j, b in enumerate(h)
                   if not any(meet(pts[a], pts[b], pts[u], pts[v]) for u, v in edges))
        _, i, j = best; poly = poly[:i + 1] + h[j:] + h[:j + 1] + poly[i:]
    out = []
    while len(poly) > 3:
        for i in range(len(poly)):
            a, b, c = poly[i - 1], poly[i], poly[(i + 1) % len(poly)]; A, B, C = pts[a], pts[b], pts[c]
            if cross(A, B, C) <= 1e-9: continue
            if any(q not in (a, b, c) and pts[q] not in (A, B, C) and cross(A, B, pts[q]) >= 0 and cross(B, C, pts[q]) >= 0 and cross(C, A, pts[q]) >= 0 for q in poly): continue
            out.append((a, b, c)); del poly[i]; break
        else: raise SystemExit('a shape could not be cut into triangles')
    return out + [tuple(poly)]

shapes = []
for fill, d in re.findall(r'<path fill="([^"]*)"[^>]*? d="([^"]*)"', svg):
    rings = [tidy([(float(x), -float(y)) for x, y in re.findall(r'(-?[\d.]+) (-?[\d.]+)', s)]) for s in d.split('Z') if s]
    deep = [sum(inside(r[0], o) for o in rings if o is not r) for r in rings]
    for i, r in enumerate(rings):
        if deep[i] % 2 == 0: shapes.append(('gold' if fill == '#d9a93f' else 'white', [r] + [h for j, h in enumerate(rings) if deep[j] == deep[i] + 1 and inside(h[0], r)]))
shapes.sort(key=lambda s: s[0] == 'gold')     # the white ones first
points, sizes, tris, white = [], [], [], [0, 0]
at = lambda x, y: (round((x - CX) * SCALE * 16000), round((y + CY) * SCALE * 16000))
for kind, rings in shapes:
    rings = [r if (area(r) > 0) == (i == 0) else r[::-1] for i, r in enumerate(rings)]
    inner = [inset(r, BEVEL) for r in rings]; pts = [p for r in inner for p in r]; ids, k = [], 0
    for r in inner: ids.append(list(range(k, k + len(r)))); k += len(r)
    tris += [len(points) + i for t in triangles(ids, pts) for i in t]
    points += [at(*p) + at(*q) for r, n in zip(rings, inner) for p, q in zip(r, n)]
    sizes += map(len, rings)
    if kind == 'white': white = [len(sizes), len(tris)]
def rows(v, n): return ',\n'.join('    ' + ', '.join(str(x) for x in v[i:i + n]) for i in range(0, len(v), n))
print('/* The logo as outlines, made by tools/logo3d.py from art/ideas/slice.svg. Each point: x, y, and the same moved inwards for the bevel, in 16000ths. */')
print(f'static const int16_t logo_points[][4] = {{\n{rows(["{ " + ", ".join(map(str, v)) + " }" for v in points], 5)} }};')
print(f'/* How many points each outline has, white ones first. Anticlockwise, holes clockwise. */\nstatic const uint8_t logo_rings[] = {{\n{rows(sizes, 32)} }};')
print(f'static const uint16_t logo_fronts[] = {{\n{rows(tris, 24)} }};')
print(f'#define LOGO_WHITE_RINGS {white[0]}\n#define LOGO_WHITE_FRONTS {white[1]}')
print(f'{len(shapes)} shapes, {len(points)} points, {len(tris) // 3} triangles', file=sys.stderr)
