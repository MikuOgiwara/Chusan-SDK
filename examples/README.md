# Examples

Each example is one `main.cpp`, short and commented, that does one thing. Do
them in order.

**01 to 12 need no Ghidra, no address and no byte pattern**: they only call
functions of the SDK.

| # | folder | what it does in the game | what you learn |
|---|---|---|---|
| 01 | [hello_mod](hello_mod/main.cpp) | the result of each track in the log, when the credit ends | the shape of a mod, the log, a callback |
| 02 | [02_settings](02_settings/main.cpp) | F6 writes a message you can change | settings, a hotkey, a file of your own |
| 03 | [03_draw_text](03_draw_text/main.cpp) | a panel with the time and the frame rate | drawing on the screen |
| 04 | [04_scenes](04_scenes/main.cpp) | shows the name of the current screen | knowing where the game is |
| 05 | [05_live_counters](05_live_counters/main.cpp) | judgements, FAST / LATE and score while you play | live data |
| 06 | [06_replace_file](06_replace_file/main.cpp) | uses your pictures instead of the game's | replacing files |
| 07 | [07_result_time](07_result_time/main.cpp) | the score screen stays 60 seconds | changing a time |
| 08 | [08_score_display](08_score_display/main.cpp) | the score counts down from 1,010,000 | changing what is shown |
| 09 | [09_music_volume](09_music_volume/main.cpp) | F7 mutes the music | changing the sound |
| 10 | [10_miss_alert](10_miss_alert/main.cpp) | a big "MISS!" at each miss | reacting when something happens |
| 11 | [11_hard_mode](11_hard_mode/main.cpp) | ATTACK becomes MISS, the gauge goes down faster | changing the rules (read its warning) |
| 12 | [12_restart_key](12_restart_key/main.cpp) | F8 restarts the track | controlling the game |

## Try one

From the `sdk` folder, with the game closed:

```
build.bat examples\03_draw_text "D:\game\bin\mods"
```

Remove the second part to build without copying. `build.bat examples` builds
them all, in `examples\build\`.

Try one or two at a time, and remove their DLLs when you are done. Some share a
hotkey (F6) or draw in the same corner. If you already use a mod that changes
the same thing, remove it while you try.

## What was tested

- Every example builds without a warning.
- Every function they use finds its place on 2.47, 2.50 and 2.55
  (`tests/exe_test.cpp`).
- The drawing was checked on a real Direct3D 9 device outside the game
  (`tests/draw_test.cpp`).
- The methods behind 05, 07, 08, 09, 11 and 12 come from mods whose places are
  found and used in the game on 2.50. In 12, the request is made at a
  slightly different moment than in the original mod.
- **These examples themselves have not been run in the game yet.** For 04, it
  is also the first use of the attract and login part of `scene.h`.
