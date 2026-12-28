#!/usr/bin/env python3
"""Follow the arrow from every square of the map, water included. Does it always arrive? usage: routes.py"""
import re, sys
import numpy as np
W = open('examples/fivefires/art/world.h').read()
at = lambda k: tuple(int(re.search(r'%s_%s (\d+)' % (k, c), W).group(1)) for c in 'XY')
goals = [tuple(map(int, p)) for p in re.findall(r'\{ (\d+), (\d+) \}', W)][:5] + [at('CASTLE')]
way = np.fromfile('examples/fivefires/art/routes.bin', np.uint8).reshape(2, 6, 128, 128)[0]
bad = 0
for g, (gx, gy) in enumerate(goals):
    y, x = np.mgrid[0:128, 0:128] * 8. + 4; x = x.ravel(); y = y.ravel(); there = np.zeros(len(x), bool); when = 0
    for t in range(9000):                               # half a texel at a time; the game goes straight for it within 60
        dx, dy = (gx - x + 512) % 1024 - 512, (gy - y + 512) % 1024 - 512
        now = np.maximum(abs(dx), abs(dy)) < 45
        if (now & ~there).any(): when = t
        there |= now
        a = way[g, y.astype(int) >> 3 & 127, x.astype(int) >> 3 & 127] * np.pi / 128
        x = np.where(there, x, (x + np.sin(a) * .5) % 1024); y = np.where(there, y, (y - np.cos(a) * .5) % 1024)
    lost = np.flatnonzero(~there); bad += len(lost)
    print('goal %d: %d of %d squares never arrive; longest way %d texels %s' % (g, len(lost), len(there), when / 2, [(int(i % 128) * 8, int(i // 128) * 8) for i in lost[:4]]))
print('PASS' if not bad else 'FAIL'); sys.exit(bad > 0)
