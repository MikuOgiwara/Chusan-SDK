# End of a track: sequence, banners, voice

What is established (checked live on 2.50 unless noted) and what is not. Do
not build on a line marked *open* without checking it on your build.

## The state sequence

`projGame::PlayMusic` is a state machine (`chusan/statemachine.h`; ids in
`chusan::gameplay::PlayMusicState`, rules for restarting in `GAMEPLAY.md`,
"End of a track, restarting").

| state | what |
|---|---|
| 15 | playing; its update asks `trackEnded(playData)` every frame |
| 16, 17, 18 | end sequence |
| 19 | teardown; the result is committed after it |
| 20 | done |

Observed: a track that ends on a miss (skill / track skip) leaves 15 for 17,
then 18, 19, 20.

*Open*:
- which of 16 / 17 / 18 plays the FULL COMBO, ALL JUSTICE, AJC, FAILED and
  CLEAR banner;
- what chooses between 16 and 17: the update of the playing state ends in
  `mov [esi+0x14], 0x10` or `0x11` (`esi` = the machine, `+0x14` = the
  requested state), decided by a getter on `[esi+0x5f8]`.

## Banner and voice

*Open*: the files, the layout (`.srd`) and the sprites that make the full
combo banner, the flag the game reads to choose it, and the sound cue /
channel of the FULL COMBO voice (`SOUND.md` has no voice channel).

## How to find them

`STATIC_ANALYSIS.md`, "A 'how do I find X' session": trace the assets with
`set_asset_trace_logging(true)` around the end of a full combo and a normal
clear, diff the two lists, and log the state-enter dispatcher
(`statemachine::trace(api, mod, "projGame::PlayMusic")`) to put the assets
on a state. Update this page with the result and the build it was checked on.
