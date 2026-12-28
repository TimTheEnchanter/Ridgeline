#!/usr/bin/env python3
"""Check the game-play helpers against floating point. usage: run.py GBARUN"""
import os, math, re, subprocess, sys
import numpy as np
N = 400
S = {p[2]: int(p[0], 16) for p in (l.split() for l in subprocess.check_output([os.environ.get('PREFIX', 'arm-none-eabi-') + 'nm', 'build/play.elf'], text=True).splitlines()) if len(p) == 3}
s = 'run 1500\npeek %x d\n' % S['play_done']
for k in ('sight_cycles', 'trace_cycles', 'removed_first', 'removed_again'): s += 'peek %x v\n' % S[k]
size = {'angles': (N, 3), 'sights': (N, 7), 'traces': (N, 12), 'aims': (64, 5), 'faces': (64, 4)}
for k, (a, b) in size.items(): s += 'dump %x %d /tmp/pl_%s\n' % (S[k], a * b * 4, k)
open('/tmp/pl.txt', 'w').write(s)
info = [int(l.split()[2]) for l in subprocess.check_output([sys.argv[1], 'build/play.gba', '/tmp/pl.txt'], text=True).splitlines()]
assert info[0] == 1, 'did not finish'
R = {k: np.fromfile('/tmp/pl_' + k, np.int32).reshape(v) for k, v in size.items()}
H = np.fromfile('build/highlands.bin', np.uint8)[:1 << 20].reshape(1024, 1024).astype(int)
wrap = lambda d: (d + 512) % 1024 - 512
turn = lambda a: (a + 32768) % 65536 - 32768
ok = True
def report(name, bad, total, note=''):
    global ok; ok &= not bad; print('%-10s %d of %d wrong %s' % (name, bad, total, note))
e = [abs(turn(math.atan2(x, -y) * 32768 / math.pi - a)) * 360 / 65536 for x, y, a in R['angles'] if x or y]
report('angle', sum(v > .3 for v in e), N, '(worst error %.2f degrees)' % max(e))
bad = 0
for (cx, cy, yaw, got), i in zip(R['faces'], range(64)):
    n = 4 + i % 5; r = ((math.atan2(cx, -cy) * 32768 / math.pi - yaw) / 65536 * n) % n
    near = abs(r % 1 - .5) < .02
    bad += round(r) % n != got and not near
report('facing', bad, 64)
report('aim', sum(abs(a[0] - a[2]) > 1 or abs(a[1] - a[3]) > 1 for a in R['aims']), 64)
def ground(x, y): return H[int(math.floor(y)) & 1023, int(math.floor(x)) & 1023]
bad = clear = 0
for x1, y1, h1, x2, y2, h2, got in R['sights'].astype(float):
    x1, y1, h1, x2, y2, h2 = (v / 65536 for v in (x1, y1, h1, x2, y2, h2))
    dx, dy = wrap(x2 - x1), wrap(y2 - y1); n = max(1, int(max(abs(dx), abs(dy)) * 4))
    room = min([h1 + (h2 - h1) * t / n - ground(x1 + dx * t / n, y1 + dy * t / n) for t in range(3, n - 2)], default=9)
    clear += got; bad += (room > 0) != bool(got) and abs(room) > 2.5
report('can_see', bad, N, '(%d clear)' % clear)
# Trace: rebuild each case.
seed = 0
def pick(n):
    global seed; seed = (seed * 1103515245 + 12345) & 0xFFFFFFFF; return (seed >> 12) % n
asm = open('build/objects.s').read()
dims = {m[0]: (int(m[1]) / 256, int(m[2]) / 256) for m in re.findall(r'\n(\w+):\n\s+\.byte \d+, \d+\n\s+\.hword (\d+), (\d+)', asm)}
names = re.search(r'objects_images: \.word (.*)', asm)[1].split(', ')
props = [(int(a), int(b), names[int(c)]) for a, b, c in re.findall(r'\.hword (\d+), (\d+)\n\s+\.byte (\d+), \d+', asm.split('objects_props:')[1])]
def smooth(x, y):
    xi, yi = math.floor(x), math.floor(y); a, b = x - xi, y - yi
    return (ground(xi, yi) * (1 - a) + ground(xi + 1, yi) * a) * (1 - b) + (ground(xi, yi + 1) * (1 - a) + ground(xi + 1, yi + 1) * a) * b
inverse = pow(1103515245, -1, 1 << 32)
bad, kinds = [], [0] * 4
for i, t in enumerate(R['traces']):
    x, y, h, dx, dy, dh = (v / 65536 for v in t[:6])
    seed = int(t[6]) & 0xFFFFFFFF
    for _ in range(72): seed = ((seed - 12345) * inverse) & 0xFFFFFFFF
    things = []
    for k in range(24):
        d = 10 + pick(130); a = pick(41) - 20; b = pick(41) - 20     # C evaluates these left to right here
        if i & 1: things.append((2, k, x + dx * d + a, y + dy * d + b, 0 if k & 1 else 20, dims['golem_front_a']))
    if i & 2: things += [(3, k, px, py, 0, dims[nm]) for k, (px, py, nm) in enumerate(props) if abs(wrap(px - x)) < 170 and abs(wrap(py - y)) < 170]
    best = (150.0, 0, 0)
    under = lambda u: ground(x + dx * u, y + dy * u) > h + dh * u
    for q in range(1, 151):                         # once a step, as documented
        if under(q):
            lo, hi = q - 1, q
            while hi - lo > 1 / 16: lo, hi = ((lo + hi) / 2, hi) if not under((lo + hi) / 2) else (lo, (lo + hi) / 2)
            best = (hi, 1, 0); break
    L2 = dx * dx + dy * dy
    for kind, k, ox, oy, up, (ww, wh) in things:
        cx, cy = wrap(ox - x), wrap(oy - y); r = ww * .375
        if cx * cx + cy * cy < r * r: continue
        m = (cx * dx + cy * dy) / L2; off = r * r - (cx * dy - cy * dx) ** 2 / L2
        if m < 0 or off < 0: continue
        w = math.sqrt(off / L2); a, b = max(0, m - w), m + w
        base = smooth(ox, oy) + up; lo, hi = sorted((h + dh * a, h + dh * b))
        if hi < base or lo > base + wh or a >= best[0]: continue
        best = (a, kind, k)
    kinds[t[7]] += 1
    got = (t[9] / 65536, t[7], t[8])
    if got[1:] != best[1:] or abs(got[0] - best[0]) > .7:
        bad.append((i, tuple(round(float(v), 2) for v in got), tuple(round(float(v), 2) for v in best)))
report('trace', max(0, len(bad) - 2), N, '(nothing %d, ground %d, objects %d, scenery %d; %d grazes, 2 allowed) %s' % (*kinds, len(bad), bad))
want = sum(wrap(px - 1020) ** 2 + wrap(py - 500) ** 2 <= 3600 for px, py, _ in props)
report('remove', (info[3] != want) + (info[4] != 0), 2, '(%d trees)' % want)
print('mean cost: can_see %d cycles, trace %d cycles' % (info[1] / N, info[2] / N))
print('PASS' if ok else 'FAIL'); sys.exit(not ok)
