#!/usr/bin/env python3
"""Let the bot finish Five Fires again and again. usage: run.py GBARUN [STYLE] [SHOT_DIR]
STYLE 0 dodges, 1 never does, 2 is a beginner. Reports time, falls and frame rate."""
import os, subprocess, sys
S = {p[2]: int(p[0], 16) for p in (l.split() for l in subprocess.check_output([os.environ.get('PREFIX', 'arm-none-eabi-') + 'nm', 'build/gamebot.elf'], text=True).splitlines()) if len(p) == 3}
style = int(sys.argv[2]) if len(sys.argv) > 2 else 0; shots = sys.argv[3] if len(sys.argv) > 3 else None
names = ['game_mode', 'game_fires', 'game_falls', 'game_seconds', 'game_health', 'game_frames', 'bot_hits']
N = 16
s = 'run 10\npoke %x %d\n' % (S['bot_style'], style)
STEPS = 1600
for i in range(STEPS):
    s += 'run 60\n' + ''.join('peek %x v\n' % S[n] for n in names) + ''.join('peek %x v\n' % (S['game_hurt'] + 4 * k) for k in range(4)) + ''.join('peek %x v\n' % (S['bot_crowd'] + 4 * k) for k in range(5))
    if shots and i % 6 == 0: s += 'shot %s/%04d.ppm\n' % (shots, i)
tmp = '/tmp/bot%d.txt' % style
open(tmp, 'w').write(s)
r = subprocess.run([sys.argv[1], 'build/gamebot.gba', tmp], text=True, capture_output=True)
v = [int(l.split()[2]) for l in r.stdout.splitlines() if 'memory' not in l]
rows = [v[i:i + N] for i in range(0, len(v), N)]; bad = (r.stdout + r.stderr).count('Bad memory')
MODE = ['title', 'intro', 'walk', 'glide', 'fallen', 'won', 'ending']; last = None; end = None; low = 99; play = []; by = {}; games = 0; was_end = False; hurt = [0] * 4
for i, m in enumerate(rows):
    if last and (m[0] != last[0] and m[0] not in (3,) and last[0] != 3 or m[1] != last[1]): print('%4d s  %-7s fires %d  falls %d  health %d' % (i, MODE[m[0]], m[1], m[2], m[4]))
    if last and m[0] in (2, 3): play.append(m[5] - last[5])
    if last and m[0] in (2, 3): by.setdefault(m[1], []).append(m[5] - last[5])
    last = m
    if m[0] == 6 and not was_end:
        end = i; games += 1
        print('--- game %d finished in %d:%02d, falls %d, hurt by rocks %d, golems %d, pebbles %d, stamps %d' % (games, m[3] // 60, m[3] % 60, m[2], *[a - b for a, b in zip(m[7:11], hurt)])); hurt = m[7:11]
    was_end = m[0] == 6
low = sorted(play)[len(play) // 20] if play else 0
left = len(rows) - end if end is not None else len(rows)
print('%d games finished; %d s into the next' % (games, left))
print('fps while playing: mean %.1f, slowest twentieth %d; stray accesses %d' % (sum(play) / max(1, len(play)), low, bad))
print('by fires lit: ' + ', '.join('%d: %.1f (lowest %d)' % (k, sum(b) / len(b), min(b)) for k, b in by.items()))
c = last[11:]; print('foes after the player, share of the time: ' + ', '.join('%s: %.0f%%' % (k, 100 * x / max(1, sum(c))) for k, x in zip(('0', '1', '2', '3', '4+'), c)))
ok = games >= 2 and left < 900 and bad == 0
print('PASS' if ok else 'FAIL'); sys.exit(not ok)
