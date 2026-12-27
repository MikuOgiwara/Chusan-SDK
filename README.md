# SDHD Mod SDK

Write mods for SDHD (`chusanApp.exe`) in C++, **without Ghidra, addresses
or byte patterns**. The SDK knows where things are in the game, on 2.47,
2.50 and 2.55. You call functions with clear names.

A mod is one DLL file in the game's `mods\` folder. This one makes the score
count down from 1,010,000:

```cpp
#include <chusan/game.h>

using namespace chusan;

static int ShowScore(const game::Score& score) { return score.maximum - score.lost; }

CHUSAN_MOD("my_mod") {      // runs once, when the game starts
    game::change_score(&ShowScore);
}
```

And this one shows the number of misses while you play:

```cpp
#include <chusan/draw.h>
#include <chusan/live.h>
#include <chusan/mod.h>

using namespace chusan;

static live::Reader g_live;

static void OnFrame(void* device, void*) {    // called for each frame
    live::Counts counts;
    if (!g_live.read(counts)) return;
    draw::Canvas canvas(device);
    if (canvas.ok()) canvas.text(20, 20, 40, draw::rgb(255, 255, 255), "MISS %d", counts.miss);
}

CHUSAN_MOD("miss_counter") {
    if (g_live.resolve(mod::api(), mod::name())) mod::api()->on_frame(&OnFrame, nullptr);
}
```

The mods need the loader, `mod_loader.dll`, at least as recent as the one of the
latest pack.

| repository | |
|---|---|
| [Chusan-Mods](https://github.com/MikuOgiwara/Chusan-Mods) | finished mods with their source, and the pack with the loader |
| [Chusan-Mod-Loader](https://github.com/MikuOgiwara/Chusan-Mod-Loader) | the loader |
| **Chusan-SDK** (here) | write your own mods |

## Start here

1. **[Getting started](docs/GETTING_STARTED.md)**: install the tools, then
   create, build and run your first mod. In short:

   ```
   new-mod.bat my_mod
   build.bat my_mod "D:\game\bin\mods"
   ```

2. **[Examples](examples/README.md)**: short mods, from "hello" to changing the
   rules of the game. Do them in order. None of them needs Ghidra.
3. **[Concepts](docs/CONCEPTS.md)**: part 1 explains the words you need
   (callback, frame, thread...).

**Something does not work?** [Troubleshooting](docs/TROUBLESHOOTING.md)

## I want to...

Everything in this table is ready to use.

| I want to... | use | example |
|---|---|---|
| write in the log | `mod::log` | 01 |
| get the results of the tracks when the credit ends | `on_track_ended` | 01 |
| have settings the player can change | `mod::setting` | 02 |
| use a hotkey | `mod::Key` | 02 |
| read my own files | `mod::folder` | 02 |
| draw text or boxes on the screen | `draw::Canvas` | 03 |
| know which screen the game is on, or when a track starts | `scene::follow` | 04 |
| get judgements, score, FAST / LATE **during** a track | `live::Reader` | 05 |
| replace a picture, a sound... | `register_asset_resolver` | 06 |
| change how long the score screen stays | `game::set_result_screen_time` | 07 |
| change the score shown during a track | `game::change_score` | 08 |
| change the volume of the music or the effects | `sound::Mixer` | 09 |
| turn off the cabinet's speaker equalizers (headphones) | `sound::Mixer` | 09 |
| do something at each new MISS, ATTACK, FAST... | `live::Changes` | 10 |
| change the judgements | `game::change_judgement` | 11 |
| change the gauge | `game::change_gauge` | 11 |
| restart the track | `game::restart_track` | 12 |
| change one sound channel (tap, slide, air...) | `chusan/sound.h` ([SOUND](docs/SOUND.md)) | |
| use the card reader | `chusan/aime.h` ([AIME](docs/AIME.md)) | |
| see what goes to and from the server | `on_network_*` ([NETWORK](docs/NETWORK.md)) | |
| draw in 3D, move the camera | `on_frame` + Direct3D 9 ([RENDERING](docs/RENDERING.md)) | |

**It is not in the table?** Then the SDK cannot do it yet. Ask for it: say what
you want to change, on which screen, and what should happen. Somebody has to
look for the place in the game once; after that, it becomes a function that
everyone can use. If you want to look for it yourself, that is the one thing
that needs Ghidra: [Adding something new](docs/WALKTHROUGH.md) (advanced).

## What works on which version

| | 2.47 | 2.50 | 2.55 |
|---|---|---|---|
| log, settings, hotkeys, files | yes | yes | yes |
| `on_frame`, `draw.h` | yes | yes | yes |
| `on_track_ended` (when the credit ends) | yes | yes | yes |
| `scene.h`, `live.h` | yes (1) | yes (1) | yes (1) |
| `game.h`, `gameplay.h`, `sound.h` | yes (1) | yes (1) | yes (1) |
| patterns, hooks, patches, class names, recipes | yes | yes | yes |
| `on_screen_entered`, `on_track_started` | yes | needs a recent loader (its log has a `status:` line) | same as 2.50 |
| `on_network_sent` | yes | no | no |
| readable `on_network_received` | yes | only when the game's encryption is off ([NETWORK](docs/NETWORK.md)) | same as 2.50 |
| `spawn_3d_object` | do not use it (2) | do not use it (2) | do not use it (2) |

(1) Checked on the exe of the three versions: every place is found. Most of the
methods come from mods that run in the game, but not all of these headers have
been used in it, and the **examples have not been run in the game yet**. Details: [examples](examples/README.md#what-was-tested).

(2) An old experiment, and nothing appears. Draw in `on_frame` instead.

On another version, a feature that cannot find its place in the game returns
`false` and writes why in the log. **Always check the result**: a mod must do
nothing rather than something wrong.

## What is in the SDK

| | |
|---|---|
| `new-mod.bat`, `build.bat` | create a mod, build a mod |
| `template/`, `cmake/` | what the two scripts use |
| `examples/` | the [examples](examples/README.md) |
| `include/chusan/` | the headers to include |
| `docs/` | the documentation |
| `tests/` | checks of the SDK itself, not needed to write a mod |

**Headers.** Most mods only need the first six. The others are for advanced
mods.

| header | what for |
|---|---|
| `mod.h` | **start with this one**: `CHUSAN_MOD`, log, settings, hotkeys, `find` / `hook` / `patch` |
| `draw.h` | text and boxes on the screen |
| `scene.h` | which screen the game is on |
| `live.h` | judgements and score during a track |
| `game.h` | **ready-made changes**: score shown, judgements, gauge, score screen time, restart |
| `sound.h` | volume of the music and effects, equalizers, sound channels |
| `aime.h` | the card reader |
| `gameplay.h` | the places behind `game.h`: judgement, gauge, end of a track |
| `statemachine.h` | follow or control any sequence of the game |
| `code.h` | read the game's code: patterns, calls, original bytes |
| `glue.h` | call the game's functions, `guarded` |
| `util.h` | class name of an object, `CHUSAN_HAS` (is the loader recent enough?) |
| `modapi.h` | the functions of the loader, which all of this uses |
| `classes.h`, `vtables.h` | the names of the game's classes, and the size of their vtables |

**Reference.** To look things up, not to read from start to end.

| document | what for |
|---|---|
| [API.md](docs/API.md) | each function of the loader |
| [MAKING_MODS.md](docs/MAKING_MODS.md) | the loader's functions explained, without `mod.h` |
| [CODE.md](docs/CODE.md) | finding code, where a hook can go, several mods together, state machines |
| [GAMEPLAY.md](docs/GAMEPLAY.md), [END_OF_TRACK.md](docs/END_OF_TRACK.md) | judgements, gauge, results, the end of a track |
| [RENDERING.md](docs/RENDERING.md), [RENDERING_PIPELINE.md](docs/RENDERING_PIPELINE.md) | Direct3D 9, the camera, the engine |
| [ASSETS.md](docs/ASSETS.md), [MUSIC_DB.md](docs/MUSIC_DB.md) | file formats, song data |
| [NETWORK.md](docs/NETWORK.md), [AIME.md](docs/AIME.md), [SOUND.md](docs/SOUND.md) | server, card reader, sound |
| [WALKTHROUGH.md](docs/WALKTHROUGH.md), [RTTI.md](docs/RTTI.md), [RECIPES.md](docs/RECIPES.md), [STATIC_ANALYSIS.md](docs/STATIC_ANALYSIS.md) | advanced: finding new places in the game |
| [CLASSES.md](docs/CLASSES.md), [CLASSES.txt](docs/CLASSES.txt), [VTABLES.txt](docs/VTABLES.txt) | the 4642 classes of the game (big files: use the search) |

## Five rules

1. **Never write an address or an offset in a mod.** They change with each
   version. Use the SDK's functions.
2. **Check every result.** When in doubt, write a line in the log and do
   nothing.
3. **Be fast in callbacks.** The game waits for you.
4. **Never open a file inside a file resolver.** It calls itself without end.
5. **Keep big arrays out of local variables.** The stack is small (1 MB): make
   them `static`.
