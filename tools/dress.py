#!/usr/bin/env python3
"""Colour a grey height picture, and plant trees on it.

usage: dress.py HEIGHT.png COLOUR.png [--sea 30] [--seed 1]
                [--places PLACES.txt --trees 700 --plant oak=6,pine=3,bush=3]

HEIGHT.png is square and 256, 512 or 1024 across. Everything up to --sea becomes
water; above it come sand, grass, rock on steep ground, and snow on top, all with
sunlight and shadows. COLOUR.png can be painted on afterwards, but it is written again
if this runs again: keep a changed one under another name.

--places writes a list of props for mkobjects.py. --plant names objects from your
objects.txt, each with how common it is. Those called pine or fir like high ground.
"""
import argparse, os, sys
import numpy as np
from PIL import Image
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mkland import fbm, norm, shade, soften, step

def main():
    ap = argparse.ArgumentParser(formatter_class=argparse.RawDescriptionHelpFormatter, description=__doc__)
    ap.add_argument('height'); ap.add_argument('colour'); ap.add_argument('--sea', type=int, default=30)
    ap.add_argument('--seed', type=int, default=1); ap.add_argument('--places')
    ap.add_argument('--trees', type=int, default=700); ap.add_argument('--plant', default='oak=6,pine=3,bush=3')
    a = ap.parse_args(); rng = np.random.default_rng(a.seed)
    H = np.asarray(Image.open(a.height).convert('L'), float); n = H.shape[0]
    if H.shape != (n, n) or n not in (256, 512, 1024):
        sys.exit('%s is %d x %d. It must be square, and 256, 512 or 1024 across.' % (a.height, H.shape[1], H.shape[0]))
    sea = a.sea; water = H <= sea
    if water.all(): sys.exit('%s is all water: nothing in it is brighter than %d.' % (a.height, sea))
    S = soften(H, 1.6)                                  # 256 heights make steps that light would show
    slope = np.hypot(np.roll(S, -1, 1) - np.roll(S, 1, 1), np.roll(S, -1, 0) - np.roll(S, 1, 0)) / 2
    patch = norm(fbm(n, max(4, n // 100), 6, rng, .6)); fine = rng.random((n, n))
    light = shade(np.maximum(S, sea) / 235, n, 235.)
    col = lambda *c: np.array(c, float)
    def mix(p, q, t): return p + (q - p) * t[..., None]
    rgb = mix(col(96, 138, 58), col(142, 152, 74), step(patch, .35, .62))
    rgb = mix(rgb, col(120, 122, 82), step(H, 80, 115))
    rgb = mix(rgb, col(206, 190, 138), 1 - step(H, sea + 1.5, sea + 5))
    rock = mix(np.broadcast_to(col(122, 108, 96), rgb.shape), col(146, 134, 124), patch)
    rgb = mix(rgb, rock, np.maximum(step(slope, 1.5, 2.4), step(H, 112, 140)))
    rgb = mix(rgb, col(238, 242, 250), step(H + patch * 26 - slope * 5, 150, 164))
    rgb = rgb * (.90 + .20 * fine)[..., None]
    rgb = rgb * light[..., None] * mix(np.broadcast_to(col(.80, .90, 1.12), rgb.shape), col(1.05, 1.0, .92), step(light, .4, .95))
    sheet = mix(np.broadcast_to(col(76, 142, 158), rgb.shape), col(38, 88, 132), step(sea - H, 0, 10))
    ripple = norm(fbm(n, n // 16, 3, rng))
    rgb = np.where(water[..., None], sheet * (.92 + .18 * ripple)[..., None] * (.7 + .3 * light)[..., None], rgb)
    os.makedirs(os.path.dirname(a.colour) or '.', exist_ok=True)
    Image.fromarray(np.clip(rgb, 0, 255).astype(np.uint8)).save(a.colour)
    if a.places:
        kinds = [(k.split('=')[0], float((k.split('=') + ['1'])[1])) for k in a.plant.split(',') if k]
        chance = step(H, sea + 4, sea + 7) * (1 - step(slope, 1.2, 2.2)) * (1 - step(H, 115, 135)) * (.12 + .88 * step(patch, .42, .58))
        taken = set(); out = []
        for i in rng.permutation(n * n):
            if len(out) >= a.trees or not kinds: break
            y, x = divmod(int(i), n)
            if rng.random() > chance[y, x] or (y // 8, x // 8) in taken: continue
            if max(abs(x - n // 2), abs(y - n // 2)) < 10: continue             # room to start
            taken.add((y // 8, x // 8)); high = float(step(H[y, x], sea + 20, sea + 55))
            w = np.array([k[1] * (.2 + 2 * high if k[0] in ('pine', 'fir') else 1.3 - high) for k in kinds])
            out.append((x, y, kinds[rng.choice(len(kinds), p=w / w.sum())][0]))
        open(a.places, 'w').write(''.join('%d %d %s\n' % p for p in out))
    print('%s: %.0f%% water, highest %d%s' % (a.colour, 100 * water.mean(), H.max(), ', %d trees' % len(out) if a.places else ''))

if __name__ == '__main__': main()
