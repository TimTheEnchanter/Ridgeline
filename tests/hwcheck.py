#!/usr/bin/env python3
"""Run the hardware check in the emulator and store its figures as the ones to
compare with. usage: hwcheck.py GBARUN   (then build again)"""
import os, re, subprocess, sys
S = {p[2]: int(p[0], 16) for p in (l.split() for l in subprocess.check_output([os.environ.get('PREFIX', 'arm-none-eabi-') + 'nm', 'build/hwcheck.elf'], text=True).splitlines()) if len(p) == 3}
open('/tmp/hw.txt', 'w').write('run 9000\npeek %x d\n' % S['check_done'] + ''.join('peek %x t\n' % (S['check_times'] + i * 4) for i in range(8)) + 'peek %x f\nshot /tmp/hwcheck.ppm\n' % S['check_fps'])
r = subprocess.run([sys.argv[1], 'build/hwcheck.gba', '/tmp/hw.txt'], text=True, capture_output=True)
v = [int(l.split()[2]) for l in r.stdout.splitlines() if 'memory' not in l]
assert v[0] == 1, 'the check did not finish'
print('cycles', v[1:9], ' fps %.1f' % (v[9] / 10), ' stray accesses', (r.stdout + r.stderr).count('Bad memory'))
new = '/* From the emulator. Written by tests/hwcheck.py. */\nstatic const unsigned expected[8] = { %s };\nstatic const unsigned expected_fps = %d;\n' % (', '.join(map(str, v[1:9])), v[9])
if new != open('examples/hwcheck/expected.h').read(): open('examples/hwcheck/expected.h', 'w').write(new); print('expected.h updated; build again')
