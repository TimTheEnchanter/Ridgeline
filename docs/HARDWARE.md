# Running on a real GBA

Ridgeline runs on the real thing as it does in an emulator. On a GBA SP with a ChisFlash cart written by a GBxCart RW
v1.3: the cart reads correctly at all three speeds, the fastest (2/1) included, drawing
takes 0.5 to 0.9 percent longer than in mGBA, and the frame rate with music is the same,
20.6.

## What the ROMs need

Any flash cart that holds 4 MB or more. Ridgeline's examples save nothing, so leave out
every "SRAM patch", "batteryless" or "RTS" step that a guide for commercial games tells
you to do. The save type to choose is *none*.

A console only starts a ROM whose header holds a certain logo. That logo is not part of
Ridgeline. `make` says "for emulators" when it is missing. There are three ways to add it:

- Install devkitPro's `gba-dev` tools. `make` then finds their `gbafix` and uses it.
- Copy it from a GBA ROM that has it, such as a backup of a cartridge you own:
  `python3 tools/romheader.py mygame.gba --logo-from backup.gba`
- Let FlashGBX do it. After it has read an ordinary game cartridge once, it offers to fix the
  logo when you write a ROM without one.

## With a flash cart and a GBxCart RW v1.3

These steps were written for a ChisFlash cart.

The v1.3 board has no voltage switch. The program sets the voltage when you choose the
console, so the one thing to get right is to choose **Game Boy Advance** before writing:
that is 3.3 V, where Game Boy is 5 V.

1. **Get FlashGBX 5.1**, not the newest: version 5.2.1 dropped support for v1.3 boards.
   https://github.com/lesserkuma/FlashGBX/releases/tag/5.1 On Windows take the *Setup*
   package, which brings the USB driver (CH340/CH341). On Linux add yourself to the
   `dialout` (or `uucp`) group and remove `brltty` if it is installed.
2. **Plug in the writer with no cartridge in it**, start FlashGBX and press Connect. If it
   offers a firmware update, accept. It puts its own firmware ("L" versions) on the board;
   you can go back to insideGadgets' firmware later.
3. Unplug the USB cable, put the cart in, plug it in again and connect.
4. Choose **Game Boy Advance**. An empty or odd title is normal for a flash cart.
5. If the cart holds anything you want, use *Backup ROM* first. Writing replaces it.
6. Press *Write ROM* and pick the `.gba` file. Let it detect the flash cart by itself
   (*Analyze Flash Cart*). Many ChisFlash carts have an S29GL256 chip, which it knows.
7. Leave verifying on, and wait for it to say that the ROM was written and verified.
8. Unplug the USB cable before taking the cart out. Console off, cart in, console on.

There is a community plugin that brings v1.3 back to 5.2.1, but its own guide says that
writing with v1.3 has not been tried on real hardware. 5.1 is the safer choice.

If the cart is not detected, clean its contacts and seat it again; that is the usual cause.

## Other ways to write

- **Another USB writer**, such as ChisFlasher or GBFlash, with FlashGBX, as above. These
  work with the newest version.
- **A Nintendo DS or DS Lite** with its own DS flash cart, running GBABF. The released
  build of GBABF does not know the S29GL256S chip that many ChisFlash carts use; a newer
  build does.
- **SuperChis** is a different cart, with a microSD card. Copy the `.gba` file to the card
  with a card reader.

If the program does not recognise the cart, compare its suggestions with the version
printed on the board before writing. Read out anything you want to keep first: writing
replaces what is there.

## The hardware check

`build/hwcheck.gba` takes a little under a minute and then shows a table.

- **Reading the cartridge.** The map is read eight ways at each of three speeds. Ridgeline
  and most games use 3/1. If 3/1 shows bad reads, the cart or its contacts are at fault, not
  the engine: clean the contacts, write the ROM again, and if it persists change 0x4317 to
  0x4303 in `platform/crt0.s`. 2/1 is only for interest; a cart that manages it could run
  Ridgeline a little faster.
- **Thousand cycles.** Mean drawing time over 24 viewpoints, on this console and in mGBA
  0.10.5. A few percent either way is expected. 20 fps allows 842 thousand.
- **FPS with music.** A ten-second flight over the forest with the music player running.

To refresh the emulator's column after changing the engine, run `tests/hwcheck.py` and
build again.
