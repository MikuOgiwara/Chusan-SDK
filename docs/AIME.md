# AIME — card reader control from a mod

`chusan/aime.h` wraps the game's own card-reader facade
(`projSys::AimeAccess`, embedded in the `projSys::System` singleton) so a mod
can run a scan outside the login flow — e.g. start reading when a song
begins, poll during gameplay, stop at the result screen.

Everything goes through the game's own functions (resolved per build via
recipes — see [RECIPES.md](RECIPES.md)), so state stays consistent with what
the login flow expects: `stop_scan` is literally the same cleanup the game
runs when leaving the "wait for card" state.

## API

```cpp
#include <chusan/aime.h>

chusan::aime::available(api)     // reader wrapper resolved and singleton up
chusan::aime::start_scan(api)    // login's own request, beginScan(1,1,1);
                                 // -> false while the reader is busy
chusan::aime::begin_scan(api, mode, f1, f2) // raw form, other modes
chusan::aime::rescan(api)        // restart while a confirm is still pending
chusan::aime::is_scanning(api)   // a read is in flight
chusan::aime::confirm(api)       // 0 = nothing, != 0 = card detected
chusan::aime::card_detected(api) // confirm() != 0 - do not poll every frame
chusan::aime::login_flag(api)    // AimeAccess+0x54 byte, memory read only
chusan::aime::card_detected_like_login(api) // login's decision, poll-safe
chusan::aime::stop_scan(api)     // always call when done
```

## Which function does what (2.50 VAs)

The AimeAccess layer has two similarly-shaped entry points; confusing them
is what made earlier builds fail:

- `AimeAccess::beginScan(mode, flag1, flag2)` (VA `0x7EE9D0`, recipe
  `aime_begin_scan`) — **the real scan request**. The login flow calls it
  with `(1,1,1)` when entering `State_WaitAimeInLoop`. `mode` lands in
  `AimeAccess+0x50` and selects the `AimeCommand` the internal command
  machine sends to `AimeCtrl::start` (1 -> command 1, 0 -> command 0);
  `flag1`/`flag2` land at `+0x51`/`+0x52`. Returns `false` when the client
  busy flag is set.
- `AimeAccess::rescan()` (VA `0x7ED740`, recipe `aime_start_scan`, kept for
  compatibility) — a **restart** helper: it only acts when
  `AimeCtrl::getConfirm(unit)` is still pending, accepts it, then re-posts
  the scan command. With no pending confirm it returns `false` without
  doing anything — it cannot start a fresh read.

Internally, `beginScan` posts a command to AimeAccess's per-frame state
machine (commands 4 -> 5 -> 6); the command-6 handler (VA `0x7EF0C0`) is
the **only** call site of `amdaemon::ctrl::AimeCtrl::start` in the whole
binary, and it passes `unit = 0`, `command = (AimeAccess+0x50 == 1) ? 1 : 0`.

## The AimeCtrl::start trap

`AimeCtrl::start(unit, AimeCommand)` (VA `0x5A7F80`) validates
`command <= 1` — `AimeCommand` has exactly two values. Passing anything
else (e.g. the AimeAccess-level command number 8) hits the debug
assertion and takes the reader down for the session. `start` already
calls `canStart(unit)` (VA `0x5A7E70`, recipe `aime_ctrl_can_start`)
internally and returns `false` when the reader is busy, so there is no
separate "rearm" call to replicate: the whole login sequence is just
`beginScan(1,1,1)` -> poll `confirm()` -> `stop_scan`.

## Rules of use

- **Never call from `ModOnLoad`.** The System singleton is created during
  game boot; `instance()` returns `nullptr` until then (and retries on the
  next call). First use must be from gameplay (frame callback, screen/track
  event, hook).
- `start_scan` is not a force: it returns `false` when the reader is busy.
  If you need a clean slate, `stop_scan` first, then start.
- **Always `stop_scan` when you're done.** The next login must find the
  reader in the exact state the game would have left it — that is the one
  hard requirement for not breaking card login.
- The card *identifier* is not exposed at this level yet; use
  `aime_ctrl_get_access_code` (IPC level, needs the AimeCtrl instance) if you
  need it.

## Typical pattern

```cpp
void on_track_start(void*) {
    chusan::aime::start_scan(api);
}

void on_frame(void*, void*) {                       // game thread
    if (chusan::aime::card_detected_like_login(api)) {
        chusan::aime::stop_scan(api);
        // react
    }
}

void on_track_end(void*) {
    chusan::aime::stop_scan(api);
}
```

### The polling trap

Calling `confirm()` / `is_scanning()` every frame while a read is in flight
ends the read after ~2 s, and the card is never seen (measured on Mate 2.50,
segatools emulation: 0 detections over many reads with the key held). The
login screen never does that: its update (`projGame::Entry` WaitAimeInLoop,
0xDF0BF0) first reads the byte at `AimeAccess+0x54` and returns while it is
not 1; only then it checks `isScanning()` (0 means the card path) and
`getConfirm()`. `card_detected_like_login` reproduces that exactly —
validated live: card seen ~0.9 s after the key, 3/3 in one run.

Also avoid a clean-slate `stop_scan` right before `start_scan`: it makes
`beginScan` take an internal `stopScan` branch login never takes.
`AimeAccess+0x00` is the vtable pointer, not a flag.

The flag offset is not hardcoded: `login_flag_offset()` reads the `add
ebx,<imm8>` immediate from login's own code by signature (unique on 2.47
and 2.50, 0x54 on both) and only falls back to `kLoginFlagOffset` when the
signature is missing.

## Validating a scan visually

- A successful `start_scan` makes the reader LED blink (~5 s window driven by
  the game's own state machine). Under segatools emulation, holding Enter
  produces a detection.
- `confirm()` flips to != 0; `stop_scan` turns the LED off.
- No popup, no login-flow trigger; the next credit's login must behave
  exactly as usual.
