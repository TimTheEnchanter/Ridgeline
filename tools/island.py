#!/usr/bin/env python3
"""Make a grey height picture of an island to start from.

usage: island.py HEIGHT.png [--size 512] [--seed 1] [--sea 30]

White is high, black is low, and everything up to --sea is water. Open the result in
any paint program and change it as you like; then dress.py colours it. The middle of
the picture is always dry, gentle ground, which is a good place to start a game.
"""
import argparse, os, sys
import numpy as np
from PIL import Image
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mkland import fbm, norm, soften, step

def main():
    ap = argparse.ArgumentParser(formatter_class=argparse.RawDescriptionHelpFormatter, description=__doc__)
    ap.add_argument('out'); ap.add_argument('--size', type=int, default=512, choices=(256, 512, 1024))
    ap.add_argument('--seed', type=int, default=1); ap.add_argument('--sea', type=int, default=30)
    a = ap.parse_args(); n = a.size; rng = np.random.default_rng(a.seed)
    y, x = (np.mgrid[0:n, 0:n] - n / 2) / (n / 2)
    far = np.hypot(x, y)
    cells = n // 128 + 2
    lumps = norm(fbm(n, cells, 6, rng)); ridge = 1 - abs(fbm(n, cells + 1, 5, rng)) * 2.4
    coast = far + (norm(fbm(n, cells, 4, rng)) - .5) * .55
    land = 1 - step(coast, .60, .84)                    # 1 inland, 0 at sea
    peaks = step(far, .16, .42) * step(lumps, .42, .80) * np.clip(ridge, 0, 1)
    h = a.sea - 14 + land * (22 + 26 * lumps) + land * peaks * 135
    h = soften(h, 2.0)
    calm = 1 - step(far, .05, .15)                      # the middle: a meadow
    h = h * (1 - calm) + (a.sea + 14 + 5 * lumps) * calm
    os.makedirs(os.path.dirname(a.out) or '.', exist_ok=True)
    Image.fromarray(np.clip(h.round(), 0, 255).astype(np.uint8)).save(a.out)
    print('%s: %d x %d, %.0f%% land, highest %d' % (a.out, n, n, 100 * (h > a.sea).mean(), h.max()))

if __name__ == '__main__': main()
