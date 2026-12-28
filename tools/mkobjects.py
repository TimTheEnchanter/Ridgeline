#!/usr/bin/env python3
"""Convert pictures into Ridgeline objects, and optionally place scenery.

usage: mkobjects.py LIST OUT_BASE [--place PLACES --size MAP_SIZE] [--even]

LIST is a text file with one object per line:
    NAME  PICTURE.png  HEIGHT
HEIGHT is how tall the object stands, in texels. Pictures have a transparent
background, are 4 to 96 pixels each way, and sit on their bottom edge. All
objects in a list share 63 colours. Lines starting with # are ignored.

PLACES puts fixed scenery on the map, one prop per line:  X Y NAME

The shared colours follow the number of dots, so large pictures get most of them.
--even gives every picture the same say.

Writes OUT_BASE.s, OUT_BASE.h and OUT_BASE.json. Pass the .json to mkmap.py.
"""
import argparse, json, os, sys
import numpy as np
from PIL import Image

def shrink(a):
    """Half size, averaging colour by coverage."""
    q = a.reshape(a.shape[0] // 2, 2, a.shape[1] // 2, 2, 4)
    w = q[..., 3:]
    alpha = w.mean((1, 3))
    rgb = (q[..., :3] * w).sum((1, 3)) / np.maximum(w.sum((1, 3)), 1e-6)
    return np.dstack([rgb, alpha])

def main():
    ap = argparse.ArgumentParser(formatter_class=argparse.RawDescriptionHelpFormatter, description=__doc__)
    ap.add_argument('list'); ap.add_argument('out')
    ap.add_argument('--even', action='store_true'); ap.add_argument('--place'); ap.add_argument('--size', type=int, default=1024)
    a = ap.parse_args()
    here = os.path.dirname(a.list); base = os.path.basename(a.out)
    names, art = [], []
    for ln in open(a.list):
        p = ln.split()
        if not p or p[0].startswith('#'): continue
        im = np.asarray(Image.open(os.path.join(here, p[1])).convert('RGBA'), float)
        h, w = im.shape[:2]
        if h > 96 or w > 96: sys.exit('%s is larger than 96 pixels' % p[1])
        W, H = max(4, -(-w // 4) * 4), max(4, -(-h // 4) * 4)
        pad = np.zeros((H, W, 4)); x0 = (W - w) // 2; pad[H - h:, x0:x0 + w] = im
        pad[..., 3] = pad[..., 3] >= 128
        tall = float(p[2])
        names.append(p[0]); art.append((pad, tall * H / h * W / H, tall * H / h))

    levels = []
    for pad, _, _ in art:
        l1 = shrink(pad); levels.append([pad, l1, shrink(l1)])
    solid = np.concatenate([l[..., :3][l[..., 3] >= .5] for ls in levels for l in ls[:2]])
    if a.even:
        each = [np.concatenate([l[..., :3][l[..., 3] >= .5] for l in ls[:2]]) for ls in levels]
        solid = np.concatenate([e[np.linspace(0, len(e) - 1, 4000).astype(int)] for e in each if len(e)])
    px = np.clip(solid, 0, 255).astype(np.uint8)
    q = Image.fromarray(px[None]).quantize(63, Image.MEDIANCUT, kmeans=4)
    used = len(q.getcolors())
    pal = np.array(q.getpalette()[:used * 3], float).reshape(-1, 3)
    if a.even:                                  # a few dots of an unusual colour, such as eyes, count too
        rough = Image.fromarray(px[None]).quantize(47, Image.MEDIANCUT, kmeans=4).convert('RGB')
        pal = np.array([c for _, c in sorted(rough.getcolors(256))], float); px = px.astype(float)
        gap = ((px[:, None] - pal) ** 2).sum(-1).min(1)
        while len(pal) < 63 and gap.max() > 60:
            pal = np.vstack([pal, px[gap.argmax()]]); gap = np.minimum(gap, ((px - pal[-1]) ** 2).sum(-1))
        for _ in range(4):
            near = ((px[:, None] - pal) ** 2).sum(-1).argmin(1)
            pal = np.array([px[near == k].mean(0) if (near == k).any() else pal[k] for k in range(len(pal))])
        used = len(pal)

    with open(a.out + '.s', 'w') as f:
        f.write('@ Made by mkobjects.py from %s\n        .section .rodata\n' % os.path.basename(a.list))
        for n, (pad, ww, wh), ls in zip(names, art, levels):
            H, W = pad.shape[:2]
            f.write('        .align 2\n        .global %s\n%s:\n        .byte %d, %d\n        .hword %d, %d, 0\n' % (n, n, W, H, round(ww * 256), round(wh * 256)))
            f.write('        .word %d, %d\n        .word %s_0, %s_1, %s_2\n' % (round(H / wh * 65536), round(wh / H * 65536), n, n, n))
            for i, l in enumerate(ls):
                on = l[..., 3] >= (.5 if i == 0 else .45)
                idx = ((l[..., None, :3] - pal) ** 2).sum(-1).argmin(-1) + 1
                idx = np.where(on, idx, 0)
                data = []
                for x in range(idx.shape[1]):               # first and last solid rows
                    r = np.nonzero(idx[:, x])[0]
                    data += [int(r[0]), int(r[-1]) + 1] if len(r) else [0, 0]
                data += [int(v) for v in idx.T.ravel()]
                f.write('%s_%d:\n' % (n, i))
                for k in range(0, len(data), 24): f.write('        .byte ' + ','.join(map(str, data[k:k + 24])) + '\n')
        if a.place:
            cell = a.size // 16; cells = [[] for _ in range(256)]
            for ln in open(a.place):
                p = ln.split()
                if not p: continue
                x, y = int(p[0]) % a.size, int(p[1]) % a.size
                cells[y // cell * 16 + x // cell].append((x, y, names.index(p[2])))
            f.write('        .align 2\n        .global %s_scenery\n%s_scenery: .word %s_images, %s_props, %s_cells, 0\n' % ((base,) * 5))
            f.write('%s_images: .word %s\n%s_props:\n' % (base, ', '.join(names), base))
            starts, n = [0], 0
            for c in cells:
                for x, y, k in c: f.write('        .hword %d, %d\n        .byte %d, %d\n' % (x, y, k, (x * 7 + y * 13) // 5 % 2 * 2))
                n += len(c); starts.append(n)
            f.write('%s_cells: .hword %s\n' % (base, ', '.join(map(str, starts))))
            print('%d props, at most %d in one cell' % (n, max(map(len, cells))))
    with open(a.out + '.h', 'w') as f:
        f.write('#include "ridgeline.h"\nextern const rl_image %s;\n' % ', '.join(names))
        if a.place: f.write('extern const rl_scenery %s_scenery;\n' % base)
    json.dump({'colours': pal.tolist()}, open(a.out + '.json', 'w'))
    print('%s: %d objects, %d colours' % (base, len(names), used))

if __name__ == '__main__': main()
