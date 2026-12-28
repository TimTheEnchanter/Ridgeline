# Helping out

Bug reports, questions and pictures of your games are all welcome as issues.

For a bug, please say which emulator or console you used, and attach the smallest `main.c`
that shows it.

## Changing the code

    make check      # the quick tests, about two minutes
    make test       # all of them, about 25 minutes

The first run fetches and builds mGBA, which the tests use to run ROMs without a window. That
needs `git`, `cmake` and a C compiler.

| Test | What it proves |
| --- | --- |
| `first` | the guide's code is the example's code, and every step can be played to the end |
| `project` | `rl_project` agrees with the drawn picture |
| `occlude` | hills hide objects exactly where a slow, separate calculation says |
| `play` | aiming, hits, sight and angles agree with floating point |
| `change` | changed ground looks the same as a map made that way |
| `sound` | drawing never disturbs the music |
| `game` | three automatic players finish Five Fires, and nobody gets stuck |
| `bench` | how long drawing takes, from 48 viewpoints |

A few rules:

- If you change the drawing code, run `tests/bench/run.py build/gbarun` before and after, and
  put both results in the pull request.
- If you change `docs/FIRST_GAME.md`, change `examples/first/steps` too. `make check` compares them.
- Only add art, music and code that you made or that has a licence allowing it, and say which.
