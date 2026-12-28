#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Draw the game's pictures. usage: mkart.py OUT_DIR
Writes PNGs and objects.txt for mkobjects.py, and sprites.h for the display."""
import os, sys
import numpy as np
from PIL import Image, ImageDraw
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'flyover'))
import mkart as base
S, MOSS, FIRE = base.S, base.MOSS, base.FIRE
rng = np.random.default_rng(9)

def king(pose, view):
    """The Stone King: a golem the size of a tower, crowned, with fire inside."""
    im = Image.new('RGBA', (76, 96)); d = ImageDraw.Draw(im)
    s = (-1, 0, 1)[pose]; bob = 0 if pose == 1 else 2
    def stone(x0, y0, x1, y1, k=0, r=5):
        d.rounded_rectangle((x0, y0, x1, y1), r, S[max(0, 1 - k)] + (255,))
        d.rounded_rectangle((x0, y0, x1 - 4, y1 - 4), r, S[2 - k] + (255,))
        d.line((x0 + 4, y0 + 1, x1 - 8, y0 + 1), S[3 - k] + (255,), 2); d.line((x0 + 1, y0 + 4, x0 + 1, y1 - 9), S[3 - k] + (255,), 2)
        for _ in range((x1 - x0) * (y1 - y0) // 150):           # chips
            x, y = rng.integers(x0 + 3, x1 - 5), rng.integers(y0 + 4, y1 - 6); d.line((x, y, x + 2, y + 1), S[1 - k if k == 0 else 0] + (255,))
    def glow(pts):
        p = [(x, y + bob) for x, y in pts]; d.line(p, FIRE[1] + (255,), 4); d.line(p, FIRE[3] + (255,), 2)
    def crown(x0, x1, y):
        for i, x in enumerate(range(x0, x1 - 4, 7)):
            h = (9, 14, 17, 14, 9)[i % 5]; d.polygon([(x, y + bob), (x + 6, y + bob), (x + 5, y - h + bob), (x + 2, y - h - 2 + bob)], S[2] + (255,)); d.line((x + 1, y - 1 + bob, x + 2, y - h + bob), S[3] + (255,)); d.line((x + 5, y - 1 + bob, x + 5, y - h + 1 + bob), S[1] + (255,))
    if view == 'side':
        stone(31 + s * 11, 66, 47 + s * 11, 95 - (4 if s < 0 else 0), 1); stone(30 - s * 11, 34 + bob, 43 - s * 11, 72 + bob, 1)
        stone(28 - s * 11, 66, 46 - s * 11, 95 - (4 if s > 0 else 0)); stone(20, 27 + bob, 56, 72 + bob)
        crown(27, 60, 16); stone(28, 14 + bob, 57, 34 + bob); stone(27 + s * 10, 33 + bob, 44 + s * 10, 74 + bob)
        d.rectangle((51, 21 + bob, 55, 25 + bob), FIRE[3] + (255,)); d.rectangle((53, 22 + bob, 55, 24 + bob), FIRE[4] + (255,)); glow([(49, 42), (53, 50), (49, 58)])
        moss = ((26, 28, 7), (38 + s * 10, 33, 7))
    else:
        stone(43 + s * 4, 66, 59 + s * 4, 95 - (4 if s < 0 else 0), 1); stone(60 - s, 34 + bob, 74 - s, 72 + bob - s * 3, 1)
        stone(17 - s * 4, 66, 35 - s * 4, 95 - (4 if s > 0 else 0)); stone(14, 27 + bob, 62, 73 + bob)
        crown(21, 56, 16); stone(22, 14 + bob, 53, 35 + bob); stone(1 + s, 33 + bob, 17 + s, 74 + bob + s * 3)
        moss = ((22, 28, 8), (55, 27, 7), (8, 33, 6), (68, 35, 5))
        if view == 'front':
            for x in (28, 41): d.rectangle((x, 21 + bob, x + 6, 25 + bob), FIRE[2] + (255,)); d.rectangle((x + 1, 22 + bob, x + 4, 24 + bob), FIRE[4] + (255,))
            d.line((27, 19 + bob, 35, 21 + bob), S[0] + (255,), 2); d.line((49, 19 + bob, 41, 21 + bob), S[0] + (255,), 2)
            glow([(38, 39), (32, 47), (38, 54), (44, 47), (38, 39)]); glow([(38, 54), (38, 66)])
        else:
            for p in ([(38, 30), (35, 44), (41, 54), (37, 70)], [(41, 54), (52, 60)]): d.line([(x, y + bob) for x, y in p], S[0] + (255,), 2)
            moss += ((26, 44, 8), (48, 42, 7))
    for x, y, r in moss:
        d.chord((x - r, y - 5 + bob, x + r, y + 6 + bob), 180, 360, MOSS[0] + (255,)); d.line((x - r + 3, y - 4 + bob, x + r - 5, y - 4 + bob), MOSS[1] + (255,), 2)
    return np.asarray(im, float)

def beacon(k):
    """A stone fire bowl on a pillar; k is the flame's step, or None for cold."""
    tall = 56 if k is None else 88; im = Image.new('RGBA', (32, tall)); d = ImageDraw.Draw(im); o = tall - 56
    def slab(x0, y0, x1, y1):
        for x in range(x0, x1 + 1):
            t = (x - x0) / max(1, x1 - x0); c = S[3] if t < .16 else S[2] if t < .58 else S[1] if t < .85 else S[0]; d.line((x, y0 + o, x, y1 + o), c + (255,))
        d.line((x0, y0 + o, x1, y0 + o), S[3] + (255,)); d.line((x0, y1 + o, x1, y1 + o), S[0] + (255,))
    slab(5, 50, 26, 55); slab(8, 45, 23, 50); slab(11, 20, 20, 45)
    for y in (27, 34, 41): d.line((11, y + o, 20, y + o), S[0] + (255,))
    slab(8, 16, 23, 20); slab(4, 8, 27, 15); slab(2, 5, 29, 9)
    d.chord((9, 44 + o, 23, 53 + o), 180, 270, MOSS[0] + (255,))
    if k is None: d.ellipse((5, 3 + o, 26, 8 + o), (44, 38, 42, 255)); d.line((9, 5 + o, 14, 4 + o), (92, 64, 52, 255), 2); d.line((15, 5 + o, 22, 5 + o), (70, 48, 44, 255), 2)
    a = np.asarray(im, float).copy()
    if k is not None:
        Y, X = np.mgrid[0:42, 0:32] + .5; f = np.full((42, 32), 9.)
        for i in range(9):
            t = i / 8; cx = 16 + np.sin(k * 2.1 + t * 5.2) * 4.5 * t; r = 11.5 * (1 - t) ** .8 + 1.2
            f = np.minimum(f, np.hypot(X - cx, (Y - (36 - 31 * t)) * .9) / r)
        for e in range(3): f = np.minimum(f, np.hypot(X - (8 + e * 8 + k * 1.3), Y - (8 + (e * 5 + k * 6) % 14)) / 1.5)
        f += (rng.random(f.shape) - .5) * .16
        for c, edge in zip(FIRE[1:], (1, .82, .6, .36)): a[:42][f < edge] = [*c, 255]
    return a

def heart():
    rows = ['..11...11...', '.1221.1331..', '122331333311', '123333333341', '133333333341', '133333333341', '.1333333341.', '..13333341..', '...133341...', '....1341....', '.....11.....']
    col = {'1': (110, 30, 52), '2': (255, 246, 226), '3': (232, 72, 58), '4': (176, 48, 58)}; a = np.zeros((12, 12, 4))
    for y, r in enumerate(rows):
        for x, c in enumerate(r):
            if c in col: a[y, x] = [*col[c], 255]
    return a

# ------------------------------------------------------------- sprites.h
def tiles(g):
    out = []
    for ty in range(0, g.shape[0], 8):
        for tx in range(0, g.shape[1], 8):
            for y in range(8): out.append(sum(int(g[ty + y, tx + x]) << (4 * x) for x in range(8)))
    return out
def grid(rows, w=8, h=8):
    a = np.zeros((h, w), int)
    for y, r in enumerate(rows):
        for x, c in enumerate(r): a[y, x] = int(c, 16) if c != '.' else 0
    return a
c5 = lambda r, g, b: (r >> 3) | (g >> 3) << 5 | (b >> 3) << 10
def logo():
    """FIVE FIRES in chunky letters, 192x32, burning from below."""
    big = {'F': ["#####", "#....", "#....", "####.", "#....", "#....", "#...."], 'I': ["###", ".#.", ".#.", ".#.", ".#.", ".#.", "###"], 'V': ["#...#", "#...#", "#...#", "#...#", "#...#", ".#.#.", "..#.."],
           'E': ["#####", "#....", "#....", "####.", "#....", "#....", "#####"], 'R': ["####.", "#...#", "#...#", "####.", "#.#..", "#..#.", "#...#"], 'S': [".####", "#....", "#....", ".###.", "....#", "....#", "####."]}
    a = np.zeros((32, 192), int); x = 6
    m = np.zeros((32, 192), bool)
    for ch in 'FIVE FIRES':
        if ch == ' ': x += 12; continue
        for j, r in enumerate(big[ch]):
            for i, v in enumerate(r):
                if v == '#': m[2 + j * 4:6 + j * 4, x + i * 3 + (0):x + i * 3 + 4] = True
        x += len(big[ch][0]) * 3 + 4
    sh = np.zeros_like(m)
    for dx, dy in ((1, 1), (2, 2), (-1, 0), (1, 0), (0, 1), (0, -1)): sh |= np.roll(np.roll(m, dy, 0), dx, 1)
    a[sh] = 1
    for y in range(32):
        for xx in range(192):
            if m[y, xx]:
                t = (31 - y) / 29 + .13 * np.sin(xx * .55) + rng.random() * .06
                a[y, xx] = 5 if t < .3 else 4 if t < .52 else 3 if t < .78 else 2
                if y and not m[y - 1, xx]: a[y, xx] = 6
    print('logo width', x); return a

if __name__ == '__main__':
    out = sys.argv[1]; os.makedirs(out, exist_ok=True)
    base.rng = np.random.default_rng(3)
    art = [('oak', base.oak(), 13), ('pine', base.pine(), 17), ('bush', base.bush(), 4), ('balloon', base.balloon(), 20)]
    for v in ('front', 'side', 'back'):
        for k in range(3): art.append(('golem_%s_%s' % (v, 'abc'[k]), base.golem(k, v), 11))
    for v in ('front', 'side', 'back'):
        for k in range(3): art.append(('pebble_%s_%s' % (v, 'abc'[k]), base.golem(k, v), 5.5))
    for v in ('front', 'side', 'back'):
        for k in range(3): art.append(('king_%s_%s' % (v, 'abc'[k]), king(k, v), 34))
    art += [('rock', base.ball(S, rough=.3), 2.5), ('boulder', base.ball(S, 20, .3), 5), ('fire_a', base.ball(FIRE), 2.5), ('fire_b', base.ball(FIRE[1:], rough=.5), 2.5), ('heart', heart(), 4)]
    art += [('burst_%s' % 'abcd'[k], base.burst(k), 16) for k in range(4)]
    art += [('beacon_cold', beacon(None), 16)] + [('beacon_%s' % 'abc'[k], beacon(k), 16 * 88 / 56) for k in range(3)]
    with open(out + '/objects.txt', 'w') as f:
        f.write('# name, picture, height in texels\n')
        for nm, a, tall in art: base.save(a, out, nm); f.write('%-15s %-19s %.3f\n' % (nm, nm + '.png', tall))
    H8 = ['.11.11..', '1221331.', '1233341.', '1333341.', '.13341..', '..141...', '...1....']
    E8 = ['.11.11..', '1551551.', '1555551.', '1555551.', '.15551..', '..151...', '...1....']
    F8 = ['...6....', '..67....', '..673...', '.677736.', '.6788763', '.6788873', '..67773.', '...333..']
    U8 = ['...1....', '..15....', '..151...', '.155511.', '.1555551', '.1555551', '..15551.', '...111..']
    B8 = ['11111111', '77777777', '66666666', '66666666', '33333333', '11111111']; N8 = ['11111111', '55555555', '55555555', '55555555', '55555555', '11111111']
    X8 = ['...1....', '...9....', '...9....', '199.991.', '...9....', '...9....', '...1....']
    AR = ['.......11.......', '......1991......', '......1991......', '.....199991.....', '.....199991.....', '....19999991....', '....19999991....', '...1999999991...', '...1999119991...', '..19991..19991..', '..1991....1991..', '..111......111..']
    D8 = ['..111...', '.19991..', '1999991.', '1999991.', '1999991.', '.19991..', '..111...']
    L8 = ['....111.', '...1991.', '..1991..', '.1991...', '.1991...', '..1991..', '...1991.', '....111.']
    icons = [('HEART', grid(H8)), ('HEART_EMPTY', grid(E8)), ('FLAME', grid(F8)), ('FLAME_OUT', grid(U8)), ('BAR', grid(B8)), ('BAR_EMPTY', grid(N8)), ('CROSS', grid(X8)), ('DOT', grid(D8)), ('LEFT', grid(L8)), ('RIGHT', grid([r[::-1] for r in L8])), ('ARROW', grid(AR, 16, 16)), ('LOGO', None)]
    data, at = [], 64
    with open(out + '/sprites.h', 'w') as f:
        f.write('/* Written by mkart.py. Tiles follow 64 letters. */\n')
        for nm, g in icons:
            if nm == 'LOGO':                            # three 64x32 sprites
                L = logo(); f.write('#define TILE_LOGO %d\n' % at)
                for k in range(3): t = tiles(L[:, k * 64:k * 64 + 64]); data += t; at += len(t) // 8
            else: t = tiles(g); f.write('#define TILE_%s %d\n' % (nm, at)); data += t; at += len(t) // 8
        f.write('#define ICON_WORDS %d\nstatic const unsigned icon_tiles[ICON_WORDS] = {\n' % len(data))
        for i in range(0, len(data), 8): f.write('    ' + ', '.join('0x%X' % v for v in data[i:i + 8]) + ',\n')
        text = [0, c5(20, 18, 40), c5(255, 255, 250)] + [0] * 13
        icon = [0, c5(36, 20, 36), c5(255, 240, 224), c5(226, 60, 56), c5(150, 34, 52), c5(84, 78, 98), c5(255, 134, 60), c5(255, 208, 96), c5(255, 250, 226), c5(255, 255, 255)] + [0] * 6
        gold = [0, c5(60, 26, 20), c5(255, 214, 104)] + [0] * 13
        lock = icon[:9] + [c5(255, 200, 72)] + [0] * 6; red = icon[:9] + [c5(255, 92, 70)] + [0] * 6
        big = [0, c5(30, 12, 30), c5(255, 238, 190), c5(255, 196, 88), c5(248, 128, 52), c5(206, 56, 48), c5(255, 252, 232)] + [0] * 9
        f.write('};\n/* Palettes: 0 text, 1 icons, 2 gold text, 3 locked on, 4 danger, 5 logo */\nstatic const unsigned short sprite_colours[96] = {\n')
        for p in (text, icon, gold, lock, red, big): f.write('    ' + ', '.join('0x%04X' % v for v in p) + ',\n')
        f.write('};\n')
    print(len(art), 'pictures;', at, 'sprite tiles of 512')
