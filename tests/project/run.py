#!/usr/bin/env python3
"""Compare rl_project with the drawn skyline. usage: run.py GBARUN"""
import os, subprocess, sys, statistics as st
sym = {}
for l in subprocess.check_output([os.environ.get('PREFIX', 'arm-none-eabi-') + 'nm', 'build/project.elf'], text=True).splitlines():
    p = l.split()
    if len(p) == 3: sym[p[2]] = int(p[0], 16)
script = ''
for n in range(6):
    script += 'run 5400\npeek %x v\npeek 4000000 d\n' % sym['skyline_view']
    for x in range(120): script += 'peek %x t0\npeek %x t1\n' % (sym['rl__tops'] + x * 4, sym['rl__tops'] + 480 + x * 4)
    for x in range(0, 120, 2): script += 'peek %x s\n' % (sym['skyline'] + n * 240 + x * 2)
    script += 'poke %x %d\n' % (sym['skyline_go'], n + 1)
open('/tmp/p.txt', 'w').write(script)
v = [int(l.split()[2]) for l in subprocess.check_output([sys.argv[1], 'build/project.gba', '/tmp/p.txt'], text=True).splitlines()]
ok = True
for n in range(6):
    b = v[n * 302:(n + 1) * 302]
    assert b[0] == n + 1, 'view %d did not finish' % n
    page = b[1] >> 4 & 1
    tops = [(b[2 + x * 2 + page] - 0x6000000 - page * 0xA000 - x * 2) // 240 + 1 for x in range(120)]
    sky = [w for u in b[242:302] for w in (u & 65535, u >> 16)]
    d = [s - t for s, t in zip(sky, tops) if 0 < t < 158]
    print('view %d: %3d columns, projected minus drawn: median %+.1f, 90%% within %d rows' % (n, len(d), st.median(d), sorted(map(abs, d))[int(len(d) * .9)]))
    ok &= abs(st.median(d)) <= 2
print('PASS' if ok else 'FAIL'); sys.exit(not ok)
