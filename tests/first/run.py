#!/usr/bin/env python3
"""Check the beginner's guide: its code is what the example has, and each step can be
played to the end with the buttons. usage: run.py GBARUN [SHOT_DIR]

Builds the steps of examples/first itself."""
import math, os, re, struct, subprocess, sys
run = os.path.abspath(sys.argv[1]); shots = sys.argv[2] if len(sys.argv) > 2 else None
tool = lambda n: os.environ.get('PREFIX', 'arm-none-eabi-') + n
bad = 0
def check(ok, what):
    global bad
    print('%s %s' % ('ok  ' if ok else 'FAIL', what)); bad += not ok

# Every piece of C in the guide must be in the step it belongs to, word for word.
guide = open('docs/FIRST_GAME.md').read(); count = 0
for part in re.split(r'(?m)^## ', guide)[1:]:
    m = re.search(r'<!-- step (\d) -->', part)
    if not m: continue
    code = open('examples/first/steps/step%s.c' % m.group(1)).read()
    for block in re.findall(r'```c\n(.*?)```', part, re.S):
        for piece in re.split(r'(?m)^\s*/\* \.\.\. \*/\n', block):
            count += 1
            if piece.strip() and piece.rstrip() + '\n' not in code: check(False, 'step %s has:\n%s' % (m.group(1), piece))
check(count >= 10, '%d pieces of code in the guide match the example' % count)

class Game:
    def __init__(self, step):
        subprocess.run(['make', '-s', '-C', 'examples/first', 'STEP=%d' % step], check=True, stdout=subprocess.DEVNULL)
        self.at = {}
        for l in subprocess.check_output([tool('nm'), 'examples/first/build/step%d/first%d.elf' % (step, step)], text=True).splitlines():
            p = l.split()
            if len(p) == 3: self.at[p[2]] = int(p[0], 16)
        self.p = subprocess.Popen([run, 'examples/first/first%d.gba' % step], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=open('/tmp/first.err', 'w'), text=True, bufsize=1)
        self.step = step; self.frames = 0
    def say(self, line): self.p.stdin.write(line + '\n')
    def run(self, n, *keys): self.say('run %d %s' % (n, '+'.join(keys))); self.frames += n
    def word(self, name, offset=0):
        self.say('peek %x x' % (self.at[name] + offset)); self.p.stdin.flush()
        return struct.unpack('i', struct.pack('I', int(self.p.stdout.readline().split()[2])))[0]
    def shot(self, name):
        if shots: self.say('shot %s/%d-%s.ppm' % (shots, self.step, name))
    def end(self):
        self.p.stdin.close(); self.p.wait(); return open('/tmp/first.err').read().count('\n')

wrap = lambda d: (d + 256) % 512 - 256
def steer(g, x, y, extra=()):
    """One moment of walking towards a place."""
    cx, cy, yaw = g.word('cam') / 65536, g.word('cam', 4) / 65536, g.word('cam', 12) & 65535
    dx, dy = wrap(x - cx), wrap(y - cy)
    off = (int(math.atan2(dx, -dy) / math.pi * 32768) - yaw + 32768) % 65536 - 32768
    keys = list(extra)
    if abs(off) > 1200: keys.append('RIGHT' if off > 0 else 'LEFT')
    if abs(off) < 9000: keys.append('UP')
    g.run(4 if abs(off) < 4000 else 8, *keys)
    return math.hypot(dx, dy)

for step in (1, 3, 4, 5, 6):
    g = Game(step); g.run(60); g.shot('start')
    if step == 1:
        x = g.word('cam'); g.run(30, 'RIGHT'); g.run(180, 'UP')
        check(abs(g.word('cam') - x) > 20 << 16, 'step 1: the player walks'); g.shot('walk')
    else:
        size = 20                                       # of an rl_object
        won = 0; lives = 0; fire = 0
        while g.frames < 60 * 60 * 12 and not won:
            left = [(g.word('stars', i * size) / 65536, g.word('stars', i * size + 4) / 65536) for i in range(8) if g.word('stars', i * size + 12)]
            if step >= 4 and g.word('caught'):
                g.shot('caught'); lives += 1; g.run(30); g.run(6, 'START'); g.run(20); continue
            if not left: won = 1; break
            cx, cy = g.word('cam') / 65536, g.word('cam', 4) / 65536
            x, y = min(left, key=lambda s: math.hypot(wrap(s[0] - cx), wrap(s[1] - cy)))
            fire += 1
            d = steer(g, x, y, ('A',) if step >= 5 and fire % 12 == 0 else ())
            if d < 40 and fire % 5 == 0: g.shot('star%d' % len(left))
            if step >= 5 and fire % 12 == 1: g.shot('fire')
        g.run(30); g.shot('won')
        check(won, 'step %d: all eight stars found after %d:%02d%s' % (step, g.frames // 3600, g.frames // 60 % 60, ', caught %d times' % lives if step > 3 else ''))
        if step >= 4 and won and not lives:             # does the ghost do its job?
            g.run(6, 'START'); g.run(20); n = g.frames
            while not g.word('caught') and g.frames - n < 60 * 180: g.run(60)
            check(g.word('caught'), 'step %d: standing still, the ghost arrives after %d s' % (step, (g.frames - n) // 60)); g.run(20); g.shot('caught')
    check(g.end() == 0, 'step %d: no stray memory accesses' % step)
print('PASS' if not bad else 'FAIL'); sys.exit(bad > 0)
