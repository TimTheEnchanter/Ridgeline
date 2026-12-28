#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Compose the demo's music and make its sound effects.

usage: mksound.py OUT_DIR
Writes explore.xm, battle.xm and the effects as .wav files. Everything, the
instruments included, is worked out here. Needs numpy. Feed the results to
Maxmod's mmutil:  mmutil OUT/*.xm OUT/*.wav -oOUT/soundbank.bin -hOUT/soundbank.h
"""
import math, os, struct, sys, wave
import numpy as np

rng = np.random.default_rng(11)
RATE = 11025
NAMES = {'C': 0, 'D': 2, 'E': 4, 'F': 5, 'G': 7, 'A': 9, 'B': 11}

def midi(name):
    """C4 = 60. Sharps #, flats b."""
    n = NAMES[name[0]]; i = 1
    while name[i] in '#b': n += 1 if name[i] == '#' else -1; i += 1
    return n + 12 * (int(name[i:]) + 1)
def hertz(m): return 440 * 2 ** ((m - 69) / 12)
def low(x, cut, rate=RATE):
    """Two gentle low-pass stages."""
    a = 1 - math.exp(-2 * math.pi * cut / rate)
    for _ in range(2):
        y = 0.0; out = np.empty_like(x)
        for i, v in enumerate(x): y += a * (v - y); out[i] = y
        x = out
    return x
def full(x, level=.95): return x / np.abs(x).max() * level

# ------------------------------------------------------------- instruments
def pluck(m, seconds, bright, damp):
    """A plucked string: noise going round a delay line."""
    period = RATE / hertz(m); n = int(period); line = low(rng.uniform(-1, 1, n), bright)
    line -= line.mean(); out = np.empty(int(seconds * RATE)); prev = 0.0
    for i in range(len(out)):
        v = line[i % n]; out[i] = v; line[i % n] = damp * (.5 * v + .5 * prev); prev = v
    out *= np.minimum(1, np.arange(len(out))[::-1] / 200)
    return full(out), 12 * math.log2(RATE / (n + .5) / 440) + 69     # its true pitch
def looped(m, parts, cycles, detune=()):
    """A steady tone that repeats exactly. parts: harmonic -> (level)."""
    n = 0
    f = hertz(m); length = int(round(RATE / f * cycles)); t = np.arange(length) / length
    x = np.zeros(length)
    for off, level in ((0, 1.0),) + tuple(detune):
        for h, a in parts.items():
            if (cycles * h + off * h) * RATE / length < RATE * .45:
                x += level * a * np.sin(2 * np.pi * (cycles * h + off * h) * t + h * h * .7 + off * 1.3)
    return full(x, .8), 12 * math.log2(cycles * RATE / length / 440) + 69
def drum(start, end, seconds, noise, cut):
    t = np.arange(int(seconds * RATE)) / RATE
    f = end + (start - end) * np.exp(-t * 28)
    x = np.sin(2 * np.pi * np.cumsum(f) / RATE) * np.exp(-t * 4.2 / seconds)
    return full(x + noise * low(rng.uniform(-1, 1, len(t)), cut) * np.exp(-t * 14 / seconds))
def shaker():
    t = np.arange(int(.09 * RATE)) / RATE; x = rng.uniform(-1, 1, len(t)); x[1:] -= x[:-1]
    return full(x * np.minimum(1, t / .012) * np.exp(-t * 38), .8)

# name: (sample, pitch, loops, envelope [(tick, 0..64)], sustain point, fade)
FLUTE = {1: 1, 2: .30, 3: .16, 4: .05, 5: .03}
HORN = {1: 1, 2: .75, 3: .55, 4: .32, 5: .20, 6: .11, 7: .06}
BOW = {h: 1 / h ** 1.15 for h in range(1, 15)}
def band():
    d = lambda x: (x, 60.0)
    return [
        ('flute',   *looped(74, FLUTE, 60, ((1, .22), (-1, .22))), True, [(0, 10), (4, 58), (9, 64), (30, 54)], 3, 2600),
        ('horn',    *looped(62, HORN, 40, ((1, .25),)),            True, [(0, 6), (6, 56), (14, 64), (40, 50)], 3, 2200),
        ('harp',    *pluck(62, .95, 3200, .996),                   False, None, 0, 900),
        ('bass',    *pluck(38, 1.1, 900, .998),                    False, None, 0, 1500),
        ('strings', *looped(57, BOW, 44, ((1, .8), (-1, .7))),     True, [(0, 0), (14, 44), (34, 64), (60, 58)], 3, 700),
        ('frame',   *d(drum(150, 74, .38, .25, 1500)),             False, None, 0, 0),
        ('shaker',  *d(shaker()),                                  False, None, 0, 0),
        ('taiko',   *d(drum(120, 48, .60, .45, 800)),              False, None, 0, 0),
        ('clack',   *d(drum(420, 260, .10, .8, 3500)),             False, None, 0, 0),
    ]
NUM = {n: i + 1 for i, n in enumerate(['flute', 'horn', 'harp', 'bass', 'strings', 'frame', 'shaker', 'taiko', 'clack'])}

# ----------------------------------------------------------------- the .xm
OFF = 97
class Tune:
    def __init__(self, name, bpm, bars, channels=8, repeat=0):
        self.name, self.bpm, self.channels, self.repeat = name, bpm, channels, repeat
        self.grid = np.zeros((bars * 16, channels, 5), int)
    def put(self, ch, row, inst, note, vol, pan=None):
        if 0 <= row < len(self.grid):
            self.grid[row, ch] = (note - 11 if note != OFF else OFF, NUM[inst] if inst else 0,
                                  0x10 + int(vol) if vol is not None else 0, 8 if pan is not None else 0, pan or 0)
    def line(self, ch, bar, inst, text, vol, pan=None, octave=0, soft=()):
        """text: 'D5:3 E5:1 -:2' in eighths; a note is let go when a rest comes."""
        row = bar * 16
        for i, w in enumerate(text.replace('|', ' ').split()):
            n, e = w.split(':'); e = int(e)
            if n == '-': self.put(ch, row, None, OFF, None)
            else: self.put(ch, row, inst, midi(n) + 12 * octave, vol * (.82 if i in soft else 1), pan)
            row += e * 2
    def save(self, path, instruments):
        out = bytearray(b'Extended Module: ' + self.name.encode().ljust(20) + b'\x1a' + b'Ridgeline mksound.py'.ljust(20) + struct.pack('<H', 0x104))
        pats = [self.grid[i:i + 64] for i in range(0, len(self.grid), 64)]
        out += struct.pack('<I8H', 276, len(pats), self.repeat, self.channels, len(pats), len(instruments), 1, 6, self.bpm)
        out += bytes(range(len(pats))).ljust(256, b'\0')
        for p in pats:
            data = bytearray()
            for row in p:
                for note, inst, vol, fx, arg in row:
                    have = [(1, note), (2, inst), (4, vol), (8, fx), (16, arg if fx else 0)]
                    data.append(0x80 | sum(b for b, v in have if v)); data += bytes(int(v) for b, v in have if v)
            out += struct.pack('<IBHH', 9, 0, len(p), len(data)) + data
        for name, x, pitch, loops, env, sustain, fade in instruments:
            pcm = np.clip(np.round(x * 127), -127, 127).astype(int)
            tune = 12 * math.log2(RATE / 8363) - (pitch - 60); rel = int(round(tune)); fine = int(round((tune - rel) * 128))
            pts = env or []
            body = struct.pack('<IBH', 263, 0, 1).replace(b'', b'')
            body = struct.pack('<I22sBH', 263, name.encode(), 0, 1) + struct.pack('<I', 40) + bytes(96)
            body += b''.join(struct.pack('<HH', *q) for q in pts).ljust(48, b'\0') + bytes(48)
            body += struct.pack('<10B', len(pts), 0, sustain, 0, 0, 0, 0, 0, 3 if pts else 0, 0) + bytes(4) + struct.pack('<H', fade)
            out += body.ljust(263, b'\0')
            out += struct.pack('<IIIBbBBbB22s', len(pcm), 0, len(pcm) if loops else 0, 64, max(-128, min(127, fine)), 1 if loops else 0, 128, rel, 0, name.encode())
            out += (np.diff(pcm, prepend=0) & 255).astype(np.uint8).tobytes()
        open(path, 'wb').write(out)

CHORDS = {'Dm': 'D3 A3 D4 F4', 'C': 'C3 G3 C4 E4', 'G': 'B2 G3 B3 D4', 'F': 'F2 C3 A3 C4', 'Am': 'A2 E3 A3 C4', 'Bb': 'Bb2 F3 Bb3 D4',
          'Gm': 'G2 D3 Bb3 D4', 'A': 'A2 E3 A3 C#4', 'Dm/C': 'C3 A3 D4 F4'}
def chord(c): return [midi(n) for n in CHORDS[c].split()]

def explore():
    """Open and unhurried, in D Dorian: flute, then horns under a wider sky."""
    s = Tune('Ridge and Valley', 98, 36, repeat=1)
    A = 'Dm C G Dm F C G Am'.split(); A2 = 'Dm C G Dm Bb C Dm Dm'.split()
    B = 'Bb F C Gm Bb F Gm A'.split(); C = 'Dm Dm/C G Dm'.split()
    plan = ['Dm', 'C', 'G', 'Dm'] + A + A2 + B + C + ['Bb', 'C', 'Dm', 'Dm']
    roll = [0, 1, 2, 3, 2, 1, 2, 3]                 # harp, in eighths
    for bar, c in enumerate(plan):
        t = chord(c); up = 12 if 20 <= bar < 28 else 0
        for i, k in enumerate(roll):
            v = (44 if i == 0 else 34 if i % 2 == 0 else 27) * (.8 if 28 <= bar < 32 else 1)
            n = t[k] + 12 + (up if k == 3 else 0)
            s.put(2, bar * 16 + i * 2, 'harp', n, v, 0x58)
            s.put(3, bar * 16 + i * 2 + 3, 'harp', n, v * .36, 0xB8)       # its echo
        if bar >= 4 and not 28 <= bar < 30:
            root = t[0] - 12 if t[0] > midi('F2') else t[0]
            s.put(4, bar * 16, 'bass', root, 54); s.put(4, bar * 16 + 10, 'bass', root + 7, 38)
            if bar % 4 == 3: s.put(4, bar * 16 + 14, 'bass', root + 12, 34)
        if bar >= 8:
            s.put(5, bar * 16, 'strings', t[2], 30 if bar < 12 else 38, 0x48)
            s.put(6, bar * 16, 'strings', t[3] if bar % 2 else t[1] + 12, 28 if bar < 12 else 36, 0xB8)
        if 12 <= bar < 28 or bar >= 32:
            for r, v in ((0, 50), (6, 24), (8, 38), (14, 22)): s.put(7, bar * 16 + r, 'frame', 60, v, 0x80)
            for r in (2, 4, 10, 12): s.put(7, bar * 16 + r, 'shaker', 60, 26 if r % 4 else 18, 0xA0)
    tune = 'A4:2 D5:3 E5:1 F5:2 | E5:3 D5:1 C5:2 G4:2 | B4:2 D5:2 G5:3 F5:1 | E5:1 F5:1 D5:4 A4:2 |'
    s.line(0, 4, 'flute', tune + 'C5:2 F5:2 A5:3 G5:1 | G5:2 E5:2 C5:2 E5:2 | D5:3 E5:1 B4:2 G4:2 | A4:6 -:2', 46, 0x70)
    s.line(0, 12, 'flute', tune + 'D5:2 F5:2 Bb5:3 A5:1 | G5:2 E5:2 C5:2 E5:1 F5:1 | D5:7 -:1 | -:8', 50, 0x70)
    s.line(1, 12, 'horn', 'D4:8 | E4:4 C4:4 | D4:4 G4:4 | F4:6 -:2 | D4:4 F4:4 | E4:4 G4:4 | A4:3 G4:1 F4:4 | D4:6 -:2', 27, 0x98)
    s.line(1, 20, 'horn', 'D4:3 F4:1 Bb4:4 | A4:3 G4:1 F4:2 C4:2 | E4:3 G4:1 C5:3 Bb4:1 | A4:1 Bb4:1 G4:5 -:1 |'
                          'D5:3 C5:1 Bb4:2 F4:2 | A4:3 C5:1 F5:4 | G5:2 F5:1 D5:1 Bb4:2 G4:2 | A4:4 C#5:3 -:1', 46, 0x90)
    s.line(0, 24, 'flute', 'F5:8 | C6:4 A5:4 | Bb5:4 D6:4 | C#6:4 E6:3 -:1', 30, 0x68)
    s.line(0, 28, 'flute', '-:2 A5:3 G5:1 F5:2 | E5:3 F5:1 D5:3 -:1 | -:2 B4:2 D5:3 E5:1 | D5:6 -:2 |'
                           'D5:2 F5:2 Bb5:3 A5:1 | G5:3 A5:1 E5:2 C5:2 | D5:7 -:1 | -:8', 42, 0x70)
    return s

def battle():
    """The golems have seen you: a hard-driven D minor."""
    s = Tune('Stone Footsteps', 142, 16)
    plan = 'Dm Dm Bb C Dm Dm Gm A Dm C Bb A Gm Bb C A'.split()
    push = [0, 0, 12, 0, 0, 10, 0, 12]
    for bar, c in enumerate(plan):
        t = chord(c); root = t[0] if t[0] < midi('C3') else t[0] - 12
        for i in range(8):
            s.put(4, bar * 16 + i * 2, 'bass', root + (push[i] if push[i] != 10 or c in ('Dm', 'Gm', 'Bb') else 7), 58 if i % 4 == 0 else 42)
            k = [2, 3, 1, 2, 3, 2, 1, 3][i]
            s.put(5, bar * 16 + i * 2, 'harp', t[k] + 12, 40 if i % 2 == 0 else 28, 0x50)
            s.put(6, bar * 16 + i * 2 + 1, 'harp', t[(k + 1) % 4] + 12, 22, 0xB0)
        s.put(2, bar * 16, 'strings', t[2] + 12, 34, 0x48); s.put(3, bar * 16, 'strings', t[3] + 12, 34, 0xB8)
        for r, v in ((0, 64), (6, 44), (8, 58), (12, 40)) + (((14, 46),) if bar % 2 else ()): s.put(7, bar * 16 + r, 'taiko', 60, v, 0x80)
        for r in (4, 10): s.put(7, bar * 16 + r, 'clack', 60, 34, 0xA0)
        if bar % 4 == 3:
            for r in (13, 15): s.put(7, bar * 16 + r, 'clack', 64, 30, 0x60)
    s.line(1, 0, 'horn', 'D4:3 F4:1 A4:4 | G4:1 F4:1 E4:2 D4:4 | F4:3 D4:1 Bb4:4 | A4:1 G4:1 E4:2 C4:3 -:1 |'
                         'D4:3 F4:1 A4:3 C5:1 | D5:4 A4:3 -:1 | Bb4:2 A4:2 G4:2 D4:2 | E4:3 C#4:1 A4:3 -:1 |', 54, 0x78)
    s.line(1, 8, 'horn', 'F5:3 E5:1 D5:4 | E5:3 D5:1 C5:4 | D5:2 C5:2 Bb4:2 F4:2 | A4:4 C#5:3 -:1 |'
                         'D5:3 Bb4:1 G4:4 | F4:2 Bb4:2 D5:4 | E5:3 D5:1 C5:2 G4:2 | A4:3 E4:1 C#4:3 -:1', 54, 0x78)
    s.line(0, 8, 'flute', 'D5:8 | C5:8 | Bb4:8 | E5:4 A5:3 -:1 | G5:8 | F5:8 | G5:4 E5:4 | A5:7 -:1', 30, 0x90)
    return s

# ----------------------------------------------------------------- effects
def effects():
    R = 16000; T = lambda s: np.arange(int(s * R)) / R; noise = lambda t: rng.uniform(-1, 1, len(t))
    def sweep(t, a, b, k): return np.sin(2 * np.pi * np.cumsum(b + (a - b) * np.exp(-t * k)) / R)
    out = {}
    t = T(.30); out['fire'] = low(noise(t), 2600, R) * 2.6 * np.minimum(1, t / .015) * np.exp(-t * 11) + .5 * sweep(t, 760, 130, 13) * np.exp(-t * 12)
    t = T(1.0); boom = low(noise(t), 900, R) * 5 * np.exp(-t * 4.6) + 1.1 * sweep(t, 130, 34, 9) * np.exp(-t * 4.4)
    boom[:300] += noise(t)[:300] * np.linspace(1, 0, 300); out['blast'] = np.tanh(boom * 1.3)
    t = T(.9); x = np.zeros(len(t))
    for k in range(26):                             # stones falling, thinning out
        at = int(len(t) * .75 * rng.random() ** 1.5); q = T(.05 + .05 * rng.random()); f = rng.uniform(170, 900)
        hit = (np.sin(2 * np.pi * f * q) + .8 * noise(q)) * np.exp(-q * rng.uniform(50, 95)); hit = hit[:len(t) - at]
        x[at:at + len(hit)] += hit * (1 - .7 * at / len(t))
    out['crumble'] = np.tanh(low(x, 3400, R) * 2 + low(noise(t), 500, R) * 3 * np.exp(-t * 5))
    t = T(.34); out['throw'] = low(noise(t), 1300, R) * 3 * np.sin(np.pi * t / .34) ** 2 + .35 * sweep(t, 95, 180, 6) * np.sin(np.pi * t / .34)
    t = T(.55); out['splash'] = low(noise(t), 3800, R) * 2 * np.minimum(1, t / .02) * np.exp(-t * 7) + .4 * np.sin(2 * np.pi * (380 + 500 * t) * t) * np.exp(-t * 13)
    t = T(.22); out['pop'] = noise(t) * np.exp(-t * 60) + .6 * sweep(t, 900, 200, 30) * np.exp(-t * 26)
    t = T(.12); out['step'] = low(noise(t), 1500, R) * 3 * np.minimum(1, t / .006) * np.exp(-t * 42)
    t = T(.85); growl = sum(np.sin(2 * np.pi * np.cumsum((58 + 16 * np.sin(np.pi * t / .85)) * h) / R + h) / h ** .7 for h in range(1, 12))
    out['growl'] = np.tanh(low(growl * (1 + .5 * np.sin(2 * np.pi * 27 * t)), 900, R) * 1.2) * np.minimum(1, t / .08) * np.minimum(1, (.85 - t) / .3)
    return R, out

if __name__ == '__main__':
    d = sys.argv[1]; os.makedirs(d, exist_ok=True); b = band()
    for t, f in ((explore(), 'explore'), (battle(), 'battle')):
        used = set(t.grid[:, :, 1].ravel())
        t.save(os.path.join(d, f + '.xm'), [i if k + 1 in used else (i[0], np.zeros(2), 60, False, None, 0, 0) for k, i in enumerate(b)])
        print('%s: %d bars, %.0f seconds' % (t.name, len(t.grid) // 16, len(t.grid) * 6 * 2.5 / t.bpm))
    R, fx = effects()
    for n, x in fx.items():
        tail = np.minimum(1, np.arange(len(x))[::-1] / 160)
        pcm = (np.round(full(x * tail, .96) * 127) + 128).astype(np.uint8)
        with wave.open(os.path.join(d, n + '.wav'), 'wb') as w: w.setnchannels(1); w.setsampwidth(1); w.setframerate(R); w.writeframes(pcm.tobytes())
