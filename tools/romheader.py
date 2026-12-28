#!/usr/bin/env python3
"""Fill in a GBA ROM's header, so that a real console will start it.

usage: romheader.py GAME.gba [--title "MY GAME"] [--code AMYG] [--gbafix PROGRAM]
                    [--logo-from ANY.gba]

A console only starts a ROM whose header holds a certain logo. This tool does not
include the logo. It comes from devkitPro's gbafix if that is installed, or can be
copied from any GBA ROM that has it. Emulators do not mind if it is missing, and
FlashGBX can add it when it writes a cartridge.
"""
import argparse, shutil, subprocess, sys

def main():
    ap = argparse.ArgumentParser(formatter_class=argparse.RawDescriptionHelpFormatter, description=__doc__)
    ap.add_argument('rom'); ap.add_argument('--title'); ap.add_argument('--code')
    ap.add_argument('--gbafix', default='gbafix'); ap.add_argument('--logo-from')
    a = ap.parse_args()
    d = bytearray(open(a.rom, 'rb').read())
    if len(d) < 192: sys.exit('%s is too short to be a ROM' % a.rom)
    clean = lambda s, n: ''.join(c for c in s.upper() if 32 <= ord(c) < 96)[:n].encode().ljust(n, b'\0')
    if a.title: d[0xA0:0xAC] = clean(a.title, 12)
    if a.code: d[0xAC:0xB0] = clean(a.code, 4)
    if a.logo_from:
        other = open(a.logo_from, 'rb').read()
        if len(other) < 192 or not any(other[4:0xA0]): sys.exit('%s has no logo to copy' % a.logo_from)
        d[4:0xA0] = other[4:0xA0]
    d[0xB2] = 0x96
    d[0xBD] = -(sum(d[0xA0:0xBD]) + 0x19) & 255
    open(a.rom, 'wb').write(d)
    if not any(d[4:0xA0]) and shutil.which(a.gbafix):
        subprocess.run([a.gbafix, a.rom], check=True, stdout=subprocess.DEVNULL)
        d = open(a.rom, 'rb').read()
    real = any(d[4:0xA0])
    print('%s is ready, %.2f MB%s' % (a.rom, len(d) / 1048576, '' if real else ' (for emulators; see docs/HARDWARE.md for a real GBA)'))

if __name__ == '__main__': main()
