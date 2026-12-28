#!/usr/bin/env python3
"""Start a new game: a folder with a walkable island, ready to change.

usage: newgame.py FOLDER [--seed N] [--size 512]

Then `cd FOLDER` and `make`. --seed gives a different island.
"""
import argparse, os, re, shutil, subprocess, sys

def main():
    ap = argparse.ArgumentParser(formatter_class=argparse.RawDescriptionHelpFormatter, description=__doc__)
    ap.add_argument('folder'); ap.add_argument('--seed', type=int); ap.add_argument('--size', type=int, choices=(256, 512, 1024))
    a = ap.parse_args()
    home = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    if os.path.exists(a.folder) and os.listdir(a.folder): sys.exit('%s already exists and is not empty' % a.folder)
    if ' ' in os.path.abspath(a.folder) or ' ' in home: sys.exit('make cannot handle spaces in folder names; please use a path without them')
    shutil.copytree(os.path.join(home, 'starter'), a.folder, dirs_exist_ok=True, ignore=shutil.ignore_patterns('build', '*.gba'))
    name = re.sub(r'[^a-z0-9_-]', '', os.path.basename(os.path.abspath(a.folder)).lower()) or 'game'
    where = os.path.relpath(home, a.folder).replace(os.sep, '/')
    m = os.path.join(a.folder, 'Makefile'); s = open(m).read()
    s = re.sub(r'(?m)^RIDGELINE := .*', 'RIDGELINE := ' + where, s)
    s = re.sub(r'(?m)^NAME      := .*', 'NAME      := ' + name, s)
    s = re.sub(r'(?m)^TITLE     := .*', 'TITLE     := ' + name.upper()[:12], s)
    open(m, 'w').write(s)
    if a.seed is not None or a.size:
        subprocess.run([sys.executable, os.path.join(home, 'tools', 'island.py'), os.path.join(a.folder, 'art', 'height.png'),
                        '--seed', str(a.seed or 1), '--size', str(a.size or 512)], check=True)
    print('Made %s. Now:\n    cd %s\n    make\nand open %s.gba in an emulator.' % (a.folder, a.folder, name))

if __name__ == '__main__': main()
