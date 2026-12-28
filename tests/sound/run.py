#!/usr/bin/env python3
"""Drawing must not disturb the music. usage: run.py GBARUN

Plays each tune on an idle machine and again under heavy drawing. The mixed sound
in memory must match in every single frame, and each frame's mixing must finish
well before it is due to be heard."""
import os, subprocess, sys
S = {p[2]: int(p[0], 16) for p in (l.split() for l in subprocess.check_output([os.environ.get('PREFIX', 'arm-none-eabi-') + 'nm', 'build/sound_test.elf'], text=True).splitlines()) if len(p) == 3}
def play(mode, frames):
    names = ['sound_worst', 'sound_total', 'sound_count', 'stack_left']
    open('/tmp/snd.txt', 'w').write('run 20\npoke %x %d\nhash %x 896 %d\n' % (S['sound_mode'], mode, S['wave'], frames) + ''.join('peek %x v\n' % S[n] for n in names))
    r = subprocess.run([sys.argv[1], 'build/sound_test.gba', '/tmp/snd.txt'], text=True, capture_output=True)
    lines = [l.split() for l in r.stdout.splitlines() if 'memory' not in l]
    return [l[1] for l in lines if l[0] == 'H'], [int(l[2]) for l in lines if l[0] != 'H'], (r.stdout + r.stderr).count('Bad memory')
ok = True
for tune, (name, frames) in enumerate((('exploring', 5600), ('battle', 2000))):
    quiet, _, b0 = play(tune * 2, frames); busy, v, b1 = play(tune * 2 + 1, frames)
    wrong = sum(a != b for a, b in zip(quiet, busy))
    print('%-9s %d frames, %d different sounds, %d frames wrong' % (name, len(quiet), len(set(quiet)), wrong))
    print('          mixing: mean %d, worst %d cycles of 280896; free stack at worst %d bytes; stray accesses %d' % (v[1] / v[2] * 64, v[0] * 64, v[3], b0 + b1))
    ok &= wrong == 0 and len(set(quiet)) > frames * .8 and v[0] * 64 < 140000 and b0 + b1 == 0 and v[3] > 500
print('PASS' if ok else 'FAIL'); sys.exit(not ok)
