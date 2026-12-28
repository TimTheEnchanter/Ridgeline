#!/usr/bin/env python3
"""Draw the demo's object pictures. usage: mkart.py OUT_DIR"""
import os, sys
import numpy as np
from PIL import Image, ImageDraw
rng = np.random.default_rng(3)

def save(a, d, name): Image.fromarray(np.clip(a, 0, 255).astype(np.uint8), 'RGBA').save(os.path.join(d, name + '.png'))

def blobs(w, h, items, base, dark, light):
    """Leafy masses lit from the upper left. items: (x, y, rx, ry), back to front."""
    out = np.zeros((h, w, 4)); Y, X = np.mgrid[0:h, 0:w] + .5
    base, dark, light = (np.array(c, float) for c in (base, dark, light))
    rough = rng.random((h, w))
    for cx, cy, rx, ry in items:
        dx, dy = (X - cx) / rx, (Y - cy) / ry
        r = np.sqrt(dx * dx + dy * dy) + (rough - .5) * .28
        lit = np.clip(.5 - dx * .38 - dy * .55 + (rough - .5) * .5, 0, 1)
        lit = np.round(lit * 4) / 4
        c = np.where(lit[..., None] < .5, dark + (base - dark) * (lit * 2)[..., None], base + (light - base) * (lit * 2 - 1)[..., None])
        on = r < 1; out[on, :3] = c[on]; out[on, 3] = 255
    return out

def trunk(a, x0, x1, y0, y1, c=(98, 70, 48)):
    for x in range(x0, x1):
        s = 1.25 - .55 * (x - x0) / max(1, x1 - x0 - 1)
        a[y0:y1, x, :3] = np.array(c) * s; a[y0:y1, x, 3] = 255
    return a

def oak():
    a = np.zeros((48, 40, 4)); trunk(a, 18, 22, 30, 48)
    b = blobs(40, 48, [(20, 14, 11, 11), (10, 22, 9, 9), (30, 22, 9, 9), (20, 24, 13, 10), (15, 17, 7, 7)], (84, 128, 50), (38, 70, 36), (152, 184, 82))
    m = b[..., 3] > 0; a[m] = b[m]; return a

def pine():
    a = np.zeros((56, 28, 4)); trunk(a, 13, 16, 46, 56, (86, 62, 46))
    for k in range(5):                                      # tiers, bottom to top
        y0, half = 40 - k * 9, 13 - k * 2.4
        for y in range(y0 - 8, y0 + 10):
            t = (y - y0 + 8) / 18; r = half * t ** .85 + .6
            for x in range(28):
                d = x + .5 - 14
                if abs(d) <= r + rng.random() * 1.2 - .6 and y >= 0:
                    l = .62 - d / (half * 3.2) - (t - .35) * .75 + rng.random() * .18
                    lo, hi = np.array((22, 54, 44.)), np.array((104, 146, 88.))
                    a[y, x] = [*(lo + (hi - lo) * np.clip(round(l * 5) / 5, 0, 1)), 255]
    return a

def bush():
    return blobs(24, 16, [(7, 10, 7, 6), (17, 10, 7, 6), (12, 8, 8, 8)], (102, 136, 54), (52, 82, 38), (170, 186, 88))

S = [(74, 72, 82), (112, 108, 114), (150, 144, 142), (186, 178, 168)]; MOSS = [(74, 104, 54), (118, 146, 70)]
def golem(pose, view='front'):
    """A mossy stone walker; three poses make its stride. The side view faces right."""
    im = Image.new('RGBA', (40, 48)); d = ImageDraw.Draw(im)
    def stone(x0, y0, x1, y1, k=0):
        d.rounded_rectangle((x0, y0, x1, y1), 3, S[max(0, 1 - k)] + (255,))
        d.rounded_rectangle((x0, y0, x1 - 2, y1 - 2), 3, S[2 - k] + (255,))
        d.line((x0 + 2, y0 + 1, x1 - 5, y0 + 1), S[3 - k] + (255,)); d.line((x0 + 1, y0 + 2, x0 + 1, y1 - 5), S[3 - k] + (255,))
    def crack(*p): d.line([(x, y + bob) for x, y in p], S[0] + (255,))
    s = (-1, 0, 1)[pose]; bob = 0 if pose == 1 else 1
    if view == 'side':
        stone(16 + s * 7, 33, 24 + s * 7, 47 - (2 if s < 0 else 0), 1)      # far leg
        stone(16 - s * 6, 17 + bob, 22 - s * 6, 34 + bob, 1)                # far arm
        stone(15 - s * 7, 33, 24 - s * 7, 47 - (2 if s > 0 else 0))         # near leg
        stone(11, 13 + bob, 29, 36 + bob)
        stone(16, 3 + bob, 30, 15 + bob)
        stone(15 + s * 6, 16 + bob, 23 + s * 6, 35 + bob)                   # near arm
        d.rectangle((27, 8 + bob, 29, 10 + bob), (255, 206, 92, 255)); d.point((29, 8 + bob), (255, 246, 206, 255))
        d.line((26, 7 + bob, 30, 7 + bob), S[0] + (255,))
        spots = ((14, 14, 4), (21, 3, 5), (19 + s * 6, 16, 4))
    else:
        stone(23 + s * 3, 33, 31 + s * 3, 47 - (2 if s < 0 else 0), 1)      # far leg
        stone(32 - s, 17 + bob, 38 - s, 34 + bob - s * 2, 1)                # far arm
        stone(9 - s * 3, 33, 18 - s * 3, 47 - (2 if s > 0 else 0))          # near leg
        stone(8, 13 + bob, 33, 36 + bob)                                    # body
        stone(13, 3 + bob, 27, 15 + bob)                                    # head
        stone(1 + s, 16 + bob, 9 + s, 35 + bob + s * 2)                     # near arm
        spots = ((12, 14, 5), (28, 13, 4), (18, 3, 5), (4, 16, 3), (35, 18, 3))
        if view == 'front':
            for x in (16, 22):
                d.rectangle((x, 8 + bob, x + 2, 10 + bob), (255, 206, 92, 255)); d.point((x, 8 + bob), (255, 246, 206, 255))
            d.line((15, 7 + bob, 25, 7 + bob), S[0] + (255,)); crack((20, 22), (17, 29), (21, 34))
        else:                                                               # a mossy back with a seam
            crack((21, 16), (20, 22), (22, 28), (20, 35)); crack((22, 28), (28, 31))
            spots += ((14, 22, 5), (26, 21, 4), (17, 30, 4), (20, 6, 6))
    for x, y, r in spots:
        d.chord((x - r, y - 3 + bob, x + r, y + 4 + bob), 180, 360, MOSS[0] + (255,)); d.line((x - r + 2, y - 2 + bob, x + r - 3, y - 2 + bob), MOSS[1] + (255,))
    return np.asarray(im, float)

def ball(colours, n=12, rough=.12):
    a = np.zeros((n, n, 4)); Y, X = np.mgrid[0:n, 0:n] + .5
    r = np.hypot(X - n / 2, Y - n / 2) / (n / 2) + (rng.random((n, n)) - .5) * rough
    lit = r + (X + Y - n) / n * .35
    for c, edge in zip(colours, np.linspace(1.4, .35, len(colours))): a[(r < 1) & (lit < edge)] = [*c, 255]
    return a

FIRE = [(150, 38, 54), (232, 72, 58), (255, 134, 98), (255, 206, 92), (255, 248, 226)]
def burst(k):
    """An explosion in four steps: flash, fireball, breaking up, smoke."""
    n = 40; a = np.zeros((n, n, 4)); Y, X = np.mgrid[0:n, 0:n] + .5
    size = (.42, .82, 1.0, .96)[k]; colours = FIRE[2:] if k == 0 else FIRE if k < 3 else [S[0], S[1], S[2]]
    field = np.full((n, n), 9.0)
    for _ in range(11 if k else 5):
        t, q = rng.uniform(0, 2 * np.pi), rng.uniform(0, .58) * size * n / 2
        r = rng.uniform(.30, .46) * size * n / 2 * (1 if k < 2 else .78 if k == 2 else .62)
        field = np.minimum(field, np.hypot(X - n / 2 - np.cos(t) * q, Y - n / 2 - np.sin(t) * q) / r)
    field += (rng.random((n, n)) - .5) * .25
    for c, edge in zip(colours, np.linspace(1, .3, len(colours))): a[field < edge] = [*c, 255]
    if k >= 2: a[rng.random((n, n)) < (.10 if k == 2 else .30)] = 0
    return a

def balloon():
    im = np.zeros((60, 44, 4)); red = [(255, 134, 98), (232, 72, 58), (158, 38, 54)]; cream = [(255, 248, 226), (240, 216, 170), (184, 148, 130)]
    for y in range(46):
        t = (y + .5 - 21) / 21
        half = 21 * np.sqrt(max(0, 1 - t * t)) if t < 0 else 21 * (1 - (t / 1.2) ** 2 * 1.02) if t < 1.19 else 0
        if y >= 40: half = min(half, 5)
        for x in range(44):
            d = x + .5 - 22
            if abs(d) < half:
                s = d / half; band = int((np.arcsin(s) / np.pi + .5) * 8.999)
                l = -s * .7 - t * .5
                im[y, x] = [*(red if band % 2 == 0 else cream)[0 if l > .35 else 1 if l > -.4 else 2], 255]
    for y in range(44, 52): im[y, [17, 26]] = (92, 64, 52, 255)
    for y in range(51, 60):
        for x in range(16, 28):
            im[y, x] = [*((92, 60, 46) if y == 51 or y == 59 else (206, 148, 90) if x < 21 else (150, 98, 60) if x < 26 else (110, 70, 48)), 255]
            if y in (54, 57) and x < 26: im[y, x, :3] *= .85
    return im

if __name__ == '__main__':
    d = sys.argv[1]; os.makedirs(d, exist_ok=True)
    art = [('oak', oak(), 13), ('pine', pine(), 17), ('bush', bush(), 4), ('balloon', balloon(), 20)]
    for view in ('front', 'side', 'back'):
        for k in range(3): art.append(('golem_%s_%s' % (view, 'abc'[k]), golem(k, view), 11))
    art += [('rock', ball(S, rough=.3), 2.5), ('fire_a', ball(FIRE), 2.5), ('fire_b', ball(FIRE[1:], rough=.5), 2.5)]
    art += [('burst_%s' % 'abcd'[k], burst(k), 16) for k in range(4)]
    with open(os.path.join(d, 'objects.txt'), 'w') as f:
        f.write('# name, picture, height in texels\n')
        for n, a, tall in art:
            save(a, d, n); f.write('%-15s %-19s %s\n' % (n, n + '.png', tall))
