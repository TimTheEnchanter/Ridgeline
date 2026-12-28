# Ridgeline

A 3D landscape engine for the Game Boy Advance. Paint a grey picture of hills, type `make`,
and walk around in them.

![Scenes from the demo and the example games](docs/images/ridgeline.png)

- Full-screen landscapes, with free turning, banking, and looking up and down
- About 20 pictures a second on a real GBA, with sound; you choose between detail and speed
- Trees, creatures and buildings that hills hide properly
- Ground that can be blown up or reshaped during play
- Helpers for aiming, hits, sight and directions
- C, with the slow parts in ARM assembly. No other library needed
- MIT licence: use it for anything, free or sold

## Start here

**[Make your first game](docs/FIRST_GAME.md)** is a step-by-step guide. It says what to
install, and goes from an empty folder to a small finished game. In short:

    git clone https://github.com/TimTheEnchanter/Ridgeline ridgeline
    python3 ridgeline/tools/newgame.py mygame
    cd mygame
    make

Then open `mygame.gba` in an emulator, or put it on a flash cartridge.

## What is in here

| | |
| --- | --- |
| [docs/FIRST_GAME.md](docs/FIRST_GAME.md) | the guide |
| [docs/MANUAL.md](docs/MANUAL.md) | everything the engine can do |
| [docs/HARDWARE.md](docs/HARDWARE.md) | playing on a real GBA |
| [docs/DESIGN.md](docs/DESIGN.md) | how it works inside, timings and limits |
| `include/`, `src/` | the engine |
| `extras/` | buttons, on-screen text and sound, for games that want them |
| `starter/` | what `newgame.py` copies |
| `tools/` | make islands, colour them, and convert pictures |
| `examples/` | see below |

## Examples

`make` in this folder builds them all into `build/`.

- **`examples/first`**: the game from the guide, step by step.
- **`examples/fivefires`**: a complete small game. Light five beacons, each guarded by golems,
  and face what wakes at the castle.
- **`examples/flyover`**: a flying and walking demo that also plays itself.
- **`examples/hwcheck`**: tests a flash cartridge and measures the speed of a real GBA.

[The manual](docs/MANUAL.md#the-examples) has their controls.

## Good to know

A height map is seen from above, so caves, bridges and overhangs are not possible. Things
that stand on it are flat pictures that turn to face you. The engine uses the GBA's 256-colour
bitmap mode, so there are no tile backgrounds, but sprites work as usual.

Something broken or unclear? Please open an issue. [CONTRIBUTING.md](CONTRIBUTING.md) says
how to run the tests.

## Licence

Ridgeline, its examples, art and music are under the [MIT licence](LICENSE), copyright 2026
James Parrott. `third_party/maxmod` is Mukunda Johnson's Maxmod, under
[its own licence](third_party/maxmod/maxmod_license.txt) (ISC). It is only in games that play sound.
