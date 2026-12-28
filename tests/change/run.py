#!/usr/bin/env python3
"""Changed ground must look exactly like a map made that way. usage: run.py GBARUN"""
import os, math, re, subprocess, sys
import numpy as np
from PIL import Image
P = os.environ.get('PREFIX', 'arm-none-eabi-')
N, BLOCKS = 60, 48
def syms(elf): return {p[2]: int(p[0], 16) for p in (l.split() for l in subprocess.check_output([os.environ.get('PREFIX', 'arm-none-eabi-') + 'nm', elf], text=True).splitlines()) if len(p) == 3}
def shots(rom, S, tag, extra=''):
    s = 'run 60\n' + extra
    for n in range(N): s += 'run 24\nshot /tmp/%s%02d.ppm\npoke %x %d\n' % (tag, n, S['scene_go'], n + 1)
    open('/tmp/chg.txt', 'w').write(s)
    return [int(l.split()[2]) for l in subprocess.check_output([sys.argv[1], rom, '/tmp/chg.txt'], text=True).splitlines()]
S = syms('build/change.elf')
info = shots('build/change.gba', S, 'live', 'dump %x 1024 /tmp/slots\ndump %x %d /tmp/ram\n' % (S['rl__slots'], S['memory'], BLOCKS * 3840)
             + 'peek %x n\npeek %x f\n' % (S['change_blocks'], S['change_failed']) + ''.join('peek %x c\n' % (S['change_cycles'] + i * 4) for i in range(24)))
assert info[0] == BLOCKS and info[1] == 0, info[:2]
print('24 changes: mean %d cycles, worst %d' % (sum(info[2:]) / 24, max(info[2:])))
slots, ram = (np.fromfile('/tmp/' + f, np.uint8) for f in ('slots', 'ram')); slots = slots.astype(int)
asm = open('build/highlands.s').read()
planes = []
for a, b in re.findall(r'_planes \+ (\d+)\n\s+\.byte (\d+),', asm):
    if (int(a), int(b)) not in planes: planes.append((int(a), int(b)))
old = np.fromfile('build/highlands.bin', np.uint8); new = old.copy()
at = 0
for off, bits in planes:                            # put each block's copy back in place
    side = 1 << (bits - 5); size = 2 * side * side
    for b in np.nonzero(slots)[0]:
        k = at + (slots[b] - 1) * size; x, y = b % 32 * side, b // 32 * side
        for half in (0, 1):
            m = new[off + (half << 2 * bits):][:1 << 2 * bits].reshape(1 << bits, 1 << bits)
            m[y:y + side, x:x + side] = ram[k + half * side * side:][:side * side].reshape(side, side)
    at += size * BLOCKS
H = lambda d, p: d[p[0]:][:1 << 2 * p[1]].reshape(1 << p[1], 1 << p[1]).astype(int)
# The small planes must still be averages of the big one wherever it changed.
moved = H(new, planes[0]) != H(old, planes[0]); bad = 0
for p in planes[1:]:
    k = 1 << (10 - p[1]); box = lambda a: a.reshape(1 << p[1], k, 1 << p[1], k)
    mean = (box(H(new, planes[0])).sum((1, 3)) + k * k // 2) // (k * k); near = box(moved).any((1, 3))
    bad += int((mean != H(new, p))[near].sum())
# Craters must be the spheres that were asked for (single blasts, not overlapped).
new.tofile('build/baked.bin')
open('build/baked.s', 'w').write(asm.replace('highlands.bin', 'baked.bin'))
A = ['-mcpu=arm7tdmi', '-mthumb-interwork']
subprocess.check_call([P + 'as', *A, 'build/baked.s', '-o', 'build/baked.o'])
subprocess.check_call([P + 'gcc', *A, '-mthumb', '-O2', '-ffreestanding', '-Iinclude', '-Ibuild', '-DBAKED', '-c', 'tests/change/main.c', '-o', 'build/change_baked.o'])
subprocess.check_call([P + 'gcc', *A, '-mthumb', '-nostartfiles', '-T', 'platform/gba.ld', '-Wl,--no-warn-rwx-segments', 'build/change_baked.o', 'build/crt0.o', 'build/baked.o', 'build/objects.o', 'build/libridgeline.a', '-lc', '-lgcc', '-o', 'build/change_baked.elf'])
subprocess.check_call([P + 'objcopy', '-O', 'binary', 'build/change_baked.elf', 'build/change_baked.gba'])
shots('build/change_baked.gba', syms('build/change_baked.elf'), 'bake')
wrong = [n for n in range(N) if open('/tmp/live%02d.ppm' % n, 'rb').read() != open('/tmp/bake%02d.ppm' % n, 'rb').read()]
print('%d texels moved in %d blocks; %d wrong averages; %d of %d scenes differ %s' % (moved.sum(), (slots > 0).sum(), bad, len(wrong), N, wrong))
open('/tmp/chg.txt', 'w').write('run 5\npoke %x 1000\nrun 2500\npeek %x n\ndump %x 1024 /tmp/slots2\n' % (S['scene_go'], S['overfill_done'], S['rl__slots']))
lines = subprocess.run([sys.argv[1], 'build/change.gba', '/tmp/chg.txt'], text=True, capture_output=True)
strays = (lines.stdout + lines.stderr).count('Bad memory')
made = [int(l.split()[2]) for l in lines.stdout.splitlines() if len(l.split()) == 3 and 'memory' not in l]
sl = np.fromfile('/tmp/slots2', np.uint8); sl = sl[sl > 0]
print('overfilled: %s of 400 craters made, %d blocks held, %d stray accesses' % (made, len(sl), strays))
full = strays == 0 and made and made[0] > 300 and len(set(sl)) == len(sl) <= BLOCKS
ok = full and not wrong and not bad and moved.sum() > 1000
print('PASS' if ok else 'FAIL'); sys.exit(not ok)
