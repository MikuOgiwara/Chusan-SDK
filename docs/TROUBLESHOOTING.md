# Troubleshooting

Find your problem, read the log, do what it says. Start with the log: the
answer is almost always there.

## Where is the log?

In the game's `mods\` folder. There are two possible names, chosen by
`latest_log` in the `[logging]` section of `modLoaderConfig.ini`:

| `latest_log` | file |
|---|---|
| `1` | `latest.log`, started again at each launch |
| `0` | `mod_loader.log`; the one before is kept as `mod_loader.prev.log` |


- If both files are there, look at their dates: only one is used.
- If there is no log, check that `mod_loader_log=1` in the same section. If it
  is, the loader is not installed correctly.
- Copy the log before you start the game again, or you will lose it.

The time in the log can jump by several hours when the game switches to Japan
time. This is normal.

## The build fails

| message | what to do |
|---|---|
| `Visual Studio with C++ and CMake was not found` | install Visual Studio with **Desktop development with C++** ([step 1](GETTING_STARTED.md#1-install-visual-studio-once)) |
| `has no CMakeLists.txt` | give `build.bat` the folder of the mod, not a file. Check the folder you are in |
| `this build is 64-bit` | use `build.bat`. If you use CMake yourself, add `-A Win32` and a new build folder |
| `include could not find requested file ... chusan_mod.cmake` | the SDK was moved. Use its `build.bat`, or add `-DCHUSAN_SDK=C:/sdk` to your CMake command |
| `cannot open include file: 'chusan/...'` | your `CMakeLists.txt` must use `chusan_add_mod`, like the one in `template\` |
| `cannot open file '....dll'` (LNK1104), or `could not copy` | close the game: it keeps the DLL open. Then check that the folder exists |
| `ModOnLoad` already defined (C2084, LNK2005) | use `CHUSAN_MOD` once in the whole mod, and do not write `ModOnLoad` |
| `C2712: cannot use __try in functions that require object unwinding` | no `std::string`, `std::vector`... inside `guarded([&] { ... })`. Create them before it |
| `does not match the generator platform used previously` | this `build` folder was made with other settings. Rename it and build again |

With several errors, fix the **first** one. The others often come from it.

## My mod does nothing

Search for your DLL's name in the log, and go down this list:

| what the log says | what it means |
|---|---|
| nothing about your DLL | it is not directly in `mods\` (subfolders are not read), or this is an old log |
| `skipping my_mod.dll` | the mod is turned off: `my_mod.dll=0` in the `[mods]` section |
| `failed to load my_mod.dll (error 193)` | it is a 64-bit DLL: build it with `build.bat` |
| `failed to load my_mod.dll (error 126)` | your DLL needs another DLL that is missing |
| `loading my_mod.dll`, then nothing from you | `enabled=0` in your section? Or the mod does not export `ModOnLoad`: use `CHUSAN_MOD` |
| `my_mod.dll DOES NOT WORK - crashed in ...` | your code crashed ([below](#my-mod-crashes)) |
| your first line, then nothing | your callback is never called ([next part](#my-callback-is-never-called)) |

Is it the DLL you just built? The `loading` line gives its size and date.

## My callback is never called

| callback | check |
|---|---|
| `on_screen_entered`, `on_track_started` | outside 2.47 they need a loader whose log has a `status:` line. `chusan/scene.h` (example 04) works with any loader |
| `on_track_ended` | it comes when the **credit** ends, for all its tracks at once. For the current track, use `chusan/live.h` (example 05) |
| `on_frame` | look for `d3d9 frame hook: first frame, through ...` in the log; a WARNING says when no frame arrives |
| `on_network_*` | it is called, but the content cannot be read ([below](#the-network-data-cannot-be-read)) |
| a hook | was it placed (`install_mid_hook: installed`)? If so, the game does not run this place: choose another one. The same code often exists in several copies |
| a file resolver | another mod may have answered first (the first one wins). Or the file has another name: use the trace of example 06 |
| a hotkey | the game window must be in front, and `pressed()` must be called in `on_frame` |

## `scan_pattern: no match` in the log

**This is often normal.** `mod::find` and `code::scan_unique` search twice: once
to find the pattern, once to check that it is not somewhere else too. A good
pattern gives these two lines:

```
scan_pattern: found "..." at offset 0x8ed6d1
scan_pattern: no match for "..." starting at offset 0x8ed6d2
```

| lines | meaning |
|---|---|
| `found`, then `no match` | perfect, it is there once |
| only `no match ... starting at offset 0` | the pattern is not in the game |
| `found`, then `found` | it is there several times: make it longer |

When a pattern that worked is no longer found:

- the game's version changed: compare the code of the two versions;
- or **another mod changed these bytes** before yours. Try with only your mod
  in `mods\`. If it works alone, see
  [CODE.md, "Several mods on the same code"](CODE.md#several-mods-on-the-same-code).

## My patch is not applied

- **`write_memory` returns false.** The game's code is read-only. Use
  `mod::patch`. `write_memory` is for data.
- **`apply_patch` refuses.** It wants a **file offset**, not an address, and
  the exact bytes that are there now. `mod::patch` does both for you.
- **It is written but nothing changes.** You changed the wrong place, or one
  of several copies. Check the pattern, and look for other matches.

## My mod crashes

| what happens | usual cause |
|---|---|
| the log says `DOES NOT WORK - crashed in X` | a crash in your callback X: a null or old pointer, very often. The mod is off until the next start, the game continues |
| the game closes with `0xc0000005` | reading or writing a bad address. Use `code::read` / `code::write`, and put calls to the game in `guarded` |
| the game closes with `0xc00000fd` | the stack is full: a big local array (make it `static`), or a file opened **inside** a file resolver, which calls itself without end |
| the game closes a bit after a hook ran | a hook that cuts an instruction ([CODE.md](CODE.md#where-a-mid-hook-can-go)), or a wrong calling convention |
| the game closes inside an inline hook | nothing protects an inline hook: put its content in `__try` / `__except` |
| it only crashes with another mod | both changed the same place ([CODE.md](CODE.md#several-mods-on-the-same-code)) |

When the game crashes, the loader writes `[CRASH]` lines at the end of the log:
the code, the module (is it your DLL?), the address and the registers.

To find the cause: remove half of your code, try again, and repeat until it
stops crashing. Write a line in the log before each dangerous step. **Do not
attach a debugger to the game**: it does not support it.

## Drawing problems

| problem | what to do |
|---|---|
| nothing appears | draw in `on_frame`, through `draw::Canvas`. Check `canvas.ok()` and the position |
| wrong accents or Japanese characters | save the `.cpp` as UTF-8, and build with `chusan_add_mod` (it adds `/utf-8`) |
| the game's picture is broken | you use Direct3D yourself and did not restore its state. `draw::Canvas` restores it; see the end of `draw.h` |
| the game slows down | do less in `on_frame`: no file, no log on every frame, no `mod::find` |

## The network data cannot be read

The game compresses and encrypts what it sends. After 2.47, `on_network_sent` returns
`false` and `on_network_received` gives this unreadable data, unless encryption is turned
off in the game. On a server without encryption, this is done by the
`no_encryption_1` and `no_encryption_2` settings of the `patcher` mod. Use both
or none, and only if your server requires it. [NETWORK.md](NETWORK.md)

## Ask for help

Give all of this, and people can answer quickly:

1. what you want, and what happens instead;
2. the game version, and the list of DLLs in `mods\`;
3. **the whole log**, not a part of it. It can contain folder names or player
   data: read it before you post it;
4. your `main.cpp`;
5. whether it also happens when your mod is alone in `mods\`.
