#!/usr/bin/env python3
"""Check object clipping against a slow, separate calculation. usage: run.py GBARUN"""
import os, math, re, subprocess, sys
import numpy as np
from PIL import Image
N = 60
sym = {p[2]: int(p[0], 16) for p in (l.split() for l in subprocess.check_output([os.environ.get('PREFIX', 'arm-none-eabi-') + 'nm', 'build/occlude.elf'], text=True).splitlines()) if len(p) == 3}
s = 'run 10\n'
for n in range(N * 2):
    s += 'run 24\nshot /tmp/occ%03d.ppm\n' % n
    if n % 2: s += ''.join('peek %x v\n' % (sym['scene_info'] + n // 2 * 32 + k * 4) for k in range(8))
    s += 'poke %x %d\n' % (sym['scene_go'], n + 1)
open('/tmp/occ.txt', 'w').write(s)
v = np.array([int(l.split()[2]) for l in subprocess.check_output([sys.argv[1], 'build/occlude.gba', '/tmp/occ.txt'], text=True).splitlines()], np.uint32).astype(np.int32).reshape(N, 8)
data = np.fromfile('build/highlands.bin', np.uint8)
bands = [(int(a), int(b), int(c)) for a, b, c in re.findall(r'_planes \+ (\d+)\n\s+\.byte (\d+), (\d+)', open('build/highlands.s').read())]
sine = lambda a: round(16384 * math.sin((a & 65535) // 64 * 2 * math.pi / 1024)) / 16384
edge, shown, hidden, partly, off, bad = [], 0, 0, 0, 0, []
for n in range(N):
    x, y, h = v[n, 0] / 65536, v[n, 1] / 65536, v[n, 2] / 65536
    yaw, roll, pitch = int(v[n, 3]), int(v[n, 4]), int(v[n, 5])
    fx, fy, rx, ry = sine(yaw), -sine(yaw + 16384), sine(yaw + 16384), sine(yaw)
    ox, oy = ((v[n, k] / 65536 - p + 512) % 1024 - 512 for k, p in ((6, x), (7, y)))
    z, side = ox * fx + oy * fy, ox * rx + oy * ry
    tilt = sine(roll) / sine(roll + 16384); horizon = 80 + pitch
    # terrain samples nearer than the object, exactly as spaced by the bands
    zs, plane, start, own = [], [], 0, None
    for off0, bits, ls in bands:
        for k in range(1, 17):
            d = start + (k << ls)
            if d < int(z): zs.append(d); plane.append((off0, bits))
        if own is None and z < start + (16 << ls): own = (off0, bits)
        start += 16 << ls
    def height(p, wx, wy):
        m = (1 << p[1]) - 1; f = 1 << (10 - p[1])
        return int(data[p[0] + ((int(math.floor(wy / f)) & m) << p[1]) + (int(math.floor(wx / f)) & m)])
    f = 1 << (10 - own[1]); wx, wy = (x + ox) / f - .5 + .5 / f, (y + oy) / f - .5 + .5 / f
    ix, iy = math.floor(wx), math.floor(wy); g = lambda i, j: height(own, i * f, j * f)
    a, b = wx - ix, wy - iy
    foot = (g(ix, iy) * (1 - a) + g(ix + 1, iy) * a) * (1 - b) + (g(ix, iy + 1) * (1 - a) + g(ix + 1, iy + 1) * a) * b
    A, B = (np.asarray(Image.open('/tmp/occ%03d.ppm' % (n * 2 + w)).convert('RGB')).astype(int) for w in (0, 1))
    diff = (A != B).any(-1)[:, ::2]
    want = np.zeros((160, 120), bool); soft = np.zeros((160, 120), bool)
    for c in range(120):
        px = 2 * c - 119
        if abs(px - side * 160 / z) > 3 * 160 / z + 2: continue
        hz = horizon - tilt * px
        base = hz - (foot - h) * 160 / z; top = base - 24 * 160 / z
        # steepest line of sight that any nearer ground blocks
        block = max([(height(p, x + d * (fx + rx * px / 160), y + d * (fy + ry * px / 160)) - h) / d for d, p in zip(zs, plane)], default=-9)
        for r in range(160):
            q = r + .5
            if top <= q < base and (hz - r) / 160 >= block and abs(px - side * 160 / z) <= 3 * 160 / z: want[r, c] = True
            near = min(abs(q - top), abs(q - base), abs((hz - r) / 160 - block) * 160, abs(abs(px - side * 160 / z) - 3 * 160 / z))
            soft[r, c] = near <= 1.6
    wrong = (want != diff) & ~soft
    full = int(want.sum())
    if diff.any() or full: shown += 1
    else: hidden += 1
    if wrong.sum() > max(2, .01 * full): bad.append((n, round(z), full, int(diff.sum()), int(wrong.sum())))
print('%d scenes: block visible in %d, fully hidden or outside in %d, mismatched in %d %s' % (N, shown, hidden, len(bad), bad))
print('PASS' if not bad else 'FAIL'); sys.exit(bool(bad))
