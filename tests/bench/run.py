#!/usr/bin/env python3
"""Run the timing ROM in a headless emulator and summarise it.

usage: run.py GBARUN   (GBARUN takes a ROM and a script of run/peek/shot lines)
"""
import os, re, subprocess, sys, tempfile
sym = dict((l.split()[2], l.split()[0]) for l in subprocess.check_output([os.environ.get('PREFIX', 'arm-none-eabi-') + 'nm', 'build/bench.elf'], text=True).splitlines() if len(l.split()) == 3)
base = int(sym['bench_cycles'], 16)
cols = sys.argv[2] if len(sys.argv) > 2 else "180"
with tempfile.NamedTemporaryFile('w', suffix='.txt') as f:
    f.write("run 10\npoke %s %s\n" % (sym["columns"], cols)); f.write('run 16000\npeek %s done\n' % sym['bench_done'])
    for i in range(480): f.write('peek %x v\n' % (base + i * 4))
    f.flush()
    out = [int(l.split()[2]) for l in subprocess.check_output([sys.argv[1], 'build/bench.gba', f.name], text=True).splitlines()]
assert out[0] == 1, 'the timing ROM did not finish'
FRAME = 280896
for m, name in enumerate(['flying, 8 bands', 'flying, 6 bands', 'walking, 8 bands', 'walking, 6 bands', 'flying, forest, 7 bands', 'walking, forest, 7 bands', 'flying, forest, 6 bands', 'walking, forest, 6 bands', 'flying, forest, craters', 'walking, forest, craters']):
    v = sorted(out[1 + m * 48:49 + m * 48])
    print('%-26s mean %7d  median %7d  worst %7d cycles  = %.2f / %.2f frames (mean/worst); within 2 / 3 frames: %d / %d of 48'
          % (name, sum(v) / 48, v[24], v[-1], sum(v) / 48 / FRAME, v[-1] / FRAME, sum(x < 2 * FRAME for x in v), sum(x < 3 * FRAME for x in v)))
