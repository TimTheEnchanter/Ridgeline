# Ridgeline manual

New here? Start with [Your first game](FIRST_GAME.md). This is the reference for the rest;
`include/ridgeline.h` has the exact details of every call.

- [A frame](#a-frame)
- [Your own maps](#your-own-maps)
- [Objects](#objects)
- [Changing the ground](#changing-the-ground)
- [Game play](#game-play)
- [Speed](#speed)
- [Sound](#sound)
- [The extras](#the-extras)
- [Using it with other libraries](#using-it-with-other-libraries)
- [The examples](#the-examples)

## A frame

```c
rl_render(&cam);                     /* the land */
rl_add_objects(things, count);       /* what must be seen */
rl_add_scenery(&things_scenery);     /* what may be left out if there is no time */
rl_show();                           /* draws those, and shows the picture */
```

The camera has a place, a height, and three angles. `yaw` turns, 65536 to the circle.
`pitch` moves the horizon by so many screen rows. `roll` banks; keep it within 0x1800 either way.

`rl_vblank` must run in the VBlank interrupt. `extras/gba.c` does that for you.

## Your own maps

With `ridgeline.mk`, `art/height.png` is all it takes, and the settings at the top of that file
do the rest. To paint the colours yourself, make a start with

    python3 tools/dress.py art/height.png art/colour.png

paint on the result, light and shadow included, and set `COLOUR := art/colour.png`. In the
same way, `PLACES := art/places.txt` takes a list of props of your own, one `X Y NAME` a line.

Without `ridgeline.mk`, call the converter yourself:

    python3 tools/mkmap.py height.png colour.png out/mymap --haze 190,206,230

Both pictures are square and 256, 512 or 1024 across. Maps wrap, so opposite edges should
match. `--plan` sets the drawing distance and haze; `mkmap.py -h` explains the format. Keep the
view under half the map, or the same hill shows twice.

`rl_set_distance` cuts the view short at run time, but the haze stays as baked, so land beyond
the cut simply vanishes. For a game that always uses a short view, give the map a shorter plan
with its haze reaching about 40 or more in the last band.

`tools/mkland.py` made the demo's landscape, with its castle and villages.

## Objects

An object is a picture that stands in the world and faces the camera. Moving things
go in an array of your own:

```c
rl_object golem = { x, y, 0, &golem_a, RL_ON_GROUND };

rl_render(&cam);
rl_add_objects(&golem, 1);             /* first, so they always get a place */
rl_add_scenery(&things_scenery);       /* a whole forest */
rl_show();
```

To animate one, change its `image`. To show it from several sides, draw a picture for each and
let `rl_facing` choose. All pictures in one `objects.txt` share 63 colours.

Without `ridgeline.mk`, convert pictures and scenery with:

    python3 tools/mkobjects.py objects.txt out/objects --place places.txt
    python3 tools/mkmap.py height.png colour.png out/mymap --objects out/objects.json

`rl_set_object_detail` sets how much time objects may take. When a crowd of trees
uses up the budget, the most distant ones are left out. Objects from
`rl_add_objects` are never dropped for scenery.

Buildings are best made as part of the height map, as the demo's castle and villages
are: they are then solid from every side. `Builder` in `tools/mkland.py` shows how.

## Changing the ground

```c
static unsigned memory[40 * 3840 / 4] __attribute__((section(".sbss")));   /* EWRAM */

rl_set_changes(memory, sizeof memory);          /* once, after rl_set_map */
rl_blast(x, y, height, 7, sea_level);           /* a crater 7 texels in radius */
rl_shape(x, y, 10, my_function, my_data);       /* anything else, texel by texel */
```

Everything follows: the picture, heights, clipping, sight and hits. The map in ROM is
divided into 32x32 blocks, and only blocks that change take memory. When it runs out,
changed blocks out of sight are given up, farthest first, and go back to how they were.

## Game play

| Call | Answers |
| --- | --- |
| `rl_facing` | which side of something the camera sees |
| `rl_can_see` | is there ground in the way between two points? |
| `rl_aim` | the line through a point on the screen |
| `rl_trace` | what a line hits first: ground, an object, or scenery |
| `rl_remove_scenery` | fells the trees around a point |
| `rl_angle`, `rl_offset` | directions and distances on a map that wraps |

Two habits worth copying from Five Fires. Let near misses count, because aiming on a small screen is
hard. And never let water or rock stop the player for good: slow them down.

## Speed

A picture of land alone takes one and a half to two screen frames, and a forest makes it about
two and a half. The game's own work comes on top. When it is too slow, in order of effect:

1. `rl_set_object_detail(6, 120)`: fewer distant trees.
2. `rl_set_distance(5)`, or a shorter plan: a nearer horizon.
3. Fewer craters in view at once: changed ground is slower to draw.

`rl_waiting` tells whether the last picture is still waiting to be shown, which is a measure of
the time to spare. The demo uses it to adjust its trees as it goes.

## Sound

Ridgeline makes no sound itself, but `extras/sound.c` plays music and effects through Maxmod,
which is included. With `ridgeline.mk`, set `SOUNDBANK` and use the calls in `extras/sound.h`.

A sound bank is made by `mmutil`, a tool that comes with
[devkitPro](https://devkitpro.org) and as [source](https://github.com/devkitPro/mmutil). It takes music in MOD, S3M, XM or IT
format and effects as WAV:

    mmutil tune.xm jump.wav -osound/soundbank.bin -hsound/soundbank.h

Keep music to 8 channels. `examples/fivefires/mksound.py` shows how to make both by program.

To use another sound library, two things matter:

- Mix in the VBlank interrupt, because a picture takes about three of them to draw.
- Never call the library from the main program while that is going on. Queue requests, and
  let the interrupt make the calls.

The interrupt handler must run on the main stack, as `platform/crt0.s` does; the interrupt
stack is too small for mixing. Sound costs about 13% of the processor and 7 KB of IWRAM.

## The extras

| File | What it gives |
| --- | --- |
| `gba.h` | `gba_start`, `gba_keys`, `gba_pressed`, `gba_ticks`, `gba_random` |
| `hud.h` | words, numbers and your own sprites over the picture |
| `sound.h` | music and effects |

The engine does not depend on them. Replace any of them with your own.

## Using it with other libraries

Compile everything in `src/`, and add `include/`. The code uses the section names `.iwram` (code)
and `.sbss` (EWRAM), which devkitARM's linker script provides. `platform/` holds a small
start-up file and linker script for games that use nothing else. Give the assembler
`--defsym RL_PLANES_FROM=8` for a 1024 map with the default plan, 7 for 512 and 6 for 256; a higher
value saves IWRAM.

What the engine takes: video mode 4, background 2, DMA channel 0 (the sky), the background palette,
about 12 KB of IWRAM and 13.5 KB of EWRAM. The game-play helpers add 0.4 KB of IWRAM and
changeable ground 8 KB, only if a game calls them. Sprites, sound, timers and the other DMA channels
are yours. In mode 4, sprite tiles start at 512.

## The examples

### Flyover

| | Fly | Walk |
| --- | --- | --- |
| D-pad | turn, climb, dive | walk, turn |
| A | fire | fire |
| L / R | slower / faster | step sideways |
| B | hold with L / R: drawing distance | hold with up / down: look |
| SELECT | switch to walking | switch to flying |
| START | hide or show the read-out | same |

Golems that see you on foot come closer and throw rocks, and the music turns. Shots dig
craters, fell trees and break walls. LEFT counts the golems still standing. Left alone for ten seconds, the
demo plays itself.

### Five Fires

`examples/fivefires` is a small game from title to ending. Light five beacons on five
hilltops, each guarded by golems, and then face what wakes at the castle. The arrow leads
round the lakes to the nearest beacon.

| | On foot | Gliding |
| --- | --- | --- |
| D-pad | walk, swim, turn | turn; up / down: sink slower / faster |
| A | throw fire | throw fire |
| L / R | step sideways | |
| B | hold with up / down: look | sink faster |
| SELECT | at a lit beacon: ride its warm air | |
| START | map | map |

A lit beacon heals you, and you come back to the last one after a fall. Hearts lie along
the way and are on the map; fallen golems and shot balloons drop more. A red mark at the
edge of the screen means that something is coming from that side.

It shows how to use the engine for foes that notice, chase and throw, for a large opponent, for aiming help, for a map, and for changing the light as a game goes on.
`mkworld.py` makes its land and routes, `mkart.py` its pictures, `mksound.py` its sound.
