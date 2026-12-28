#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Turn the sample landscape into the valley of Five Fires.

usage: mkworld.py LAND_DIR OUT_DIR     (LAND_DIR as written by tools/mkland.py)
Chooses five hilltops for the beacons, levels them, places their guardians, checks
that everything can be reached on foot, and clears trees that would be in the way."""
import os, re, sys
import numpy as np
from PIL import Image
land, out = sys.argv[1:3]; os.makedirs(out, exist_ok=True)
H = np.asarray(Image.open(land + '/height.png').convert('L')).astype(float)
C = np.asarray(Image.open(land + '/colour.png').convert('RGB')).astype(float)
n = H.shape[0]; SEA = 29; rng = np.random.default_rng(5)
site = {k: int(v) for k, v in re.findall(r'#define (\w+) (\d+)', open(land + '/sites.h').read())}
Y, X = np.mgrid[0:n, 0:n]
wrap = lambda d: (d + n // 2) % n - n // 2
def dist(x, y): return np.hypot(wrap(X - x), wrap(Y - y))
def box(a, r):                                      # wrapping mean over a square
    for ax in (0, 1):
        c = np.cumsum(np.concatenate([a.take(range(n - r - 1, n), ax), a, a.take(range(0, r), ax)], ax), ax)
        a = (c.take(range(2 * r + 1, 2 * r + 1 + n), ax) - c.take(range(0, n), ax)) / (2 * r + 1)
    return a
castle = (site['CASTLE_X'], site['CASTLE_Y']); start = (site['VILLAGE1_X'], site['VILLAGE1_Y']); other = (site['VILLAGE2_X'], site['VILLAGE2_Y'])

# Where can you walk from the start? Everywhere that is not water.
dry = H > SEA + 1; reach = np.zeros_like(dry); reach[start[1], start[0]] = True
while True:
    grown = reach.copy()
    for ax in (0, 1):
        for s in (1, -1): grown |= np.roll(grown, s, ax)
    grown &= dry
    if (grown == reach).all(): break
    reach = grown
print('%.0f%% of the land can be reached on foot' % (100 * reach.sum() / dry.sum()))
assert reach[castle[1], castle[0]]

slope = np.hypot(np.roll(H, -1, 1) - np.roll(H, 1, 1), np.roll(H, -1, 0) - np.roll(H, 1, 0)) / 2
wet = box((~dry).astype(float), 24)
score = (H - box(H, 40)) - box(slope, 14) * 26 - wet * 220 - (~reach) * 1000 - np.abs(H - 78) * .25
for p, r in ((castle, 190), (start, 130), (other, 90)): score -= (dist(*p) < r) * 1000.0
spots = []
for _ in range(5):
    y, x = np.unravel_index(score.argmax(), score.shape); spots.append((int(x), int(y)))
    score = score - (dist(x, y) < 235) * 1000.0
# Visit order: always the nearest next.
order, here = [], start
while spots:
    d = [np.hypot(wrap(x - here[0]), wrap(y - here[1])) for x, y in spots]; here = spots.pop(int(np.argmin(d))); order.append(here)

for x, y in order:                                  # a flagged platform on each hilltop
    d = dist(x, y); g = np.median(H[d < 8]); t = np.clip((13 - d) / 5, 0, 1)
    H = H * (1 - t) + g * t
    ring = d < 7.5; tone = np.array([150, 142, 130.]) * (.86 + .22 * rng.random((n, n)))[..., None] * np.where((np.floor(d) % 3 == 0), .74, 1)[..., None]
    C = np.where(ring[..., None], tone, C)
Image.fromarray(np.clip(H.round(), 0, 255).astype(np.uint8)).save(out + '/height.png')
Image.fromarray(np.clip(C, 0, 255).astype(np.uint8)).save(out + '/colour.png')

guards = []
for i, (x, y) in enumerate(order):
    want = (2, 2, 3, 3, 4)[i]; got = []
    for r in (24, 30, 20, 38):
        for a in np.arange(12) * 2 * np.pi / 12 + i:
            gx, gy = int(round(x + r * np.sin(a))) % n, int(round(y - r * np.cos(a))) % n
            if len(got) < want and reach[gy, gx] and slope[gy, gx] < 2.2 and all(np.hypot(gx - u, gy - v) > 17 for u, v in got): got.append((gx, gy))
    assert len(got) == want, (i, got)
    guards += [(gx, gy, i) for gx, gy in got]
keep = 0
with open(out + '/places.txt', 'w') as f:
    for l in open(land + '/places.txt'):
        x, y, k = l.split(); x, y = int(x), int(y)
        if min(np.hypot(wrap(x - a), wrap(y - b)) for a, b in order) < 17: continue
        f.write(l); keep += 1
with open(out + '/world.h', 'w') as f:
    f.write('/* Written by mkworld.py. */\n#define SEA %d\n#define PROPS %d\n' % (SEA, keep))
    for k, (x, y) in (('CASTLE', castle), ('START', (start[0], start[1] + 4)), ('TOWN', other)): f.write('#define %s_X %d\n#define %s_Y %d\n' % (k, x, k, y))
    f.write('#define GUARDS %d\nstatic const short beacon_at[5][2] = { %s };\n' % (len(guards), ', '.join('{ %d, %d }' % p for p in order)))
    f.write('static const short guard_at[GUARDS][3] = {    /* x, y, beacon */\n' + ''.join('    { %d, %d, %d },\n' % g for g in guards) + '};\n')
here = start
for i, p in enumerate(order): print('beacon %d at %s, height %d, %d texels on, %d guards' % (i + 1, p, H[p[1], p[0]], np.hypot(wrap(p[0] - here[0]), wrap(p[1] - here[1])), sum(g[2] == i for g in guards))); here = p

# The arrow must lead round the lakes, not into them. For each beacon and the castle: the shortest
# comfortable walk from everywhere, kept as a direction (256 to the turn) and a length (in 16 texels)
# for every 8x8 texels. Searched at 4x4 texels.
import heapq
q = n // 4; m = n // 8; low = H.round() <= SEA + 1
near = low.copy()                                   # water and two texels beside it
for ax in (0, 1):
    for s in (1, -1, 2, -2): near = near | np.roll(near, s, ax)
wet4 = low.reshape(q, 4, q, 4).any((1, 3)); shy = near.reshape(q, 4, q, 4).any((1, 3)); tall = H.reshape(q, 4, q, 4).mean((1, 3))
steps = [(dx, dy) for dy in (-1, 0, 1) for dx in (-1, 0, 1) if dx or dy]
def clear(x0, y0, x1, y1):                          # a straight walk that keeps off the water
    k = int(max(abs(x1 - x0), abs(y1 - y0))) + 1
    xs = np.linspace(x0, x1, k).round().astype(int) % n; ys = np.linspace(y0, y1, k).round().astype(int) % n
    return not near[ys, xs].any()
ways, lengths, hearts = [], [], []
wetl, shyl, talll = wet4.tolist(), shy.tolist(), tall.tolist()
for gx, gy in order + [castle]:
    cost = [[1e9] * q for _ in range(q)]; nxt = [[None] * q for _ in range(q)]
    cost[gy // 4][gx // 4] = 0; heap = [(0, gx // 4, gy // 4)]
    while heap:
        c, x, y = heapq.heappop(heap)
        if c > cost[y][x]: continue
        for dx, dy in steps:
            u, v = (x + dx) % q, (y + dy) % q
            if wetl[v][u]: continue
            up = max(0, talll[y][x] - talll[v][u])  # this step is walked from (u, v) to (x, y)
            d = c + (1.414 if dx and dy else 1) * (1 + up * .12 + shyl[v][u] * .8)
            if d < cost[v][u]: cost[v][u] = d; nxt[v][u] = (-dx, -dy); heapq.heappush(heap, (d, u, v))
    # Hearts lie along the way that the player will come, every 110 texels or so.
    x, y = [start, *order][len(ways)]; x //= 4; y //= 4; gone = -50.
    while nxt[y][x]:
        sx, sy = nxt[y][x]; x, y = (x + sx) % q, (y + sy) % q; gone += 4 * np.hypot(sx, sy)
        if gone >= 0 and cost[y][x] > 16 and all(np.hypot(wrap(x * 4 - a), wrap(y * 4 - b)) > 60 for a, b in hearts):
            hearts.append((x * 4 + 2, y * 4 + 2)); gone = -110.
    # From out on the water: the quickest swim to a good shore. No walk on land counts on swimming.
    swim = [(cost[y][x], x, y) for y in range(q) for x in range(q) if cost[y][x] < 1e9]; heapq.heapify(swim)
    while swim:
        c, x, y = heapq.heappop(swim)
        if c > cost[y][x]: continue
        for dx, dy in steps:
            u, v = (x + dx) % q, (y + dy) % q
            d = c + (4.2 if dx and dy else 3)
            if wetl[v][u] and d < cost[v][u]: cost[v][u] = d; nxt[v][u] = (-dx, -dy); heapq.heappush(swim, (d, u, v))
    way = np.zeros((m, m), np.uint8); length = np.full((m, m), 255, np.uint8)
    for cy in range(m):
        for cx in range(m):
            x = y = None                            # the nearest dry spot to this square's middle
            for a, b in sorted(((a, b) for a in range(-3, 5) for b in range(-3, 5)), key=lambda p: (p[0] - .5) ** 2 + (p[1] - .5) ** 2):
                if not wetl[(cy * 2 + b) % q][(cx * 2 + a) % q] and cost[(cy * 2 + b) % q][(cx * 2 + a) % q] < 1e9: x, y = cx * 2 + a, cy * 2 + b; break
            if x is None: x, y = cx * 2, cy * 2         # open water
            out_there = wetl[y % q][x % q]
            sx, sy = x * 4 + 2, y * 4 + 2; best = None; ax, ay = x, y
            length[cy, cx] = min(254, int(cost[y % q][x % q] / 4))
            for k in range(12):
                step = nxt[ay % q][ax % q]
                if step is None: break
                ax += step[0]; ay += step[1]
                if best is None or (out_there and wetl[ay % q][ax % q]) or clear(sx, sy, ax * 4 + 2, ay * 4 + 2): best = (ax * 4 + 2, ay * 4 + 2)
            if best is None: best = (gx, gy)
            sx, sy = cx * 8 + 4, cy * 8 + 4
            way[cy, cx] = int(round(np.arctan2(best[0] - sx, -(best[1] - sy)) / (2 * np.pi) * 256)) % 256
    # Neighbours by a shore can point at each other. Follow the arrow from every square; where it
    # does not arrive, lead to a neighbour from where it does.
    for again in range(40):
        fy, fx = np.mgrid[0:m, 0:m] * 8. + 4; there = np.zeros((m, m), bool)
        for t in range(2600):
            there |= np.maximum(abs(wrap(gx - fx)), abs(wrap(gy - fy))) < 45
            turn = way[fy.astype(int) >> 3 & m - 1, fx.astype(int) >> 3 & m - 1] * np.pi / 128
            fx = np.where(there, fx, (fx + np.sin(turn) * .5) % n); fy = np.where(there, fy, (fy - np.cos(turn) * .5) % n)
            if there.all(): break
        if there.all(): break
        for cy, cx in np.argwhere(~there):
            near_by = [(length[(cy + dy) % m, (cx + dx) % m] + 3 * wet4[(cy + dy) * 2 % q, (cx + dx) * 2 % q], dx, dy) for dx, dy in steps if there[(cy + dy) % m, (cx + dx) % m]]
            if near_by: _, dx, dy = min(near_by); way[cy, cx] = int(round(np.arctan2(dx, -dy) / (2 * np.pi) * 256)) % 256
    print('  arrow from everywhere:', 'arrives' if there.all() else '%d squares LOST' % (~there).sum(), 'after', again, 'repairs')
    ways.append(way); lengths.append(length)
for a in np.arange(4) * np.pi / 2 + .6:              # and round the castle, for the last fight
    for r in range(70, 120, 5):
        x, y = int(castle[0] + r * np.sin(a)), int(castle[1] - r * np.cos(a))
        if not near[y, x] and slope[y, x] < 2.5: hearts.append((x, y)); break
with open(out + '/world.h', 'a') as f:
    f.write('#define LYING %d\nstatic const short heart_at[LYING][2] = { %s };\n' % (len(hearts), ', '.join('{ %d, %d }' % h for h in hearts)))
print(len(hearts), 'hearts lie about')
open(out + '/routes.bin', 'wb').write(b''.join(w.tobytes() for w in ways) + b''.join(l.tobytes() for l in lengths))
print('routes from the start:', [int(l[start[1] // 8, start[0] // 8]) * 16 for l in lengths], 'texels')
