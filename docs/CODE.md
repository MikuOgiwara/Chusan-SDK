# Reading game code from a mod

> **Advanced: not needed to use the SDK's ready-made functions**
> (`game.h`, `live.h`, `scene.h`, `sound.h`). Read
> [WALKTHROUGH.md](WALKTHROUGH.md) first: it uses most of this page. Unknown words: [CONCEPTS.md](CONCEPTS.md). With `chusan/mod.h`,
> `mod::find`, `mod::hook` and `mod::patch` are the short versions of
> `scan_unique`, `install_mid_hook` and `code::patch`.

How a mod finds an address, an offset or a slot **from the game's own code**,
so it keeps working on the next build. Helpers: `chusan/code.h`,
`chusan/statemachine.h`.

## The method

1. Find the place once with a disassembler (docs/STATIC_ANALYSIS.md).
2. Write a byte pattern for it, with `??` over everything that moves between
   builds: `call` / `jmp` displacements, absolute addresses, struct offsets.
3. Require the pattern to match **exactly once**: `code::scan_unique`.
4. Read what you need out of the matched bytes: the target of a `call`
   (`code::call_target`), an absolute address or a struct offset
   (`code::u32` on the bytes), a vtable slot (displacement / 4).
5. Keep the parsing in a pure function (bytes in, struct out) and test it
   against bytes dumped from every supported executable. `code::match` works
   on a plain byte array for that.

A pattern that matches twice is not a signature: lengthen it. A site reached
through a `call` is best described by the caller's pattern + the call's
offset, because small functions (getters) are rarely unique by themselves.

## `chusan/code.h`

| function | use |
|---|---|
| `match(bytes, size, pattern)` | pure pattern check (unit tests, parsers) |
| `length(pattern)` | bytes a pattern covers |
| `u32(bytes)` | little-endian dword out of matched bytes |
| `read<T>(api, address)` / `write(api, address, value)` | typed `read_memory` / `write_memory` |
| `scan_unique(api, mod, pattern)` | absolute address of the only match, 0 if none or several |
| `read_original(api, address, out, size)` | the game's own bytes, from the exe on the disk: hooks and patches are not seen |
| `follow_jumps(api, address)` | through `jmp rel32` thunks (original bytes) |
| `call_target(api, call)` | target of a `call rel32`, thunks followed (original bytes) |
| `scan_unique_in(api, mod, pattern, start_rva, end_rva)` | same, only inside a range ("in this function") |
| `rva_to_file_offset(api, rva)` | what `apply_patch` wants |
| `patch(api, mod, label, address, bytes, size)` | verified in-place patch at an absolute address |

`scan_unique` costs two scans (about 16 ms each): do it at load, never per
frame.

## Where a mid-hook can go

`install_mid_hook(mod, rva, callback, user)` overwrites 5 bytes with a jump
and runs the instructions it covered from a copy. So the hooked address must
start a run of **at least 5 bytes of whole instructions with no relative
operand** (no `call rel32`, no `jmp` / `jcc`): those would compute a wrong
target once moved. Good candidates: `mov reg,[abs]` (6 bytes), `mov
reg,[esp+x]` + `lea` (4 + 3), `push` / `mov` prologues, `movss xmm,[esp+x]`
(6), `cmp byte [reg+disp32],imm` (7). A jump *into* the first hooked byte is
fine; a jump into the middle of the hooked bytes is not.

In the callback:

- `ctx.eax` .. `ctx.edi`, `ctx.ebp` are the registers at that instruction;
  writing them changes what the game continues with (loader of 2026-09-30 or
  later). That is how a result is replaced: hook right after it lands in a
  register.
- `ctx.esp` is the game's stack pointer at that instruction. The stack can be
  read **and written** through it with `read_memory` / `write_memory`:
  `[esp+N]` arguments, locals, a value about to be loaded. That is how a
  stack argument or a float about to be used is replaced. Writing `ctx.esp`
  itself does nothing.
- A mid-hook cannot skip code. To make the game not do something: change the
  value its next test reads (a flag, a register), give a function an
  argument it refuses, or - cleanest - hook the **function entry** with
  `install_inline_hook`: the replacement returns at once with the wanted
  value (mind the calling convention: `__thiscall` is written `__fastcall`
  with a dummy `edx`, and the replacement must pop the same arguments as the
  original), or calls `original_function` when it does not want to interfere.

## Several mods on the same code

Players use many mods together, so another mod may have hooked the code you
want. A hook replaces the first 5 bytes of its place with a jump. What this
changes for you:

**Finding the place.** `scan_pattern` reads the memory of the running game. If
the replaced bytes are in your pattern, it does not match any more.

- Put `??` on the bytes that others like to hook: the first 5 bytes of a
  function, and the places listed below. Keep enough of the rest to match
  exactly once.
- `gameplay::find_playing_update` is made this way.

**Reading the code you found.** Use `code::read_original`. It reads
`chusanApp.exe` on the disk, so it never sees the hooks and patches of other
mods. `code::call_target`, `code::follow_jumps` and `statemachine::resolve`
already work this way. (With `code::read` you could follow another mod's hook,
out of the game.)

**Placing your hook.**

| two hooks | result |
|---|---|
| at **exactly the same address** | works: both run, the last one placed runs first. Remove the last one first |
| at addresses **less than 5 bytes apart** | **crash**: the second one cuts the first one's jump. With long instructions, a hook can cover a few more bytes: leave 16 bytes |

So, if a place may already be used, hook its exact address, or move at least
16 bytes away. In a state machine, the thunks of the "enter" and "leave" slots
are next to each other: hook the real function (`layout.init_fn`) and not the
thunk.

Places that other mods may already use:

| place | what uses it |
|---|---|
| `find_playing_update`: `start` and `hook` | `game::enable_restart`, retry mods |
| the "enter a state" function of `projGame::PlayMusic` and `projGame::Play` (or its thunk) | retry, `scene.h`, `statemachine::trace` |
| `judged_site`, `gauge_delta_site`, `note_report_site` | `game::change_judgement`, `game::change_gauge` |

## Calling a game function safely

`chusan/glue.h` has `call_member` / `call_at` / `call_virtual`. They do not
guard: wrap them in `chusan::guarded` so a stale pointer costs the call, not
the game:

```cpp
int r = 0;
if (!chusan::guarded([&] { r = chusan::call_at<int>(fn, self, 1); })) return;
```

The lambda may capture by reference but must hold no object needing
destruction (MSVC C2712). Call from a hook that already runs on the thread
the game expects (a mid-hook, `on_frame`), not from a thread of your own.

## Logging and tracing

- `chusan::logf(api, mod, fmt, ...)` (`chusan/util.h`): printf-style `log`.
- `statemachine::trace(api, mod, "projGame::PowerOnTest")`: logs every state
  the machine enters (the tool that found the 41 s of waits in the boot).
- `rtti::class_name(api, vtable, buf, size)` (`chusan/util.h`): the C++ name
  of the class behind a vtable, e.g. of the object in `ctx.ecx`
  (`code::read<std::uint32_t>(api, ctx.ecx)` is its vtable).

## State machines (`chusan/statemachine.h`)

Every sequence of the game is an `earth::StateMachine<T>`: an object with a
current state id, a requested state id (-1 = none) and a table of `{enter,
update, leave}` functions per state. Each frame the machine's "apply" slot
does, when a state is requested: leave(state), state = requested, requested
= -1, enter(state); then the update of the current state runs.

`statemachine::resolve(api, "projGame::PlayMusic", layout)` finds the apply
slot by its shape among the vtable slots and reads from it the two field
offsets and the enter / leave slots. Then:

- `statemachine::state(api, layout, machine)`: where the sequence is;
- `statemachine::request(api, layout, machine, id)`: send it somewhere - the
  machine does the transition itself, leave and enter included. This is the
  clean way; calling the enter slot by hand skips the leave function;
- hook `layout.init_fn` (5 bytes of pushes, `ecx` = the machine) to see every
  state entered, or to replace the state about to be entered by writing the
  state field before the dispatcher reads it.

The machine pointer is `ecx` in any hook on one of its slots, `esi` or `ecx`
inside its state functions.

State ids are the game's own constants; the ones known for PlayMusic are in
`chusan/gameplay.h`.
