# Your first game

In this guide you make a small game from nothing: an island to explore, eight stars to
find, and a ghost that wants you to stop. It takes an hour or so. You need to know a
little C, but nothing about the Game Boy Advance.

![The finished game](images/first-game.png)

The finished code of each step is in `examples/first/steps`, numbered as here, in case you get lost.

## What you need

**Windows:** the simplest way is Ubuntu inside Windows. Open PowerShell, run
`wsl --install`, restart, open *Ubuntu* from the Start menu, and follow the Linux line.

**Linux (Ubuntu 22.04 or newer, or Debian 12):**

    sudo apt install make gcc-arm-none-eabi libnewlib-arm-none-eabi python3-numpy python3-pil

**Mac**, with [Homebrew](https://brew.sh) (nobody has tried this yet; please say how it goes):

    brew install make
    brew install --cask gcc-arm-embedded
    pip3 install numpy pillow

and type `gmake` wherever this guide says `make`.

If you already have [devkitPro](https://devkitpro.org), its compiler is found by itself.

You also need an emulator to play the results. [mGBA](https://mgba.io) is a good one.

## Step 1: walk around

Get Ridgeline (`sudo apt install git` first if it asks for git), and start a project next
to it:

    git clone https://github.com/TimTheEnchanter/Ridgeline ridgeline
    cd ridgeline
    python3 tools/newgame.py ../starisle
    cd ../starisle
    make

If you download the ZIP file instead, rename the folder in it to `ridgeline`.

A few seconds later there is a `starisle.gba`. Open it in the emulator. The D-pad walks
and turns.

Every folder made this way has the same few files:

| File | What it is |
| --- | --- |
| `main.c` | the game |
| `art/height.png` | the land |
| `art/objects.txt` and the other pictures | the things that stand on it |
| `Makefile` | the game's name and a few settings |

Open `main.c`. The heart of any Ridgeline game is this loop:

<!-- step 1 -->
```c
    for (;;) {
        int ticks = gba_ticks();
        walk(gba_keys(), ticks);

        rl_render(&cam);                        /* the land */
        rl_add_scenery(&things_scenery);        /* the trees */
        rl_show();                              /* the finished picture */

        hud_begin();
        hud_centred(8, "WELCOME", HUD_WHITE);
        hud_end();
    }
```

`rl_render` draws the land as seen by the camera, `rl_add_scenery` picks out the trees in
view, and `rl_show` draws those and puts the picture on the screen. The player *is* the
camera: `walk` changes `cam`, and the view follows.

Three things to know about numbers:

- **Places** are measured in *texels*, the dots of `height.png`. x grows to the east and y
  to the south, as in the picture. They have a fraction, so a whole number is written
  `RL_FIX(256)`, and `>> 16` turns one back.
- **Directions** go from 0 to 65535 for a full turn. 0 is north and `0x4000` is east.
- **Time.** A picture takes about three screen frames to draw, but not always.
  `gba_ticks()` says how many have gone by. Multiply every movement by it, and the game
  runs at the same speed everywhere.

**Try it:** change the 3 in `if (keys & KEY_UP)    pace = 3;` to 6 and `make` again.

## Step 2: your own island

No code in this step. `art/height.png` is a grey picture seen from above: white is high,
black is low, and anything of brightness 30 or less is under water.

For a different island, give another number:

    python3 ../ridgeline/tools/island.py art/height.png --seed 7
    make

Or open `art/height.png` in any paint program and change it. Dig a lake, raise a mountain,
write your name in hills. Soft brushes make hills; hard ones make cliffs. Then `make`. The
grass, rock, snow, water, shadows and trees are worked out for you.

Keep the picture square, and 256, 512 or 1024 dots across. The world wraps round, so
what leaves on the right comes back on the left; sea all round hides that well. The
player starts in the middle.

In the `Makefile`, `SEA` sets the height of the water, `TREES` how many trees there are,
and `PLANT` which kinds. All settings are listed at the top of `ridgeline.mk`.

## Step 3: things to find

`art/objects.txt` lists every picture that can stand in the world, and how tall it is:

    star     star.png    6

The picture is an ordinary PNG with a see-through background, at most 96 dots each way.
After `make`, the C code knows it as `star`. So let there be stars. Put this above `walk`:

<!-- step 3 -->
```c
#define STARS 8
static rl_object stars[STARS];
static int found;

/* How far something is from the player, in texels. */
static int distance(const rl_object *o)
{
    int dx = rl_offset(cam.x, o->x) >> 16, dy = rl_offset(cam.y, o->y) >> 16;
    if (dx < 0) dx = -dx;
    if (dy < 0) dy = -dy;
    return dx > dy ? dx + dy / 2 : dy + dx / 2;
}

/* Puts something on dry, low ground, away from the player. */
static void hide(rl_object *o)
{
    do {
        o->x = RL_FIX(gba_random(LAND_SIZE));
        o->y = RL_FIX(gba_random(LAND_SIZE));
    } while (rl_height(o->x, o->y) < RL_FIX(SEA + 4) || rl_height(o->x, o->y) > RL_FIX(SEA + 40) || distance(o) < 60);
}

static void place_stars(void)
{
    for (int i = 0; i < STARS; i++) {
        stars[i].image = &star;
        stars[i].flags = RL_ON_GROUND;
        stars[i].height = RL_FIX(3);            /* they float a little */
        hide(&stars[i]);
    }
}

static void pick_up_stars(void)
{
    for (int i = 0; i < STARS; i++)
        if (stars[i].image && distance(&stars[i]) < 8) {
            stars[i].image = 0;                 /* no picture: it is gone */
            found++;
        }
}
```

An `rl_object` is a picture at a place. That is all there is to it: to move one, change its
`x` and `y`; to remove it, set its `image` to 0. `rl_offset` measures the short way round the
world, and `rl_height` says how high the ground is.

Then place them before the game starts, and look for them on every turn of the loop:

```c
    place_stars();
    gba_start();

    for (;;) {
        int ticks = gba_ticks();
        walk(gba_keys(), ticks);
        pick_up_stars();
```

They have to be drawn, too. Things that matter go in before the scenery, so that they are
never left out when a forest is in view. And the player wants to know the score:

```c
        rl_add_objects(stars, STARS);
        rl_add_scenery(&things_scenery);        /* the trees */
        rl_show();                              /* the finished picture */

        hud_begin();
        hud_text(8, 8, "STARS", HUD_WHITE);
        hud_number(44, 8, found, 1, HUD_GOLD);
        if (found == STARS) hud_centred(60, "YOU FOUND THEM ALL!", HUD_GOLD);
```

`make`, and go looking. Hills hide the stars properly, with no work from you.

**Try it:** draw something else to find. Save it over `art/star.png`.

## Step 4: something to run from

A ghost needs a place, a speed and a target. `rl_angle` gives the direction from one place to
another. Put this above `walk` too:

<!-- step 4 -->
```c
static rl_object hunter;
static int caught;

static void chase(int ticks)
{
    rl_u16 way = rl_angle(rl_offset(hunter.x, cam.x), rl_offset(hunter.y, cam.y));
    hunter.x += rl_sin(way) * ticks;            /* a third of your speed ... */
    hunter.y -= rl_cos(way) * ticks;
    hunter.x += rl_sin(way) * found * ticks / 4;        /* ... and faster with every star */
    hunter.y -= rl_cos(way) * found * ticks / 4;
    if (distance(&hunter) < 6) caught = 1;
}

static void new_game(void)
{
    cam.x = cam.y = RL_FIX(LAND_SIZE / 2);
    cam.height = rl_height(cam.x, cam.y) + EYES;
    found = caught = 0;
    place_stars();
    hunter.image = &ghost;
    hunter.flags = RL_ON_GROUND;
    hunter.height = RL_FIX(2);
    hide(&hunter);
}
```

`new_game` now does everything that starting involves, so `main` calls it in place of
`cam.height = ...` and `place_stars()`:

```c
    new_game();
    gba_start();

    for (;;) {
        int ticks = gba_ticks();
        if (caught || found == STARS) {
            if (gba_keys() & KEY_START) new_game();
        } else {
            walk(gba_keys(), ticks);
            pick_up_stars();
            chase(ticks);
        }
```

Draw the ghost beside the stars, and say what happened:

```c
        rl_add_objects(&hunter, 1);
/* ... */
        if (caught) hud_centred(60, "THE GHOST GOT YOU", HUD_RED);
        if (caught || found == STARS) hud_centred(76, "START: PLAY AGAIN", HUD_WHITE);
```

The ghost floats over anything and speeds up with every star. The last ones are a race.

## Step 5: fight back

Time to throw fire. `rl_aim` makes a line from the eyes through a dot on the screen, and
`rl_trace` follows it to the first thing it hits. If that is the ghost, it is stunned for five
seconds. If it is the ground, `rl_blast` blows a hole in it. A real one: you can fall into it,
and see and shoot through it.

<!-- step 5 -->
```c
/* Memory for the ground that changes: 40 blocks, in the GBA's large, slow part. */
static unsigned ground_memory[40 * 3840 / 4] __attribute__((section(".sbss")));

static void throw_fire(void)
{
    rl_ray ray;
    rl_hit hit;
    rl_aim(120, 80, &ray);                      /* through the middle of the screen */
    switch (rl_trace(&ray, 200, &hunter, 1, &things_scenery, &hit)) {
    case RL_HIT_OBJECT:
        stunned = 300;                          /* five seconds */
        break;
    case RL_HIT_GROUND:
    case RL_HIT_SCENERY:
        rl_blast(hit.x, hit.y, hit.height, 5, SEA + 1);
        break;
    }
}
```

A stunned ghost stands still, so `chase` begins differently, and needs `stunned` above it:

```c
static int stunned;

static void chase(int ticks)
{
    rl_u16 way = rl_angle(rl_offset(hunter.x, cam.x), rl_offset(hunter.y, cam.y));
    if (stunned > 0) {
        stunned -= ticks;
        return;
    }
```

In `new_game`, mend the ground and wake the ghost:

```c
    found = caught = stunned = 0;
    rl_restore_ground();
```

In `main`, hand over the memory once, after `rl_set_map`:

```c
    rl_set_changes(ground_memory, sizeof ground_memory);
```

Then ask for a fresh press of A, because `gba_keys` would throw fire all the time it is held:

```c
        unsigned pressed = gba_pressed();
/* ... */
            if (pressed & KEY_A) throw_fire();
/* ... */
        else hud_text(117, 76, "+", stunned > 0 ? HUD_GREEN : HUD_WHITE);
```

That last line is the cross to aim with. It follows the line that says START: PLAY AGAIN, so
it only shows during play.

## Step 6: sound

Music and effects live in a *sound bank*. Making your own takes one more tool, so borrow the one from
Five Fires for now. Add this line to your `Makefile`, above the `include`:

    SOUNDBANK := $(RIDGELINE)/examples/fivefires/sound/soundbank.bin

The game can then use it:

<!-- step 6 -->
```c
#include "sound.h"          /* playing sounds */
#include "soundbank.h"      /* the names of the sounds */
/* ... */
    sound_init();
    sound_music(MOD_EXPLORE);
```

and play an effect wherever something happens: a star found, a ghost too close, fire. The
numbers are loudness and left-to-right, both 0 to 255, and pitch, where 1024 is normal.
`sound_play_at` works out the first two from where a thing is.

```c
            sound_play(SFX_HEAL, 200, 128, 1024);
/* ... */
    sound_play(SFX_FIRE, 180, 128, 1024);
/* ... */
        sound_play_at(SFX_BLAST, hit.x, hit.y, 220, &cam);
```

[The manual](MANUAL.md#sound) tells how to make a bank of your own.

## Step 7: onto a real Game Boy Advance

The ROM works on the real thing. `docs/HARDWARE.md` has the steps for flash cartridges, and
says what to do about the header that a console checks before it starts a game.

## Where to go from here

- [The manual](MANUAL.md) covers everything else: animation, buildings, seeing and hiding,
  drawing distance, and what costs time.
- `include/ridgeline.h` explains every function.
- `examples/fivefires` is a whole game with fights, a map and an ending. Take what you like
  from it; the licence says you may.
- `examples/flyover` is about flying, and banking in the turns.
