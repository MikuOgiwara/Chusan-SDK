# ModAPI reference

> To look up one function. To learn, start with
> [GETTING_STARTED.md](GETTING_STARTED.md) and the
> [examples](../examples/README.md). Unknown words: [CONCEPTS.md](CONCEPTS.md).
>
> The log is `mods\latest.log` or `mods\mod_loader.log`, depending on
> `latest_log` in `modLoaderConfig.ini`. This page says `mod_loader.log` for
> both.

The complete API surface is `ModAPI` in `include/chusan/modapi.h`. A mod
receives a `const ModAPI*` in `ModOnLoad`; the pointer stays valid for the
session. The struct is additive-only: `struct_version` (= `sizeof(ModAPI)`)
tells you what the loaded DLL actually provides.

```cpp
extern "C" __declspec(dllexport) void ModOnLoad(const ModAPI* api);
```

Unless noted otherwise, every callback registered through this API is
exception-guarded: a faulting callback gets the mod disabled for the session
(logged in `mods\mod_loader.log`); the game keeps running.

## Rules for code running in a callback

- **Stack: 1 MB, shared with the game.** Callbacks, mid-hooks and `on_frame`
  run on game threads. A large local (a ~2 MB struct assigned by value
  crashed the game with `0xc00000fd`, stack overflow) kills the process: keep
  big buffers in `static` / heap storage.
- **A callback that faults disables its mod** for the session (logged). A
  hook *replacement* (`install_inline_hook`) has no guard at all.
- **Other mods may have hooked the same code**: see [CODE.md](CODE.md#several-mods-on-the-same-code).
- **Skipping or replacing code** is done with an inline hook on the function's
  entry (return at once, or call `original_function`), not with a mid-hook
  (`CODE.md`).
- **Old loader?** Test `CHUSAN_HAS(api, field)` (`chusan/util.h`) before
  using a member added after the first release; `struct_version` is its
  source.

## struct_version

```cpp
std::uint32_t struct_version;
```

Set to `sizeof(ModAPI)` by the loader. Check it before using recently added
members.

## log

```cpp
void (*log)(const char* mod_name, const char* message);
```

Writes a line to `mods\mod_loader.log`, prefixed with `[mod_name]`. Safe to
call from any thread.

## on_track_ended

```cpp
bool (*on_track_ended)(TrackEndedCallback callback, void* user_data);
// using TrackEndedCallback = void (*)(const TrackResult* result, void* user_data);
```

Registers a callback fired once per completed track, right when the game
detects the track has ended. `user_data` is passed back unchanged. Returns
`false` if the loader couldn't locate track state on this build — no
callbacks will ever fire in that case. Timing: the preferred playlog
serializer source delivers all tracks of a credit in a batch at credit end;
the legacy fallback fires per track at the result screen.

## get_last_track_result

```cpp
bool (*get_last_track_result)(TrackResult* out);
```

Polling alternative to `on_track_ended`: fills `*out` with the most recently
completed track and returns `true`, or returns `false` if no track has ended
yet this session (or the build is unsupported).

## on_track_started

Outside 2.47 it needs a loader whose log has a `status:` line; older ones return
`false`. `chusan/scene.h` (`Scene::Track`) works with any loader.

```cpp
bool (*on_track_started)(TrackStartedCallback callback, void* user_data);
// using TrackStartedCallback = void (*)(void* user_data);
```

Fired once per song confirmed at song select (not per song highlighted),
before any judgment data exists — notification only, no payload. Returns
`false` if the hook isn't available on this build.

## on_screen_entered

Outside 2.47 it needs a loader whose log has a `status:` line; older ones return
`true` but never call it. `chusan/scene.h` works with any loader and knows more
screens.

```cpp
bool (*on_screen_entered)(ScreenEnteredCallback callback, void* user_data);
// using ScreenEnteredCallback = void (*)(Screen screen, void* user_data);
```

Fired once each time the player enters a known top-level screen
(`GameStartOptions` is no longer reported). Returns `false` when the
screens cannot be followed on this build; the log says so.

## on_network_sent / on_network_received

```cpp
bool (*on_network_sent)(NetworkSentCallback callback, void* user_data);
bool (*on_network_received)(NetworkReceivedCallback callback, void* user_data);
// using NetworkSentCallback = void (*)(const std::uint8_t* body, std::uint32_t body_length,
//                                       const char* endpoint, void* user_data);
```

Raw HTTP request/response bodies to/from the game server (hooked at
`WinHttpWriteData`/`WinHttpReadData`). `body` is exactly the bytes WinHTTP
held — not necessarily null-terminated — and is valid only during the
callback. On 2.50 they are compressed and encrypted unless the game's
encryption is off ([NETWORK.md](NETWORK.md)). `endpoint` is the URL path (e.g. `"/SDHD/202/UpsertUserAll"`),
null-terminated, may be empty — always check. `on_network_sent` returns `false`
on a build where the loader cannot read the requests: only 2.47 has it today.
`on_network_received` always returns `true`.

## apply_patch

```cpp
bool (*apply_patch)(const char* mod_name, const char* patch_name,
                    std::uintptr_t offset,
                    const std::uint8_t* original_bytes,
                    const std::uint8_t* patched_bytes,
                    std::uint32_t length);
```

Byte patch at a raw **FILE offset** into `chusanApp.exe` (hex-editor /
patch-catalog convention — not an RVA). Writes `patched_bytes` only if the
current memory matches `original_bytes`; returns `false` and writes nothing
on mismatch or if memory can't be made writable. Check the return value.

## install_mid_hook

```cpp
void* (*install_mid_hook)(const char* mod_name, std::uintptr_t offset,
                          MidHookCallback callback, void* user_data);
// using MidHookCallback = void (*)(RegisterContext& ctx, void* user_data);
```

Fires `callback` every time execution reaches module base + `offset`
(**RVA**), with a mutable register view (`eax, ebx, ecx, edx, esi, edi, ebp,
eflags`; `esp` writes have no effect). Original code resumes unmodified —
observe/tweak registers only, no code replacement. Returns an opaque handle
for `uninstall_hook`, or `nullptr` on failure (log has the reason).

## install_inline_hook

```cpp
InlineHookResult (*install_inline_hook)(const char* mod_name, std::uintptr_t offset,
                                        void* replacement_fn);
// struct InlineHookResult { void* original_function; void* hook_handle; };
```

Replaces the function at module base + `offset` (**RVA**) entirely; the
original runs only if `replacement_fn` calls `original_function`. Both
fields are `nullptr` on failure. **A crash inside `replacement_fn` crashes
the whole game** — no exception guard exists here; wrap your replacement in
`__try`/`__except` yourself.

## uninstall_hook

```cpp
void (*uninstall_hook)(void* hook_handle);
```

With several hooks at the same address, remove the last one first.

Removes a hook installed by `install_mid_hook` or `install_inline_hook`
(either kind — tracked internally). Safe to call at any time.

## scan_pattern

```cpp
std::uintptr_t (*scan_pattern)(const char* mod_name, const char* pattern,
                               std::uintptr_t start_offset);
```

Scans `chusanApp.exe`'s loaded memory for a space-separated pattern of
two-hex-digit bytes and `?`/`??` wildcards, at or after `start_offset`.
Returns the first match's **RVA** (feed straight into the hook functions),
or 0 for no match. For later matches, rescan from `previous + 1`. Each search
writes a log line; the `no match` line after a `found` line is how
`code::scan_unique` checks that a pattern is there only once, not an error. Not usable
as an `apply_patch` offset.

## read_memory

```cpp
bool (*read_memory)(const void* address, void* out_buffer, std::uint32_t length);
```

Reads `length` bytes from an **absolute** address. No up-front validation;
a read from invalid/unmapped memory is caught and turned into `false`
(`out_buffer` untouched). Always check the return value.

## write_memory

```cpp
bool (*write_memory)(void* address, const std::uint8_t* data, std::uint32_t length);
```

Raw, unconditional write to an **absolute** address — for live, mutable game
state, not static patches. No verify-before-write check; invalid/unmapped/
read-only addresses return `false`. **The game's code is read-only: use
`code::patch` (or `mod::patch`) to change it.** You are fully responsible for what you
write and where.

## register_asset_resolver

```cpp
bool (*register_asset_resolver)(AssetResolverFn callback, void* user_data);
// using AssetResolverFn = void (*)(const char* real_path, char* out_path,
//                                   std::uint32_t out_path_size, void* user_data);
```

Registers a resolver called for every plain read-only file open (`fopen` and
`CreateFileW` alike). `real_path` is the exact absolute path being opened;
write a replacement path into the pre-zeroed `out_path` to redirect, or
leave it untouched to decline. Resolvers run in registration order; first
non-empty `out_path` wins. Always returns `true`.

## set_asset_trace_logging

```cpp
void (*set_asset_trace_logging)(bool enabled);
```

Debug toggle: while enabled, every intercepted read-only open is logged as
`asset trace: <real_path>`. Off by default; noisy (hundreds of opens per
screen) — don't leave it enabled in a shipped mod.

## get_real_file_size

```cpp
std::uint32_t (*get_real_file_size)(const char* path);
```

Real, un-redirected file size in bytes, or 0 if missing/unreadable. Goes
through the loader's saved trampoline — safe to call from inside an
`AssetResolverFn` (calling `fopen`/`CreateFileW`/`CreateFileA` there
recurses into resolver dispatch forever).

## read_real_file

```cpp
std::uint32_t (*read_real_file)(const char* path, std::uint8_t* out_buffer,
                                std::uint32_t buffer_size);
```

Reads up to `buffer_size` bytes of `path`'s real content; returns bytes
actually read, or 0 on failure. Same recursion-safety guarantee as
`get_real_file_size`.

## get_config_int

```cpp
int (*get_config_int)(const char* mod_name, const char* key, int default_value);
```

Reads `key` from the `[mod_name]` section of the shared
`mods\modLoaderConfig.ini`; auto-creates the section/key with
`default_value` on first request. Optional — a mod may keep its own config
file instead.

## get_config_string

```cpp
void (*get_config_string)(const char* mod_name, const char* key,
                          const char* default_value,
                          char* out_value, std::uint32_t out_size);
```

String variant of `get_config_int`; writes up to `out_size - 1` bytes plus a
null terminator. The default is both returned and written to the file if the
key doesn't exist yet.

## spawn_3d_object

**Do not use it: in practice nothing appears.** Draw from `on_frame` instead.

```cpp
std::uint32_t (*spawn_3d_object)(const Vertex3D* vertices, std::uint32_t vertex_count,
                                 const std::uint32_t* indices, std::uint32_t index_count,
                                 void* user_data);
// struct Vertex3D { float x, y, z; std::uint8_t r, g, b, a; };
```

Builds a Mesh + GeometryShape from the given geometry and attaches it to the
next 3D scene constructed after the call. `indices` is a triangle list
(`index_count` multiple of 3). Flat RGBA colors only. Returns a non-zero
handle, or 0 if the scene-constructor hook couldn't be installed.
Proof-of-concept: no despawn, no per-frame update.

## on_frame

```cpp
bool (*on_frame)(FrameCallback callback, void* user_data);
// using FrameCallback = void (*)(void* d3d9_device, void* user_data);
```

Fired once per frame from the game's render thread, inside Direct3D9
`Present`. `d3d9_device` is the game's `IDirect3DDevice9*` as `void*` (bring
your own d3d9 headers). Stay fast; the pointer may go stale across a
display-mode `Reset` — re-check it against the current frame's value.
Installs on a deferred thread after loader `DllMain`; registration during
`ModOnLoad` succeeds and callbacks start once the game creates its device.
Returns `false` only if the hook is already known to have failed.

## resolve_class_vtable

```cpp
std::uintptr_t (*resolve_class_vtable)(const char* class_name);
```

Resolves any named game class's vtable via the exe's own RTTI metadata
(version-independent). Pass a plain C++ name like
`"projView::PlayMusicResultScoreObject"`; returns the absolute vtable
address (first slot = first virtual function), or 0 if the class doesn't
exist on this build. Virtual slot index = declaration order; virtual
destructors occupy slots 0/1 — verify slot numbers per class. See
[RTTI.md](RTTI.md).

## get_module_base

```cpp
std::uintptr_t (*get_module_base)(void);
```

Base address of the running `chusanApp.exe`. Add a `scan_pattern` result (an
RVA) to it for a usable absolute pointer.

## resolve_recipe

```cpp
std::uintptr_t (*resolve_recipe)(const char* recipe_name);
```

Returns the absolute runtime address a named recipe resolved to on this
build, or 0 when the recipe is unknown or failed to resolve. Recipes are the
version-independent address database baked into `mod_loader.dll`
(the recipe list is compiled in it) — debug-string anchors, RTTI chains and
wildcard AOBs resolved at startup, covering **non-virtual** functions that
`resolve_class_vtable` cannot reach. Full recipe list and semantics:
[RECIPES.md](RECIPES.md). Guard with
`api->struct_version >= offsetof(ModAPI, resolve_recipe) + sizeof(void*)`
when the mod may run on an older loader.

## Structs and enums

### TrackResult

Fixed layout, additive-only: new fields are appended, existing ones never
move. `struct_version` is `sizeof(TrackResult)`; fields added in a version
newer than the running loader are zero-filled.

| Field | Type | Meaning |
|---|---|---|
| `struct_version` | `uint32` | `sizeof(TrackResult)` as set by the loader |
| `music_id` | `int` | song ID |
| `difficulty` | `Difficulty` | Basic=0, Advanced=1, Expert=2, Master=3, Ultima=4, Unknown=-1 |
| `total_notes` | `int` | notes **judged**: the whole chart on a complete track, fewer when the track was cut short (skill, track skip). For the chart's own count: `live::Counts::notes` |
| `miss` | `int` | miss count |
| `attack` | `int` | attack count |
| `justice` | `int` | justice count |
| `justice_critical` | `int` | justice critical count |
| `max_combo` | `int` | max combo |
| `score` | `int` | V2+. 0..1,010,000 |
| `rate_tap` | `int` | V2+. per-note-type achievement rate, hundredths of a percent (8866 = 88.66%); can exceed 10000 |
| `rate_hold` | `int` | V2+. same |
| `rate_slide` | `int` | V2+. same |
| `rate_air` | `int` | V2+. same |
| `rate_flick` | `int` | V2+. same |
| `flags` | `uint32` | V2+. see bit table below |
| `track` | `int` | V2.1+. track index within the credit (1-based) |
| `rank` | `int` | V2.1+. rank/grade, game-internal numbering |
| `max_chain` | `int` | V2.1+. max chain |
| `player_rating` | `int` | V2.1+. player rating value as stored |
| `event_id` | `int` | V2.1+. event ID |
| `character_id` | `int` | V2.1+. character ID |
| `skill_id` | `int` | V2.1+. skill ID |
| `play_kind` | `int` | V2.1+. play kind, game-internal numbering |
| `full_chain_kind` | `int` | V2.1+. full chain kind, game-internal numbering |

`flags` bits:

| Bit | Meaning |
|---|---|
| 0 | fullCombo |
| 1 | allJustice |
| 2 | clear |
| 3 | newRecord |
| 4 | continueUsed |
| 5 | freeToPlay |

### Screen

`Unknown = -1`, `Attract = 0`, `Login = 1`, `SongSelect = 2`,
`MapSelect = 3`, `TicketSelect = 4`, `GameStartOptions = 5`, `Loading = 6`,
`InGame = 7`, `ResultScreen = 8`, `EndCredit = 9`. Additive-only; not every
value fires on every build.

### RegisterContext

```cpp
struct RegisterContext {
    std::uint32_t eax, ebx, ecx, edx, esi, edi, ebp, esp;
    std::uint32_t eflags;
};
```

Mutable x86 register view passed to `MidHookCallback` (mirrors
safetyhook's `Context`). `esp` is read-only in effect — writes have no
effect.
