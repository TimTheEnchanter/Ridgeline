#!/usr/bin/env python3
"""Convert a height image and a colour image into a Ridgeline map.

usage: mkmap.py HEIGHT COLOUR OUT_BASE [--name NAME] [--haze R,G,B] [--plan PLAN]
                [--objects COLOURS.json]

Both images must be square, the same size, and 256, 512 or 1024 across.
Writes OUT_BASE.bin, OUT_BASE.s and OUT_BASE.h; the map is `const rl_map NAME`.

The plan lists the view's bands from near to far as STEP:LEVEL:HAZE.
  STEP   texels between samples (1, 2, 4 ...; each at most double the last)
  LEVEL  how many times the map is halved for that band
  HAZE   percent blended towards the haze colour
Every band is 16 samples deep. Distance fog is baked into the colours here, so
it costs nothing while drawing; bands sharing a level but not a haze value cost
ROM instead.

Give --objects the .json file that mkobjects.py writes, so that the palette also
suits the objects and they fade into the same haze.
"""
import argparse, json, os, sys
import numpy as np
from PIL import Image

PLAN = '1:0:0 1:0:0 2:0:0 2:1:4 4:1:10 4:1:18 8:2:32 8:2:50'

def halve(a):
    return (a[0::2, 0::2] + a[1::2, 0::2] + a[0::2, 1::2] + a[1::2, 1::2]) / 4

def main():
    ap = argparse.ArgumentParser(formatter_class=argparse.RawDescriptionHelpFormatter, description=__doc__)
    ap.add_argument('height'); ap.add_argument('colour'); ap.add_argument('out')
    ap.add_argument('--name'); ap.add_argument('--haze', default='190,208,226')
    ap.add_argument('--plan', default=PLAN)
    ap.add_argument('--objects')
    a = ap.parse_args()
    name = a.name or os.path.basename(a.out)
    H = np.asarray(Image.open(a.height).convert('L'), float)
    C = np.asarray(Image.open(a.colour).convert('RGB'), float)
    n = H.shape[0]
    if H.shape != (n, n) or C.shape[:2] != (n, n) or n not in (256, 512, 1024):
        sys.exit('images must be square, equal in size, and 256, 512 or 1024 across')
    haze = np.array([float(v) for v in a.haze.split(',')])
    plan = [tuple(int(v) for v in b.split(':')) for b in a.plan.split()]
    if not 1 <= len(plan) <= 10: sys.exit('a plan needs 1 to 10 bands')
    if plan[0][1] != 0: sys.exit('the first band must use level 0')
    last = 0
    for st, lv, hz in plan:
        if st < 1 or st & (st - 1): sys.exit('steps must be powers of two')
        if last and st not in (last, last * 2): sys.exit('each step must equal or double the one before')
        if n >> lv < 64: sys.exit('level %d is too small for this map (64 texels is the least)' % lv)
        last = st
    reach = sum(16 * p[0] for p in plan)
    if reach > n // 2: print('warning: the view reaches %d texels, over half the map; repeats may show' % reach)

    levels = [(H, C)]
    while len(levels) <= max(p[1] for p in plan):
        h, c = levels[-1]
        levels.append((halve(h), np.dstack([halve(c[..., i]) for i in range(3)])))

    # One palette for every distinct plane, sampled evenly from each.
    keys = sorted({(lv, hz) for _, lv, hz in plan})
    tint = {k: levels[k[0]][1] * (1 - k[1] / 100) + haze * k[1] / 100 for k in keys}
    rng = np.random.default_rng(1)
    pick = [tint[k].reshape(-1, 3)[rng.integers(0, tint[k].shape[0] ** 2, 60000)] for k in keys]
    paints = np.array(json.load(open(a.objects))['colours'], float) if a.objects else None
    if paints is not None:                      # near, unhazed bands matter most
        for st, lv, hz in plan:
            pick.append(np.repeat(paints * (1 - hz / 100) + haze * hz / 100, 420 if hz < 5 else 60, 0))
    sample = np.clip(np.concatenate(pick), 0, 255).astype(np.uint8)
    rng.shuffle(sample)
    side = int(len(sample) ** .5)
    q = Image.fromarray(sample[:side * side].reshape(side, side, 3)).quantize(255, Image.MEDIANCUT, kmeans=4)
    pal = np.array(q.getpalette()[:765], np.uint8).reshape(-1, 3)
    pal = np.vstack([pal, np.zeros((255 - len(pal), 3), np.uint8)])
    pal5 = np.round(pal / 255 * 31).astype(int)

    # Nearest colour through a 6-bit-per-channel lookup cube.
    g = (np.arange(64) * 4 + 2).astype(float)
    cube = np.empty((64, 64, 64), np.uint8); P = pal5 * 255 / 31; w = np.array([.9, 1.2, .7])
    gg, bb = np.meshgrid(g, g, indexing='ij')
    for r in range(64):
        px = np.stack([np.full_like(gg, g[r]), gg, bb], -1)[:, :, None, :]
        cube[r] = (((px - P) * w) ** 2).sum(-1).argmin(-1)

    blob, where = bytearray(), {}
    for k in keys:
        t = np.clip(tint[k], 0, 255).astype(int) >> 2
        where[k] = len(blob)
        blob += np.clip(levels[k[0]][0].round(), 0, 255).astype(np.uint8).tobytes()
        blob += (cube[t[..., 0], t[..., 1], t[..., 2]] + 1).astype(np.uint8).tobytes()
    os.makedirs(os.path.dirname(a.out) or '.', exist_ok=True)
    open(a.out + '.bin', 'wb').write(blob)

    lg = lambda v: v.bit_length() - 1
    words = [0] + [int(r | gr << 5 | b << 10) for r, gr, b in pal5]
    with open(a.out + '.s', 'w') as f:
        f.write('@ Made by mkmap.py from %s and %s\n' % (os.path.basename(a.height), os.path.basename(a.colour)))
        f.write('        .section .rodata\n        .align 2\n        .global %s\n%s:\n' % (name, name))
        f.write('        .byte %d, %d, %d, 0\n        .word %s_palette\n' % (lg(n), len(plan), int(H.max()), name))
        for st, lv, hz in plan:
            f.write('        .word %s_planes + %d\n        .byte %d, %d, 0, 0\n' % (name, where[lv, hz], lg(n >> lv), lg(st)))
        f.write('        .fill %d, 1, 0\n        .word %s\n        .word %s_tints\n%s_palette:\n' % (8 * (10 - len(plan)), name + '_objects' if paints is not None else 0, name, name))
        for i in range(0, 256, 8): f.write('        .hword ' + ', '.join('0x%04X' % v for v in words[i:i + 8]) + '\n')
        f.write('%s_tints:\n' % name)            # for ground that changes: scorched, then each band's haze
        for k in range(len(plan) + 1):
            t = P * .52 + np.array([88., 70., 56.]) * .48 if k == 0 else P * (1 - plan[k - 1][2] / 100) + haze * plan[k - 1][2] / 100
            row = [0] + [int(x) + 1 for x in (((t[:, None] - P[None]) * w) ** 2).sum(-1).argmin(-1)]
            if k and not plan[k - 1][2]: row = list(range(256))
            for i in range(0, 256, 32): f.write('        .byte ' + ','.join(map(str, row[i:i + 32])) + '\n')
        if paints is not None:
            f.write('%s_objects:\n' % name)
            for st, lv, hz in plan:
                t = np.clip(paints * (1 - hz / 100) + haze * hz / 100, 0, 255)
                near = ((((t[:, None] - P[None]) * w) ** 2).sum(-1).argmin(-1) + 1) * 257
                row = [0] + [int(x) for x in near] + [0] * (63 - len(near))
                for i in range(0, 64, 8): f.write('        .hword ' + ', '.join('0x%04X' % x for x in row[i:i + 8]) + '\n')
        f.write('        .section .maps, "a", %%progbits\n        .align 2\n%s_planes:\n        .incbin "%s.bin"\n' % (name, a.out))
    with open(a.out + '.h', 'w') as f:
        f.write('#include "ridgeline.h"\nextern const rl_map %s;\n' % name)
        f.write('#define %s_HAZE RL_RGB(%d, %d, %d)      /* for the horizon in rl_set_sky */\n' % (name.upper(), *(int(v) >> 3 for v in haze)))
        f.write('#define %s_SIZE %d\n' % (name.upper(), n))
    print('%s: %d bands, view %d texels, %.2f MB' % (name, len(plan), reach, len(blob) / 1048576))

if __name__ == '__main__': main()
