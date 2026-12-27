# Gameplay: judging, track results, playlog

> **To write a mod, use the headers and not this page:** `chusan/live.h`
> (judgements and score, examples 05 and 10), `chusan/scene.h` (screens,
> example 04) and `chusan/game.h` (change the score shown, the judgements or
> the gauge, restart the track: examples 08, 11 and 12). This page explains
> what is behind them, for advanced mods.

How the game scores a track, where the data lives, and how a mod reads it.
All RVAs below are **2.50** unless noted — they shift every build (the 2.47 →
2.50 delta was a constant `0xFCE0` on the serializer, but never rely on that).
Use `resolve_class_vtable` (version-independent) or the loader's exposed
events instead of hardcoding addresses.

## The two data sources (and which one to use)

| Source | Timing | Content | Access |
|---|---|---|---|
| **userPlaylog serializer** | credit end, all tracks in a batch | 57 fields, authoritative (what the server gets) | `on_track_ended` / `get_last_track_result` (loader hooks it for you) |
| Live judge counters | during gameplay | all judgements, FAST / LATE, score so far | `chusan/live.h`, see "Live counters" |

If you need the results once the credit is over: **use `on_track_ended` and
stop reading here.** If you need them during or right after a track, use
`live.h`.
The `TrackResult` struct in `modapi.h` already exposes the validated fields
(score, combo, judgments, rates, flags, track, rank, chain, character,
skill…). The rest of this document is for mods that need more.

## userPlaylog layout (57 fields, proven identical 2.45/2.47/2.50)

Extracted statically from the serializer's own code (`layout-diff` method:
the serializer does `lea reg, [esi+disp]` per field next to an imm32 field
name string; the map was validated 20/20 against live ground truth on 2.50
and proven byte-identical across builds). The loader resolves the serializer
by recipe at runtime — no per-version offsets needed for these fields.

```
orderId        +0x18   sortNumber   +0x1c   placeId       +0x20
playDate       +0x24   userPlayDate +0x3c   musicId       +0x54
level          +0x58   customId     +0x5c
playedUserId1/2/3       +0x60/+0x68/+0x70
playedUserName1/2/3     +0x78/+0x90/+0xa8   (strings)
playedMusicLevel1/2/3   +0xc0/+0xc2/+0xc4
playedCustom1/2/3       +0xc6/+0xc8/+0xca
track          +0xcc   score        +0xd0   rank          +0xd4
maxCombo       +0xd8   maxChain     +0xdc
rateTap/Hold/Slide/Air/Flick  +0xe0..+0xf0  (hundredths of %, can exceed 10000)
judgeGuilty    +0xf4   judgeAttack  +0xf8   judgeJustice  +0xfc
judgeCritical  +0x100  judgeHeaven  +0x104
eventId        +0x108  playerRating +0x10c
isNewRecord    +0x110  isFullCombo  +0x111  fullChainKind +0x112
isAllJustice   +0x114  isContinue   +0x115  isFreeToPlay  +0x116
characterId    +0x118  charaIllustId+0x11c  skillId       +0x120
playKind       +0x124  isClear      +0x126  skillLevel    +0x128
skillEffect    +0x12c  placeName    +0x130  commonId      +0x148
regionId       +0x14c  machineType  +0x150  ticketId      +0x154
monthPoint     +0x158  eventPoint   +0x15c
```

Judgment naming: `judgeHeaven` = JUSTICE CRITICAL, `judgeCritical` = JUSTICE,
`judgeJustice` = ... note the game's internal names are shifted vs. the UI
naming — cross-check against `TrackResult`'s documented fields before
assuming. `romVersion` has no struct read near it (sourced from a global) —
the only anomaly in the map.

Serializer VAs (only to find it in a disassembler — the loader finds it by
recipe): 2.50 = `0x009e8f60`, 2.47 = `0x009d9280`, 2.45 = `0x009d8f80`.

## Live judging (per-note)

Judging is per note: each note object owns its judge checkers
(`projView::JudgeTapChecker`, `JudgeAirChecker`; both vtables only hold a
destructor, the methods are not virtual). The timing classification itself
is one function, hooked through `chusan/gameplay.h`:

`judge(this, time, commit, out_a, out_b)` (2.50 `0x00C3BE50`, 2.47
`0x00C18450`) compares the time to the checker's windows and returns a
`chusan::gameplay::Judgement`:

| id | | id | |
|---|---|---|---|
| 0 | too early | 6 | critical |
| 1 | pending | 7 | late critical |
| 2 | early miss | 8 | late justice |
| 3 | early attack | 9 | late attack |
| 4 | early justice | 10 | late miss |
| 5 | early critical | 11 | late passed |

A 12-row table (12 bytes per row) gives each id a rank (`+0`, used to keep
the best result seen) and the two values copied to the outputs (`+5` byte,
`+8` dword).

**Hook**: `chusan::gameplay::judged_site(api, mod)` is the instruction where
the id is settled, in `edx`, before its row is read. Read `ctx.edx` to
observe, write it to replace the judgement. Ids 0 and 1 mean "nothing judged
yet": replacing them judges notes before they arrive.

Whether the air checker goes through the same function is not verified.

Other landmarks (2.50): `projView::NotesBase` ctor `0x00c3dd70`;
`projView::JudgeTimingManager` singleton (RTTI `0x01c73aa8`);
`projFumen::ProgJudgeDataList` (RTTI `0x01c73514`, unexplored).

String-anchor warning: every judge-related string (`judgeJustice`,
`isAllJustice`, …) resolves into the **serialization** region - end-of-track
record writers, not the live path.

## Live counters (during the track)

**Use `chusan/live.h`** (example 05). It gives the four judgements, FAST /
LATE, the score and the best score still possible, and places no hook. The
rest of this section explains how it works.

`playData + 0x18` is the counters object that the "all notes judged" test
reads (`trackEnded`, see "End of a track"). Layout on 2.47 and 2.50: a flag
byte (1 = a chart is loaded), then, at +4, 5 note types of **0x94 bytes** each.
`live.h` reads all these numbers from the game's code. In a note type:

| at | what |
|---|---|
| `+0` | number of notes of that type |
| `+0x2c + 4*k` | judgements of kind `k` |
| `+0x58 + 4*(k*3 + t)` | the same, for timing `t`: 1 = FAST, 2 = LATE |

| k | judgement |
|---|---|
| 0 | miss |
| 1 | attack |
| 2 | justice |
| 3 and 4 | justice critical (the game splits it in two: add them) |

Checked live on 2.50: on complete tracks, the sums over the 5 types were equal
to the game's final result (justice critical, justice, attack, miss, score).
The FAST total of the result screen is the sum of k = 1, 2 and 3 with t = 1.

The score, out of 1,010,000:
`(1010000 * justice critical + 1000000 * justice + 500000 * attack) / notes`,
rounded down.

The counters keep their values after the track, until the next one starts. To
know if a track is being played, use `scene::current()` and
`Reader::track_ended()`. These are totals: to see each judgement, hook
`judged_site`.

## Gauge

Every gauge change goes through the skill evaluation: it is given a
`chusan::gameplay::GaugeEvent` and returns **the gauge after the event** as a
double: `event.before` + the event's own delta (`event.own_delta`) + what the
skill's conditions add; or 0 with an "ended" flag when a condition ends the
track.

**Hook**: `chusan::gameplay::gauge_delta_site(api, mod)`, right after that
call: `[esp+4]` = the result (double, writable), `[esp+0x18]` = the event
pointer. The change made by the event is `result - event.before`.
`event.group` is the skill judge group 0..8 for a judged note.

**Note type**: the event does not carry it. The note object that reports the
judgement does: every note class shares one "report a judgement" method
(`note_report_site(api, mod)`, `ecx` = the note) which runs first, in the same call
chain. Hook its entry, compare `*ecx` with the vtables of the note classes
(`projView::TapNote`, `HoldNote`, `SlideNote`, `AirNote`, `AirHoldNote`,
`AirSlideNote`, `AirLadderNote`, `AirSolidNote`, `HeavenHoldNote`,
`FlickNote`, `CharaTapNote`, `MineNote`) and remember the type for the gauge
hook that follows.

## End of a track, restarting

`projGame::PlayMusic` is a state machine (`chusan/statemachine.h`); ids in
`chusan::gameplay::PlayMusicState`. The update of the playing state (15)
asks `trackEnded(playData)`: every note judged, or - in the modes that end on
their life - the life out, or a flag set when a skill / the track skip ended
the track. Yes sends the machine to the end sequence (16..18), then teardown
(19) and done (20); the result is committed after the teardown.

- Restart a track: request state 0 while in 15 (the machine leaves 15 and
  re-enters the track). To skip the intro waits, replace state 1 by 6 when it
  is about to be entered.
- Do not restart from 16..19: the end sequence's screen state stays (FAILED
  displayed, no animation the next time), and after 19 the restarted track
  ends at once with a score of 0.
- End a track at once: request 19.
- `find_playing_update` gives the hook point before the end test, on 2.47, 2.50
  and 2.55 (the code has two shapes: do not scan the patterns yourself). Other
  mods use it too: see [CODE.md](CODE.md#several-mods-on-the-same-code).

## Track-result upload struct (separate from userPlaylog)

`FUN_00881700` (2.50) serializes a **second**, 12-field result struct —
passed in from its sole caller `FUN_0089f680` (owner untraced). This is the
upload path, likely a snapshot copy rather than the live struct:

```
+0x00 scoreRank (enum)   +0x04 gameOver   +0x05 gameClear  +0x06 newRecord
+0x08 maxCombo           +0x0c fullCombo  +0x0d allJustice
+0x10 maxChain           +0x14 fullChain  +0x15 ajc
+0x18 missNum            +0x1c attackNum  +0x20 justiceNum
```

Rigid relations inside this struct: `attackNum = missNum + 4`,
`justiceNum = missNum + 8`, `maxCombo = missNum - 0x10`. Useful as a
consistency filter when value-scanning for the live counters.

## Screens: `projGame::Play`

**Use `chusan/scene.h`** (example 04). A whole credit is one state machine,
`projGame::Play`. Its state is the step of the credit:

| state | step | state | step |
|---|---|---|---|
| 0 | start of the next play | 8 | `PlayLinkedVerseSelect` |
| 1 | `PlayContinueBonus` | 9 | `PlayLinkedVerse` |
| 2 | `PlayTutorial` | 10 | `PlayNetBattle` |
| 3 | `PlayCourseSelect` | 11 | `PlayMusic` (the track) |
| 4 | `PlayMapSelect` | 12 | `PlayMusicResult` |
| 5 | `PlayTicketSelect` | 13 | `PlayTotalResult` |
| 6 | `PlaySelect` (song select) | 14 | `PlayUserBox` |
| 7 | `PlayCourseReady` | | |

**After 14, the two versions differ:**

| | state 15 | state 16 |
|---|---|---|
| 2.47 | `PlayGameOver` | - |
| 2.50 | `PlayMateGarden` (new) | `PlayGameOver` |

This is why a state number that is right on one version can be wrong on
another. `scene.h` reports every state from 15 up as `Scene::CreditEnd`.

Sources: the state functions and the order of the game's table of steps, in
both exes. States 4, 5, 6, 11 and 12 were also seen live on 2.50. The attract
screens are `projGame::Advertise`, and everything from the card to the credit
is `projGame::Entry`.

Each screen of song select, tickets, and so on also has its own state machine
(`projView::PlaySelectMusicObject::Impl`, ...), for mods that need more detail:
`statemachine::resolve` takes these names too.

`projView::scoreTally::ScoreTallyPartCalc` (vftable `0x0191388c`) is the
result-screen tally animation (6-state state machine) — result display, not
live counting.

## Open questions / not yet researched

- Which of the 5 note types of the live counters is which.
- Owner of the 12-field upload struct (caller of `FUN_0089f680`).
- `playedUserName1/2/3` string encoding/length.
- Enum numbering of `rank`, `playKind`, `fullChainKind`, `machineType`.
