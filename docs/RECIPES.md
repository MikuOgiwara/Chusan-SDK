# Recipes — the loader's version-independent address database

`ModAPI::resolve_recipe(name)` returns the absolute runtime address a recipe
resolved to on the running build (0 = unknown/unresolved). Recipes are
resolved at loader startup, from a list inside `mod_loader.dll`, against the
game exe, and cached in
`mods\mod_loader_recipes.cache` per build. A recipe that fails any step
simply resolves to 0 — the loader never crashes on a mismatch.

How recipes stay version-independent, i.e. which anchor each one uses:

- **Debug signature strings**: the binary embeds MSVC assert strings with
  full `__thiscall` signatures (e.g. `"bool __thiscall
  amdaemon::ctrl::AimeCtrl::start(...)"`), each referenced from exactly one
  place in `.text`. Find the string, follow the imm32 reference, backscan to
  the function start. Most stable anchor available.
- **RTTI chain**: class name string → type descriptor → complete object
  locator → vtable → first constructor reference. Used for ctors and
  instance-discovery chains.
- **Wildcard AOB** (`find_code`): unique byte pattern with wildcarded call
  targets, verified unique on every validated version.

## Save / playlog chain

| Recipe | Points at | Notes |
|---|---|---|
| `track_result_serializer` | function | Settings/save-chain serializer (NOT per-track results). |
| `end_of_track_hook` | call site | Kept for reference; not the real end-of-track. |
| `playlog_serializer` | function | userPlaylog serializer, called per track while building UpsertUserAll. Loader's end-of-track data source. |

## Card reader — game level (`projSys::AimeAccess`)

`AimeAccess` is embedded in the `projSys::System` singleton. Get the instance
with the two `*_insn` recipes below (or just use `chusan/aime.h`, which does
it for you).

| Recipe | Points at | Notes |
|---|---|---|
| `system_ctor` | function | `projSys::System` ctor (RTTI chain). |
| `system_instance_insn` | instruction | `mov [slot], eax` storing the System singleton; imm32 at +1 = slot VA. |
| `aime_access_offset_insn` | instruction | `add ecx, offset` inside the System ctor; imm32 at +2 = AimeAccess offset within System (0xA8 on 2.47/2.50). |
| `aime_begin_scan` | function | `AimeAccess::beginScan(mode, flag1, flag2) -> bool`. The real scan request; login calls it with (1,1,1). mode selects the AimeCommand (1 -> cmd 1, 0 -> cmd 0). |
| `aime_start_scan` | function | `AimeAccess::rescan() -> bool`. Restart only: acts solely while a confirm is still pending, then re-posts the scan command. Cannot start a fresh read — use `aime_begin_scan`. |
| `aime_stop_scan` | function | `AimeAccess::stopScan()`. Aborts and resets the reader; same cleanup login runs on exit. |
| `aime_is_scanning` | function | `AimeAccess::isScanning() -> bool`. A reader command is in flight. |
| `aime_get_confirm` | function | `AimeAccess::getConfirm() -> int`. 0 = no card; != 0 = card detected. Debug-string anchored. |

## Card reader — IPC level (`amdaemon::ctrl::AimeCtrl`)

Lower level, all debug-string anchored. `this` = AimeCtrl instance (no SDK
helper for instance discovery yet); first arg = reader unit index (0).

| Recipe | Signature |
|---|---|
| `aime_ctrl_start` | `bool start(unsigned int unit, AimeCommand cmd)` — cmd must be 0 or 1, anything else asserts |
| `aime_ctrl_cancel` | `bool cancel(unsigned int unit)` |
| `aime_ctrl_can_start` | `bool canStart(unsigned int unit) const` — readiness check `start` runs internally |
| `aime_ctrl_valid_result` | `bool validResult(unsigned int unit) const` |
| `aime_ctrl_get_access_code` | `const AccessCode& getAccessCode(unsigned int unit) const` |
| `aime_ctrl_set_led_status` | `bool setLedStatus(unsigned int unit, AimeLedStatus status)` |
| `aime_ctrl_is_busy` | `bool isBusy(unsigned int unit) const` |

## Play, score and sound

Use the helpers, not the names. When a new version of the game moves these
places, **a new loader repairs the mods already built**.

| Recipe | Helper |
|---|---|
| `playing_update`, `playing_update_hook`, `play_data_holder`, `play_data`, `is_versus`, `ends_on_timer` (0 on 2.47 / 2.50), `track_ended` | `gameplay::find_playing_update` |
| `track_sync_offset`, `track_life_mode_1` .. `3` (offsets) | `gameplay::find_track_modes` |
| `note_judged`, `gauge_delta`, `note_report` | `gameplay::judged_site`, `gauge_delta_site`, `note_report_site` |
| `count_timing` | `live::Reader` |
| `score_board_set`, `score_board_set_return`, `score_loss_tracker`, `score_loss`, `score_maximum` (a value) | `game::change_score` |
| `result_time_1`, `result_time_2` | `game::set_result_screen_time` |
| `sound_channel_count`, `sound_channel_object`, `sound_set_volume`, `sound_set_volume_load`, `sound_set_paused`, `sound_stop`, `sound_stop_all` | `sound::resolve` |
| `bus_set_volume`, `bus_get_volume`, `bus_effect_bypass` | `sound::Mixer` |

These need a loader whose log has a `status:` line. With an older one the helpers
return 0 or `false`, and the log names what is missing.

## Adding a recipe

Only the people who build the loader can add one, because the recipes are
inside it. A mod does not need a recipe: `mod::find` with a pattern does the
same job.
