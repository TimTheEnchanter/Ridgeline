#!/usr/bin/env python3
"""Hold forward for three seconds from many places: how far does the player get? usage: walk.py GBARUN"""
import os, subprocess, sys
import numpy as np
from PIL import Image
S = {p[2]: int(p[0], 16) for p in (l.split() for l in subprocess.check_output([os.environ.get('PREFIX', 'arm-none-eabi-') + 'nm', 'build/gamebot.elf'], text=True).splitlines()) if len(p) == 3}
H = np.asarray(Image.open('examples/fivefires/art/height.png').convert('L')).astype(int); n = H.shape[0]
import re
W = open('examples/fivefires/art/world.h').read()
at = lambda k: tuple(int(re.search(r'%s_%s (\d+)' % (k, c), W).group(1)) for c in 'XY')
fires = [tuple(map(int, p)) for p in re.findall(r'\{ (\d+), (\d+) \}', W)][:5]
rng = np.random.default_rng(3); tries = []; kinds = ['open country', 'beacons', 'villages', 'castle', 'shore', 'open water']
line = lambda x, y, a, d: H[np.floor(y - np.cos(a) * d + .5).astype(int) % n, np.floor(x + np.sin(a) * d + .5).astype(int) % n]
for kind in range(6):
    k = 0
    while k < 100:
        if kind in (0, 4, 5): x, y = rng.integers(0, n, 2)
        else:
            c = fires[k % 5] if kind == 1 else (at('START'), at('TOWN'))[k % 2] if kind == 2 else at('CASTLE')
            t, r = rng.random() * 2 * np.pi, rng.integers(12, 46); x, y = int(c[0] + r * np.sin(t)) % n, int(c[1] - r * np.cos(t)) % n
        yaw = int(rng.integers(0, 65536)); a = yaw / 32768 * np.pi
        if kind in (1, 2, 3): a = np.arctan2(c[0] - x, -(c[1] - y)) + rng.normal() * .5; yaw = int(a / np.pi * 32768) & 65535   # roughly inwards
        dry = line(x, y, a, np.arange(-4, 60)) > 31
        if kind == 5:
            if not dry[:8].any(): tries.append((x, y, yaw)); k += 1
            continue
        if not dry[:8].all(): continue
        if kind == 4:                                   # water ahead, met at a slant
            if dry[8:30].all() or dry.sum() < 14: continue
        elif not dry.all(): continue
        tries.append((x, y, yaw)); k += 1
s = 'run 10\npoke %x 3\nrun 1600\n' % S['bot_style']
for x, y, yaw in tries:
    s += 'poke %x %d\npoke %x %d\npoke %x %d\npoke %x 1\nrun 12\npeek %x v\npeek %x v\nrun 180\npeek %x v\npeek %x v\n' % (
        S['bot_x'], x, S['bot_y'], y, S['bot_yaw'], yaw, S['bot_go'], *[S['bot_at_x'], S['bot_at_y']] * 2)
open('/tmp/walk.txt', 'w').write(s)
r = subprocess.run([sys.argv[1], 'build/gamebot.gba', '/tmp/walk.txt'], text=True, capture_output=True)
v = np.array([int(l.split()[2]) for l in r.stdout.splitlines() if 'memory' not in l]).reshape(-1, 4) / 16
w = lambda d: (d + n / 2) % n - n / 2
far = np.hypot(w(v[:, 2] - v[:, 0]), w(v[:, 3] - v[:, 1]))
bad = 0
for k, name in enumerate(kinds):
    f = far[k * 100:k * 100 + 100]
    print('%-13s texels in 3 s: median %3.0f, slowest tenth %3.0f; crawling (under 30) %2.0f%%, stuck (under 10) %2.0f%%' % (name, np.median(f), np.percentile(f, 10), (f < 30).sum(), (f < 10).sum()))
    bad = max(bad, (f < 10).sum(), (f < 30).sum() - 3)
print('PASS' if bad <= 2 else 'FAIL'); sys.exit(bad > 2)
