# Ridgeline design notes

How the engine works inside, what it costs, and why it is the way it is. Version 1.0.0, December 2026. To use it, see [the manual](MANUAL.md).

## Decisions

- Height-map terrain, not polygons or sectors.
- A reusable engine for others: small C API, no dependency on a framework.
- Balanced speed target of about 20 fps, with detail adjustable per game.
- C, with ARM assembly for the inner loops only.
- MIT licence, copyright James Parrott. The name Ridgeline stays.
- Objects drawn by the engine came second, ahead of a 240-column mode and changeable terrain.
- Game-play helpers and changeable terrain came third, together. The 240-column mode is dropped.
- Sound came fourth, as an example and not as part of the engine. It uses Maxmod.
- A complete small game came fifth, on foot and first person, to try the engine as its users would. Its difficulty was tuned with a player on a real GBA; keep it.
- The public release came sixth: a starter project, shared build rules, tools that need only a grey picture, a guide and a manual.

## How a frame is drawn

1. The screen is 120 columns of double-width pixels in mode 4. Video memory cannot take single-byte writes, so a two-pixel halfword is the natural unit.
2. Each column follows one ray over the map, near to far, starting at the bottom row. If the ground at a step is higher than the ray, pixels are drawn and the ray tilts up a row at a time until it clears the ground. No terrain pixel is drawn twice.
3. The ray advances by additions only. A step that draws nothing costs 14 cycles.
4. The view is cut into bands of 16 steps. Later bands take longer steps over smaller copies of the map, so detail falls off with distance.
5. Haze is baked into each band's colours by `mkmap.py`, so it is free at run time and costs ROM.
6. The sky is colour 0, changed every scanline by DMA 0. A column only erases what the older frame in that page drew above its new top.
7. Pitch moves the horizon. Roll moves it by a different amount in each column.

## How objects are drawn

1. `rl_add_objects` and `rl_add_scenery` keep whatever is ahead and between the sides of the view, in 256 lists by depth. That sorts them without comparing any. Scenery is stored in a 16x16 grid, so only cells in view are read.
2. `rl_show` walks the lists from near to far. It projects each object, drops those lost behind hills, and stops taking scenery once the column budget is spent. It then draws far to near.
3. The terrain renderer records, for each column, the first pixel above the ground at the end of every band. If the object's band does not raise that, or the picture ends above it, clipping is already known. Otherwise the ray is followed on, without drawing, to the object's own depth. That gives the same answer the renderer would.
4. Pictures are stored by column at full, half and quarter size, with the first and last solid row of each column. All objects share 63 colours, and `mkmap.py` works out a hazed set of them for each band.
5. A column drawn above the terrain lowers that column's recorded top, so the next frame in that page erases it.

## How the ground changes

1. The map is 32x32 blocks. A 1 KB table in IWRAM says which blocks have a copy in RAM. A copy holds that block's part of every plane, 3,840 bytes with the default plan.
2. `rl_shape` copies the blocks it needs, changes texels in the full-size plane, then works out the smaller planes again for just that area. Colours pass through the haze tables that `mkmap.py` writes.
3. Each frame, `find` works out which columns could sample a changed block, band by band. Only those use the band loop in `rl_changed_column.s`. It works in groups of eight samples and looks up the blocks of the first and last. If both are in the same block, the whole group is read at nearly full speed, from ROM or from the copy. Otherwise every sample is looked up.
4. None of this code is linked into a game that never calls `rl_set_changes`.

A crater of ordinary size (radius 7) takes about 150,000 to 250,000 cycles, once. That can cost one extra display frame.

## How sound shares the machine

- Maxmod mixes in the VBlank interrupt, 60 times a second, in the middle of whatever is being drawn. The handler runs on the main stack.
- The main program never calls Maxmod. Requests go through a small queue that the interrupt empties.
- It uses timer 0 and DMA 1, 2 and 3. Ridgeline uses DMA 0, and DMA 3 only in `rl_init`, so `rl_init` comes first.
- Mixing 8 music channels and up to 4 effects at 13 kHz takes 29,000 to 38,000 cycles a VBlank on average and 45,000 at worst, out of 280,896.
- IWRAM with everything on: engine 20.4 KB, sound 6.9 KB. The demo has 4.5 KB left for its stack.

## Map data

Each band points at a height plane followed directly by a colour plane, one byte per texel. The assembly has one copy of the band loop per plane size (64 to 1024) because the size is built into the shifts.

Default plan, near to far (step : level : haze percent): `1:0:0 1:0:0 2:0:0 2:1:4 4:1:10 4:1:18 8:2:32 8:2:50`. It reaches 480 texels and takes 3.75 MB for a 1024 map.

## Measured speed

Emulated in mGBA 0.10.5, 48 viewpoints per row, from `rl_render` to the end of `rl_show`. A display frame is 280,896 cycles, so 30 fps allows two and 20 fps allows three.

| View | Mean cycles | Worst cycles | Worst, in frames |
| --- | --- | --- | --- |
| Flying, 60 above ground, 8 bands | 419,229 | 490,407 | 1.75 |
| Flying, 6 bands | 322,134 | 369,381 | 1.32 |
| Walking, 9 above ground, 8 bands | 413,161 | 541,305 | 1.93 |
| Walking, 6 bands | 361,457 | 472,863 | 1.68 |
| Flying, forest to band 7 (default) | 676,681 | 773,511 | 2.75 |
| Walking, forest to band 7 (default) | 665,549 | 837,100 | 2.98 |
| Flying, forest to band 6 | 612,293 | 696,152 | 2.48 |
| Walking, forest to band 6 | 612,398 | 795,529 | 2.83 |
| Flying, default forest, ten craters ahead | 956,414 | 1,098,376 | 3.91 |
| Walking, default forest, ten craters ahead | 919,726 | 1,170,738 | 4.17 |

The forest is 2,600 trees and bushes over the whole map, with a budget of 180 columns. Ten craters in view cost about 250,000 to 280,000 cycles. No sound is playing in this table.

The demo has golems, shots, craters, music and effects running. Over ten-second stretches it ran at 18.0 to 19.5 fps playing itself, 14.4 to 18.1 fps on foot with the fire button held down, and 15.6 to 19.1 fps walking through the damage. It measures the time each frame leaves over and spends it on trees. These are emulator figures.

The slowest walking views leave a game very little of a 20 fps frame, so a game with much logic should lower the column budget or the drawing distance.

What an object costs: a few thousand cycles for a typical tree, mostly set-up and clipping for each column and not the pixels.

On a real GBA SP with a ChisFlash cart, `hwcheck.gba` gives, in thousand cycles, with mGBA's figure in brackets: flying 417 (414), walking 401 (398), forest 659 (653), craters 866 (860). Frame rate with music is 20.6 on both. The cart passes at the fastest reading speed, 2/1.

## Five Fires

A complete small game, `examples/fivefires`. What building it taught:

- **An arrow straight to the goal fails when lakes are in the way.** `mkworld.py` works out the shortest comfortable walk from every 8x8 texels to each beacon and the castle, and stores a direction and a length for each. That is 192 KB of ROM and one table look-up a frame.
- **Craters must have limits.** Holes go no deeper than 6 texels below the original ground, and the hilltops of the beacons cannot be damaged. Without that, a player could dig a cliff under the goal and get stuck below it.
- **The view must help on slopes.** On foot it tilts with the ground ahead, and centres a target that is near and ahead. Aiming help then does the rest.
- **Explosions close to the camera hide everything**, so they are drawn small within 36 texels and not at all within 14.
- **Test with a bad player too.** The first version passed with a bot that aims perfectly, but James found it hard: stuck on scenery, surrounded, too few pickups. A slow, clumsy bot then showed 4.3 falls a game. After the changes below it falls 0.8 times.
- **Walking slides.** Each frame tries the wanted direction and three to each side, and takes the one that makes most progress. Before, holding forward got nowhere at 4 in 100 places near beacons and 7 in 100 on shores; now at none.
- **Water is slow, not a wall.** Sliding still left players caught in coves, so the player can swim, at about 60% of walking speed. A shore met at a slant leads along it; one met head on leads into the water. The slowest tenth of shore walks went from 21 to 76 texels in three seconds. Foes stay on land.
- **The arrow works from anywhere**, open water included. `mkworld.py` follows it from every square and repairs places where neighbours point at each other.
- **Foes take turns.** One golem attacks at a time before the first fire and two after it. The others stand and wait. A red mark at the screen's edge shows an attacker out of view.
- **Trees in the way.** Scenery within 17 texels is not drawn (`rl_set_scenery_near`), and shots pass through trees when locked on a target.
- **Pickups.** 23 hearts lie along the routes and round the castle and grow again after 45 seconds. Every golem drops one.
- Memory: about 21.6 KB of IWRAM for code and data, 6.1 KB of variables; 158 KB of EWRAM; 4.6 MB of ROM.

Played by the test's bot in mGBA, frame rate averages 18.5 fps, 19 at the start and 17 in the last fight, with single seconds down to 12.

## The starter kit

- `ridgeline.mk` builds a game in any folder. It picks the plan and `PLANES_FROM` from the size of `height.png`, colours the land with `dress.py`, and rebuilds when a setting changes.
- Maps of 512 see 224 texels and take 0.9 MB. Maps of 256 see 112 and take 0.4 MB.
- New games convert pictures with `mkobjects.py --even`, which gives every picture the same say in the 63 shared colours and keeps rare ones, such as a ghost's eyes. The older examples do not use it, so that they stay as they were.
- The code in the guide is taken from `examples/first/steps`, which a test plays to the end. The numbers of the steps match the guide.
- No Nintendo logo is included. `romheader.py` gets it from `gbafix` or from a ROM that has it.
- Python 3.12 with numpy 1.26 and Python 3.13 with numpy 2.5 give the same ROMs, bit for bit.

## Tests

`make check` runs the quick ones and `make test` all of them, on `tests/gbarun`, which is built on mGBA.

- `tests/first` compares the guide with the example and plays each step with the buttons.

- `tests/game` lets a program play Five Fires through the buttons, following the arrow, over and over for 27 minutes of game time, and watches for stray memory accesses. It fails if fewer than two games are finished or one takes over 15 minutes. One style dodges, one never does, and one plays like a beginner. Last run: 23 games finished, 1:58 to 5:04 each in play time, with 0 to 2 falls; the bot knows what to do, so a person will take longer.
- `tests/game/walk.py` holds forward for three seconds from 600 places, water included, and measures how far the player gets.
- `tests/game/routes.py` follows the arrow from all 16,384 squares to each of the six goals.
- `tests/bench` times 48 viewpoints per setting.
- `tests/project` compares `rl_project` with the drawn skyline.
- `tests/change` makes 24 changes, bakes the result into a second map, and requires 60 scenes to match pixel for pixel. It also makes 400 craters with room for only 48 blocks and watches for stray memory accesses. An eviction bug was found this way and fixed.
- `tests/sound` plays both tunes with and without heavy drawing and compares the mixed sound in memory in every frame. All 7,600 match. It also measures mixing time and free stack.
- `tests/hwcheck.py` fills in the emulator's column of the hardware check.
- `tests/play` checks angles, facing, aiming, sight, traces and scenery removal against floating point.
- `tests/occlude` stands a solid block in 60 scenes and compares the pixels with a separate brute-force calculation, allowing about one and a half pixels at edges. It was checked by breaking the engine in three ways; it failed each time.

## Known limits

- Objects are flat pictures that always face the camera. Views from several sides need several pictures, chosen by the game.
- Distant trees at the edge of the budget can appear and disappear as the view changes.
- Hardware sprites placed with `rl_project` are in front of all terrain or behind all of it. Use objects where clipping matters.
- Drawing distance should stay under half the map, or repeats show.
- Trees and other scenery can be removed but not moved. Changed ground cannot be saved except by the game remembering what it did.
- `rl_trace` tests the ground once a step, so a ray can slip past the corner of a texel.
- Overhangs, caves and bridges are not possible in a plain height map.
- Roll is a shear, which looks right up to about 35 degrees.
- One map per view; no streaming between maps yet.

## Candidate next steps

- A much more complex game: saving, more than one map, and whatever else it turns out to need.
- A map editor, or a converter for real-world height data.
