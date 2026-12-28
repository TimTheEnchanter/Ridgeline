#!/usr/bin/env python3
"""Generate the sample landscape: a wrapping height map and a lit colour map.

usage: mkland.py OUT_DIR [--size 1024] [--seed 7]
Writes height.png (8-bit grey), colour.png, places.txt (trees for mkobjects.py)
and sites.h (where the castle and villages stand). Needs numpy and Pillow.
"""
import argparse, os
import numpy as np
from PIL import Image

def lattice(n, cells, rng):
    """Periodic gradient noise and its derivatives."""
    a = rng.uniform(0, 2 * np.pi, (cells, cells))
    gx, gy = np.cos(a), np.sin(a)
    p = np.arange(n) * cells / n
    X, Y = np.meshgrid(p, p)
    xi, yi = X.astype(int), Y.astype(int)
    fx, fy = X - xi, Y - yi
    def g(ox, oy):
        i, j = (yi + oy) % cells, (xi + ox) % cells
        return gx[i, j] * (fx - ox) + gy[i, j] * (fy - oy)
    w = lambda t: t * t * t * (t * (t * 6 - 15) + 10)
    u, v = w(fx), w(fy)
    a_, b, c, d = g(0, 0), g(1, 0), g(0, 1), g(1, 1)
    return (a_ + (b - a_) * u) * (1 - v) + (c + (d - c) * u) * v

def fbm(n, start, octaves, rng, gain=0.5):
    out, amp, cells = 0, 1.0, start
    for _ in range(octaves):
        if cells >= n: break
        out = out + amp * lattice(n, cells, rng); amp *= gain; cells *= 2
    return out

def norm(a): return (a - a.min()) / (a.max() - a.min())
def step(a, lo, hi):
    t = np.clip((a - lo) / (hi - lo), 0, 1); return t * t * (3 - 2 * t)

def terrain(n, rng):
    """Ridged noise, with fine detail held back in valleys and on steep slopes."""
    base = norm(fbm(n, 3, 4, rng))
    total, amp, weight, cells = 0, 1.0, 1.0, 5
    dx = dy = 0
    for _ in range(7):
        if cells >= n // 2: break
        r = (1 - np.abs(lattice(n, cells, rng)) * 2.0) ** 2
        gx = (np.roll(r, -1, 1) - np.roll(r, 1, 1)) * n / cells * .06
        gy = (np.roll(r, -1, 0) - np.roll(r, 1, 0)) * n / cells * .06
        dx, dy = dx + gx * amp, dy + gy * amp
        total = total + amp * r * weight / (1 + .5 * (dx * dx + dy * dy))
        weight = np.clip(r * 1.6, 0, 1); amp *= 0.5; cells = cells * 2 + 1
    m = step(base, .40, .85)
    h = .10 + base * .28 + norm(total) * (.10 + .72 * m)
    return norm(h)

def soften(h, amount):
    """Take the needle points off summits; keeps the map wrapping."""
    f = np.fft.fft2(h); k = np.fft.fftfreq(h.shape[0])
    return np.fft.ifft2(f * np.exp(-2 * (np.pi * amount) ** 2 * (k[:, None] ** 2 + k[None] ** 2))).real

def shade(h, n, scale):
    """Sun from the north-west: slope lighting plus cast shadows."""
    gx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) * scale / 2
    gy = (np.roll(h, -1, 0) - np.roll(h, 1, 0)) * scale / 2
    l = np.array([-.62, -.42, .66]); l /= np.linalg.norm(l)
    d = np.clip((-gx * l[0] - gy * l[1] + l[2]) / np.sqrt(gx * gx + gy * gy + 1), 0, 1)
    lit = np.ones_like(h); H = h * scale
    flat = np.hypot(l[0], l[1])
    for k in range(2, 120, 2):
        sx, sy = int(round(-l[0] / flat * k)), int(round(-l[1] / flat * k))
        up = np.roll(H, (sy, sx), (0, 1)) - H - k * l[2] / flat
        lit = np.minimum(lit, 1 - np.clip(up / 5, 0, 1))
    return .46 + .82 * d * (.3 + .7 * lit)

def flat_sites(H, sea, count, reach, apart):
    """The levellest dry ground, best first, each at least `apart` from the rest."""
    n = H.shape[0]; found = []
    lo = hi = H
    for k in (1, 2, 4, 8, 16, reach - 31):          # running minimum and maximum
        for ax in (0, 1):
            lo = np.minimum(np.minimum(lo, np.roll(lo, k, ax)), np.roll(lo, -k, ax))
            hi = np.maximum(np.maximum(hi, np.roll(hi, k, ax)), np.roll(hi, -k, ax))
    score = hi - lo + (lo <= sea + 1) * 500.0
    Y, X = np.mgrid[0:n, 0:n]
    for _ in range(count):
        y, x = np.unravel_index(score.argmin(), score.shape); found.append((int(x), int(y)))
        dx, dy = (X - x + n // 2) % n - n // 2, (Y - y + n // 2) % n - n // 2
        score = score + (dx * dx + dy * dy < apart * apart) * 1000.0
    return found

class Builder:
    """Stamps buildings into the height map. The outermost texels of a block carry
    the wall colour, since those are the ones seen from the side."""
    def __init__(self, H, rgb, rng):
        self.H, self.rgb, self.rng, self.n = H, rgb, rng, H.shape[0]
        self.used = np.zeros(H.shape, bool)
    def level(self, cx, cy, r, soft):
        Y, X = np.mgrid[-r - soft:r + soft + 1, -r - soft:r + soft + 1]
        d = np.hypot(X, Y); iy, ix = (cy + Y) % self.n, (cx + X) % self.n
        g = float(np.median(self.H[iy, ix][d < r])); t = 1 - step(d, r, r + soft)
        self.H[iy, ix] = self.H[iy, ix] * (1 - t) + g * t
        return g
    def put(self, x, y, h, c):
        x %= self.n; y %= self.n
        self.H[y, x] = h; self.rgb[y, x] = np.clip(c, 0, 255); self.used[y, x] = True
    def shadow(self, x0, y0, x1, y1, r):
        for y in range(y0, y1 + r):
            for x in range(x0, x1 + r):
                k = (y % self.n, x % self.n)
                if (x >= x1 or y >= y1) and x - x0 >= (y - y1) and y - y0 >= (x - x1) and not self.used[k]:
                    self.rgb[k] *= .66
    def block(self, x0, y0, w, d, top, wall, roof, crenel=0, ridge=0):
        for j in range(d):
            for i in range(w):
                edge = i == 0 or j == 0 or i == w - 1 or j == d - 1
                h = top
                if edge:
                    f = 1.12 if i == 0 else 1.0 if j == 0 else .80 if j == d - 1 else .66
                    c = np.array(wall, float) * (f + self.rng.uniform(-.05, .05))
                    if crenel and (i + j) % 2 == 0: h += crenel
                else:
                    c = np.array(roof, float) * self.rng.uniform(.9, 1.08)
                    if ridge:
                        a, m = (i, w) if w <= d else (j, d)
                        k = min(a, m - 1 - a) / ((m - 1) / 2); h = top + 1 + ridge * k
                        c = c * (1.14 if a < m / 2 else .80)
                self.put(x0 + i, y0 + j, h, c)
    def tower(self, cx, cy, r, top, wall, roof):
        for j in range(-r, r + 1):
            for i in range(-r, r + 1):
                d = np.hypot(i, j)
                if d > r + .3: continue
                if d > r - (1.5 if r > 2 else 1.1):
                    self.put(cx + i, cy + j, top + ((i + j) % 2) * 2, np.array(wall, float) * (.90 - .24 * (i * .8 + j * .6) / r))
                else:
                    self.put(cx + i, cy + j, top + 1 + (r - d) * 2.6, np.array(roof, float) * (.98 - .3 * (i * .8 + j * .6) / r))
    def castle(self, cx, cy):
        g = self.level(cx, cy, 26, 14); stone, slate = (176, 166, 152), (104, 84, 92)
        self.shadow(cx - 18, cy - 18, cx + 18, cy + 18, 7)
        for j in range(-16, 17):
            for i in range(-16, 17): self.put(cx + i, cy + j, g, np.array((168, 148, 112)) * self.rng.uniform(.9, 1.06))
        for x, y, w, d in ((-18, -18, 37, 3), (-18, -18, 3, 37), (16, -18, 3, 37), (-18, 16, 14, 3), (5, 16, 14, 3)):
            self.block(cx + x, cy + y, w, d, g + 9, stone, (190, 180, 164), crenel=2)
        self.block(cx - 7, cy - 12, 15, 11, g + 18, stone, slate, crenel=2)
        for x, y in ((-17, -17), (17, -17), (-17, 17), (17, 17)): self.tower(cx + x, cy + y, 4, g + 15, stone, (176, 72, 58))
        for x in (-5, 5): self.tower(cx + x, cy + 17, 2, g + 12, stone, (176, 72, 58))
        self.tower(cx + 5, cy - 10, 3, g + 27, stone, (176, 72, 58))
    def village(self, cx, cy, count):
        self.level(cx, cy, 24, 14); put = []
        for _ in range(4000):
            if len(put) == count: break
            w, d = (7, 9) if self.rng.random() < .5 else (10, 7)
            x, y = self.rng.integers(-26, 26, 2)
            if np.hypot(x + w / 2, y + d / 2) > 25 or np.hypot(x + w / 2, y + d / 2) < 8: continue
            if any(x < a + c + 4 and a < x + w + 4 and y < b + e + 4 and b < y + d + 4 for a, b, c, e in put): continue
            put.append((x, y, w, d))
        for x, y, w, d in put:
            g = float(self.H[(cy + y + d // 2) % self.n, (cx + x + w // 2) % self.n])
            wall = [(226, 210, 178), (206, 178, 140), (232, 224, 206)][self.rng.integers(3)]
            roof = [(184, 88, 60), (160, 72, 56), (150, 116, 74)][self.rng.integers(3)]
            self.shadow(cx + x, cy + y, cx + x + w, cy + y + d, 3)
            self.block(cx + x, cy + y, w, d, g + 5, wall, roof, ridge=4)

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('out'); ap.add_argument('--size', type=int, default=1024)
    ap.add_argument('--seed', type=int, default=7)
    a = ap.parse_args(); n = a.size; rng = np.random.default_rng(a.seed)
    os.makedirs(a.out, exist_ok=True)
    h = terrain(n, rng)
    top, sea = 235.0, .12
    level = np.quantile(h, .24)                 # a quarter of the map is water
    water = h < level
    land = np.clip((h - level) / (h.max() - level), 0, 1)
    peaks = soften(land, 3.2); land = land + (peaks - land) * step(land, .18, .45)
    H = (sea + (1 - sea) * land ** 1.5) * top  # broad lowlands, sharp summits
    slope = np.hypot(np.roll(H, -1, 1) - np.roll(H, 1, 1), np.roll(H, -1, 0) - np.roll(H, 1, 0)) / 2
    patch = norm(fbm(n, 10, 6, rng, .6)); fine = rng.random((n, n))

    # Woods: single-texel trees that stand up from the ground.
    wood = (step(patch, .44, .56) * step(H, sea * top + 4, sea * top + 8)
            * (1 - step(H, 95, 120)) * (1 - step(slope, .9, 1.4)))
    tree = fine < wood * .34                    # undergrowth; real trees are objects
    solid = H / top
    light = shade(solid, n, top)
    H = H + tree * (1 + 1.5 * rng.random((n, n)))

    col = lambda *c: np.array(c, float)
    def mix(a_, b, t): return a_ + (b - a_) * t[..., None]
    rgb = mix(col(96, 138, 58), col(142, 152, 74), step(patch, .35, .62))
    rgb = mix(rgb, col(120, 122, 82), step(H, 80, 115))
    rgb = mix(rgb, col(206, 190, 138), 1 - step(H, sea * top + .6, sea * top + 2.4))
    rock = mix(np.broadcast_to(col(122, 108, 96), rgb.shape), col(146, 134, 124), patch)
    rgb = mix(rgb, rock, np.maximum(step(slope, 1.1, 1.9), step(H, 108, 135)))
    rgb = mix(rgb, col(238, 242, 250), step(H + patch * 26 - slope * 7, 140, 152))
    rgb = rgb * (.90 + .20 * fine)[..., None]
    rgb = np.where(tree[..., None], col(52, 88, 42) * (.8 + .5 * rng.random((n, n)))[..., None], rgb)
    warm = col(1.05, 1.0, .92); cool = col(.80, .90, 1.12)
    rgb = rgb * light[..., None] * mix(np.broadcast_to(cool, rgb.shape), warm, step(light, .4, .95))
    depth = step(level - h, 0, .09)
    sheet = mix(np.broadcast_to(col(76, 142, 158), rgb.shape), col(38, 88, 132), depth)
    ripple = norm(fbm(n, 64, 3, rng))
    rgb = np.where(water[..., None], sheet * (.92 + .18 * ripple)[..., None] * (.7 + .3 * light)[..., None], rgb)

    # A castle and two villages on the levellest ground.
    sites = flat_sites(H, sea * top, 3, 40, 230)
    build = Builder(H, rgb, rng)
    build.castle(*sites[0])
    for at in sites[1:]: build.village(*at, 11)

    # Trees, thickest in the woods, kept off water, cliffs and buildings.
    clear = np.ones((n, n))
    Y, X = np.mgrid[0:n, 0:n]
    for x, y in sites:
        d = np.hypot((X - x + n // 2) % n - n // 2, (Y - y + n // 2) % n - n // 2)
        clear *= step(d, 27, 34)
    dry = step(H, sea * top + 3, sea * top + 5) * (1 - step(slope, .8, 1.3)) * (1 - step(H, 112, 128)) * clear
    chance = dry * (.10 + .90 * step(patch, .42, .56))
    taken = np.zeros((n // 8 + 1, n // 8 + 1), int); places = []
    for i in rng.permutation(n * n)[:60000]:
        y, x = divmod(int(i), n)
        if len(places) >= 2600: break
        if rng.random() > chance[y, x] or taken[y // 8, x // 8] >= 1: continue
        taken[y // 8, x // 8] += 1
        high = step(H[y, x], 50, 85); r = rng.random()
        places.append((x, y, 'bush' if r < .22 else 'pine' if rng.random() < .25 + .75 * high else 'oak'))
    open(os.path.join(a.out, 'places.txt'), 'w').write(''.join('%d %d %s\n' % p for p in places))
    with open(os.path.join(a.out, 'sites.h'), 'w') as f:
        f.write('/* Written by mkland.py. */\n')
        for (x, y), k in zip(sites, ('CASTLE', 'VILLAGE1', 'VILLAGE2')): f.write('#define %s_X %d\n#define %s_Y %d\n' % (k, x, k, y))
    print('sites', sites, ' trees', len(places))

    Image.fromarray(np.clip(H.round(), 0, 255).astype(np.uint8)).save(os.path.join(a.out, 'height.png'))
    Image.fromarray(np.clip(rgb, 0, 255).astype(np.uint8)).save(os.path.join(a.out, 'colour.png'))
    print('water %.0f%%  woods %.0f%%  highest %d' % (water.mean() * 100, tree.mean() * 100, H.max()))

if __name__ == '__main__': main()
