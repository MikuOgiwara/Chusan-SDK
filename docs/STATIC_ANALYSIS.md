# Finding code statically

> Advanced. Read [WALKTHROUGH.md](WALKTHROUGH.md) first. This page has more
> ways to find a place in the game, for when the simple ones are not enough.

How to locate functions and data in `chusanApp.exe` with nothing but the
file bytes and a disassembler library (we use Python + capstone for
one-off analysis; the same techniques are what the loader's recipes automate
and what the runtime `scan_pattern` mirrors in memory).

This doc exists because these techniques were re-derived the hard way
several times. Read it before writing another one-off analysis script.

## Golden rules

- **RVA vs VA vs file offset.** PE section headers store RVAs. Code
  operands (call targets, string references) store absolute VAs =
  `ImageBase + RVA` (ImageBase is `0x400000` for every chusanApp build).
  File offsets need the section table mapping (`raw = RVA - section_VA +
  section_raw`). Mixing these up is the #1 silent failure: searching for
  an RVA as an operand finds nothing and looks like "no xref exists".
- **Functions are usually reached indirectly.** This codebase wraps nearly
  every interesting function in a 5-byte `E9 rel32` thunk, and cross-module
  calls go through those thunks. A function with zero direct `E8` callers
  is normal - look for the thunk, then callers of the thunk.
- **Some tables are built at runtime.** If a thunk/stub has zero static
  references anywhere in the file, the dispatch site computes the target
  (e.g. `thunk_table_base + index*5`). Don't conclude "never called" from
  missing xrefs - confirm dynamically (see "Runtime anchors" below).
- **The binary documents itself.** Most `libs/` sources carry MSVC assert
  strings with full `__thiscall` signatures
  (`"bool __thiscall amdaemon::ctrl::AimeCtrl::start(unsigned int,...)"`),
  each referenced exactly once, inside its own function. Searching for
  `"ClassName::methodName("` is the fastest function locator we have - no
  chain chasing at all. The assert sits at function entry when it checks
  arguments, mid-function when it guards a branch (then a `55 8B EC`
  backscan finds no prologue - match the function's actual prologue shape
  instead, e.g. `51 6A 00 8D 4C 24 ?? E8`).

## RTTI chain: class name -> ctor (no addresses)

When a class has RTTI (`resolve_class_vtable` finds its vtable at runtime),
the same walk works statically and ports across versions:

1. Find the mangled name string (`.?AVAimeAccess@projSys@@\0`) in `.rdata`.
2. Type descriptor = name - 8. Find imm32 references to it **in all
   sections** (the complete object locator lives in `.rdata`, so an
   executable-only scan misses it) -> the COL+0xC field.
3. COL = ref - 0xC. Find imm32 references to the COL -> a vtable's `[-1]`
   slot; vtable = ref + 4.
4. Find imm32 references to the vtable in `.text` -> the ctor (first ref),
   dtor and deleting dtor writing the vtable into the object.

This is how `system_ctor` / `aime_access_offset_insn` resolve; the recipe
engine automates it (`xrefs_to` with `"scope": "all"`).

## Extracting constants from located code

Once a recipe lands on an *instruction* (not a function), read its imm32
operand to recover a constant: `system_instance_insn` points at
`mov [slot], eax` (imm32 at +1 = the System singleton slot VA),
`aime_access_offset_insn` at `add ecx, 0xA8` (imm32 at +2 = the member
offset). This keeps version-varying constants out of the SDK headers -
the recipe finds the instruction, the caller reads the operand.

## The standard recipe: string anchor -> function

Best entry point when the target code touches a unique string (schema
keys like `"judgeHeaven"` / `"attackNum"` are ideal - serializer field
names are unique and referenced exactly once):

1. `data.find(b"judgeHeaven\0")` -> file offset of the string. Confirm
   uniqueness (keep searching; a second hit may belong to a different
   table).
2. Map to absolute VA: `ImageBase + section_RVA + (file_off - section_raw)`.
3. Search `.text` (or the whole file) for the 4 little-endian bytes of
   that VA. Each hit is an instruction operand referencing the string.
4. From the xref, find the function start: scan backwards for the SEH
   prologue `55 8B EC 6A FF 68 ?? ?? ?? ?? 64 A1 00 00 00 00` (window of
   a few KB - one known serializer has its anchor xref ~0x885 bytes in).
5. Confirm the function with a longer pattern at its start, checked in every
   version you have.

## Chasing call chains

- **Callers of a function**: scan `.text` for `E8 rel32` where
  `site + 5 + rel32 == target_RVA`. Zero hits => look for a thunk: same
  scan with `E9 rel32`; then scan for `E8` callers of each thunk.
- **Dispatch tables / vtables**: search the whole file for the 4 LE bytes
  of the target's absolute VA. Vtables live in `.rdata`, flat dispatch
  arrays in `.data`. Both are findable this way *if* they're static.
- **Runtime-built tables**: when nothing references the target, give up
  static and anchor at runtime instead (below).

## Runtime anchors (when static analysis dead-ends)

The mod loader turns runtime behavior into static addresses:

- **Return-address capture**: a mid-hook at a function's entry can read
  `[esp]` - the return address into the caller. One live run replaces
  hours of static call-chain guessing (this is how the credit-end
  orchestrator of the UpsertUserAll upload was located after the dispatch
  table proved runtime-built).
- **Register capture**: `RegisterContext` at a mid-hook gives
  `ecx` (`this` for `__thiscall`), stack args at `[esp+4]`, `[esp+8]`...,
  and `ebp`-relative locals once past the prologue.
- **In-flight data reads**: with `read_memory`, any structure reachable
  from a hooked function's frame/registers is inspectable live (e.g. the
  request payload std::string at `[ebp-0x28]` in the upload function -
  layout locked by the same AOB signature that located the function).

## A "how do I find X" session

For a behaviour you can trigger in game (a banner, a sound, a screen):

1. **Find the state machine.** Sequences are `earth::StateMachine<T>`; log
   the states with `statemachine::trace(api, mod, "projGame::Xxx")`
   (`CODE.md`). Play, and note which state id appears when X happens. The constructor of the
   class fills the table of `{enter, update, leave}` functions.
2. **Trace the assets.** `set_asset_trace_logging(true)` just before the
   event and `false` after: the log lists every file the game opens. Do it
   once with X and once without, and diff the lists.
3. **Diff the data.** Dump the relevant structure (`playData`, a screen
   object) with `read_memory` at the same point of two outcomes; fields that
   differ are the flags the game branches on.
4. **Turn it into a signature** (golden rules above) and write it down in the
   doc of the area, with the build it was checked on.

## Verifying a candidate across builds

A finding is only useful if it ports. For any code location, extract an
AOB signature: take the bytes at/around the site, wildcard every
operand that is a rel32 call/jump displacement or an absolute in-image
pointer (those shift between versions), and require a unique match in
every known exe, as in [WALKTHROUGH.md](WALKTHROUGH.md), part 1, steps 3 and 4.

## Useful with this page

- [RECIPES.md](RECIPES.md): the places the loader already knows how to find.
- [RTTI.md](RTTI.md): finding classes and their functions by name.
- `tests/exe_test.cpp`: how the SDK checks its own patterns on an exe without
  starting the game. Add a check for your own place there, and run it on each
  version you have.
