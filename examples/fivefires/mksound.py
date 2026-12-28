#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""The game's sound: the demo's tunes and effects, and more of both.
usage: mksound.py OUT_DIR"""
import os, sys, wave
import numpy as np
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'flyover'))
import mksound as m
from mksound import Tune, chord, midi, low, full

def king():
    """The Stone King: slow, heavy, in three, with a falling bass."""
    s = Tune('The Stone King', 118, 16)
    plan = 'Dm Dm/C Bb A Dm Dm/C Gm A Bb F C Dm Gm Dm Bb A'.split()
    for bar, c in enumerate(plan):
        t = chord(c); root = t[0] if t[0] < midi('C3') else t[0] - 12
        for r, v in ((0, 64), (3, 40), (6, 54), (8, 46), (11, 40), (14, 50)):
            s.put(4, bar * 16 + r, 'bass', root + (12 if r in (6, 14) else 0), v)
        for r, v in ((0, 64), (3, 34), (6, 50), (8, 60), (12, 44), (14, 52)): s.put(7, bar * 16 + r, 'taiko', 60 if r != 6 else 64, v, 0x80)
        s.put(2, bar * 16, 'strings', t[1] + 12, 40, 0x40); s.put(3, bar * 16, 'strings', t[2] + 12, 40, 0xC0)
        for i in range(16):
            if i % 4 != 3: s.put(5, bar * 16 + i, 'harp', t[1 + (i * 2 + bar) % 3] + 12, 30 if i % 4 == 0 else 18, 0x50 if i % 2 else 0xB0)
        for r in (4, 12): s.put(6, bar * 16 + r, 'clack', 58, 40, 0xA0)
    s.line(1, 0, 'horn', 'D4:4 A4:4 | G4:3 F4:1 E4:4 | F4:4 Bb4:4 | A4:4 C#4:3 -:1 | D4:4 A4:2 D5:2 | C5:3 A4:1 F4:4 | G4:2 A4:2 Bb4:4 | A4:7 -:1 |'
                         'D5:4 F5:4 | C5:4 A4:4 | G4:2 A4:2 C5:4 | A4:6 -:2 | Bb4:4 D5:4 | A4:4 F4:4 | F4:2 G4:2 Bb4:4 | A4:4 E4:3 -:1', 60, 0x80)
    s.line(0, 8, 'flute', 'F5:8 | F5:4 A5:4 | G5:4 E5:4 | F5:7 -:1 | G5:8 | F5:8 | D5:4 F5:4 | E5:4 C#5:3 -:1', 34, 0x60)
    return s

def home():
    """All five fires burning: the exploring tune's shape, turned to F major."""
    s = Tune('Five Fires Burning', 92, 16)
    plan = 'F C Dm Bb F C Bb C Dm Am Bb F Gm C F F'.split()
    for bar, c in enumerate(plan):
        t = chord(c)
        for i, k in enumerate((0, 1, 2, 3, 2, 3, 2, 1)):
            v = 42 if i == 0 else 30; s.put(2, bar * 16 + i * 2, 'harp', t[k] + 12, v, 0x58); s.put(3, bar * 16 + i * 2 + 3, 'harp', t[k] + 12, v * .36, 0xB8)
        root = t[0] - 12 if t[0] > midi('F2') else t[0]; s.put(4, bar * 16, 'bass', root, 52); s.put(4, bar * 16 + 8, 'bass', root + 7, 36)
        s.put(5, bar * 16, 'strings', t[2], 36, 0x48); s.put(6, bar * 16, 'strings', t[3], 34, 0xB8)
        if 4 <= bar < 14:
            for r, v in ((0, 44), (8, 34), (14, 20)): s.put(7, bar * 16 + r, 'frame', 60, v, 0x80)
            for r in (4, 12): s.put(7, bar * 16 + r, 'shaker', 60, 22, 0xA0)
    s.line(0, 0, 'flute', 'C5:2 F5:3 G5:1 A5:2 | G5:3 E5:1 C5:4 | D5:2 F5:2 A5:3 G5:1 | F5:6 -:2 | C5:2 F5:3 G5:1 A5:2 | G5:3 A5:1 C6:4 | Bb5:3 A5:1 G5:2 F5:2 | G5:7 -:1 |'
                          'A5:4 F5:4 | E5:4 C5:4 | D5:3 F5:1 Bb5:4 | A5:6 -:2 | Bb5:3 A5:1 G5:4 | E5:2 F5:2 G5:4 | F5:8 | -:8', 48, 0x70)
    s.line(1, 4, 'horn', 'A3:4 C4:4 | E4:4 G4:4 | F4:4 D4:4 | E4:6 -:2 | F4:8 | C4:8 | D4:4 F4:4 | C4:6 -:2 | D4:4 G4:4 | G4:4 E4:4 | F4:4 A4:4 | F4:7 -:1', 32, 0x98)
    return s

def more():
    R = 16000; T = lambda s: np.arange(int(s * R)) / R; noise = lambda t: m.rng.uniform(-1, 1, len(t)); out = {}
    def bell(t, f, at, k=5): q = np.maximum(0, t - at); return (t >= at) * np.exp(-q * k) * (np.sin(2 * np.pi * f * q) + .4 * np.sin(2 * np.pi * f * 2.76 * q) * np.exp(-q * 6))
    t = T(1.3); out['light'] = low(noise(t), 1500, R) * 3.2 * np.minimum(1, t / .10) * np.exp(-t * 3.2) + .5 * sum(bell(t, f, .10 + .11 * i) for i, f in enumerate((587, 740, 880, 1175)))
    t = T(.35); out['hurt'] = np.tanh(2.2 * np.sin(2 * np.pi * np.cumsum(260 * np.exp(-t * 6) + 60) / R) * np.exp(-t * 10) + low(noise(t), 1800, R) * 2 * np.exp(-t * 22))
    t = T(.5); out['heal'] = bell(t, 784, 0, 9) + bell(t, 1175, .09, 8)
    t = T(1.4); f = 46 + 22 * np.sin(np.pi * np.minimum(1, t / 1.1)); roar = sum(np.sin(2 * np.pi * np.cumsum(f * h) / R + h * h) / h ** .6 for h in range(1, 14))
    out['roar'] = np.tanh(low(roar * (1 + .6 * np.sin(2 * np.pi * 19 * t)) + noise(t) * 2.5, 1000, R)) * np.minimum(1, t / .12) * np.minimum(1, (1.4 - t) / .5)
    t = T(.7); out['stomp'] = np.tanh(1.6 * np.sin(2 * np.pi * np.cumsum(30 + 80 * np.exp(-t * 16)) / R) * np.exp(-t * 5.5) + low(noise(t), 600, R) * 5 * np.exp(-t * 9))
    t = T(.9); out['wind'] = low(noise(t) * 3, 900, R) * np.sin(np.pi * t / .9) ** 1.5
    return R, out

if __name__ == '__main__':
    d = sys.argv[1]; os.makedirs(d, exist_ok=True); b = m.band()
    for t, f in ((m.explore(), 'explore'), (m.battle(), 'battle'), (king(), 'king'), (home(), 'home')):
        used = set(t.grid[:, :, 1].ravel())
        t.save(os.path.join(d, f + '.xm'), [i if k + 1 in used else (i[0], np.zeros(2), 60, False, None, 0, 0) for k, i in enumerate(b)])
    R, fx = m.effects(); fx.update(more()[1])
    for n, x in fx.items():
        tail = np.minimum(1, np.arange(len(x))[::-1] / 160); pcm = (np.round(full(x * tail, .96) * 127) + 128).astype(np.uint8)
        with wave.open(os.path.join(d, n + '.wav'), 'wb') as w: w.setnchannels(1); w.setsampwidth(1); w.setframerate(R); w.writeframes(pcm.tobytes())
