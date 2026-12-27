# The loader's functions, explained

> **New here?** Read [GETTING_STARTED.md](GETTING_STARTED.md), then the
> [examples](../examples/README.md). They use `chusan/mod.h`, which is simpler.
> This page is about the plain functions below it (`modapi.h`), the ones you
> get with `mod::api()`. Unknown words: [CONCEPTS.md](CONCEPTS.md).
>
> The examples below receive `api` in `ModOnLoad`. With `CHUSAN_MOD`, use
> `mod::api()` instead, and do not write `ModOnLoad`.

A mod is a plain 32-bit DLL dropped into the `mods\` folder next to
`chusanApp.exe`. `mod_loader.dll` — the only DLL actually injected — scans
that folder, `LoadLibrary`s every DLL it finds (normal `DllMain` runs as
usual), and if a DLL exports a function named exactly `ModOnLoad`, calls it
once with a `ModAPI*`. That pointer is the entire mod-facing surface.

You never see a memory offset. The loader resolves every game address itself
at startup from anchor-validated recipes embedded in the DLL (string / xref /
pattern based, not hardcoded offsets), so the same loader — and the same mod
DLL — works on every supported game build. Mods receive finished, typed data
(`TrackResult`, screen IDs, network bodies) through callbacks, and use the
loader's primitives (hooks, pattern scan, memory access, asset redirection)
for anything the events don't cover.

## Where things live

```
game/bin/
  chusanApp.exe
  mod_loader.dll         <- injected by start.bat, do not touch
  mods/
    my_mod.dll           <- your mod goes here
    my_mod/              <- optional: your mod's own folder (see below)
      config.json
      translations.txt
    mod_loader.log       <- created automatically, one line per event
    modLoaderConfig.ini  <- shared config file (see "Config helpers")
```

Adding a mod means dropping a DLL into `mods\` — you never edit `start.bat`.

### How the loader picks up mods

- Only `mods\*.dll` is scanned — **the top level only, never subfolders**.
  That makes subfolders safe for your own data files.
- A DLL named `mod_loader.dll` in `mods\` is always skipped (protects
  against an accidental duplicate of the loader itself).
- Every DLL found is `LoadLibrary`'d — its `DllMain` runs even without a
  `ModOnLoad` export — but only DLLs exporting `ModOnLoad` receive the API.
- Load order follows the filesystem enumeration (in practice alphabetical
  on NTFS). Do not depend on another mod being loaded before yours.
- A crash inside your `ModOnLoad` or any callback disables **your** mod for
  the session; the game and the other mods keep running, and the log names
  the mod and the faulting callback.

### Your mod's own files

Ship whatever your mod needs in a subfolder named after it
(`mods\my_mod\...`): config files, translation tables, textures to serve
through an asset resolver, patch lists. The loader never touches it.

Build the path from your own DLL location — never trust the working
directory:

```cpp
#include <windows.h>
#include <cstring>

static char g_mod_dir[MAX_PATH];

BOOL WINAPI DllMain(HINSTANCE hinst, DWORD reason, void*) {
    if (reason == DLL_PROCESS_ATTACH) {
        GetModuleFileNameA(hinst, g_mod_dir, MAX_PATH);
        // strip "\my_mod.dll" -> "...bin\mods\my_mod\"
        char* slash = strrchr(g_mod_dir, '\\');
        if (slash) strcpy_s(slash + 1, MAX_PATH - (slash + 1 - g_mod_dir), "my_mod\\");
    }
    return TRUE;
}
```

Then `std::string(g_mod_dir) + "config.json"` is your file, wherever the
game was launched from.

Domain knowledge lives in the sibling docs — read the one for the subsystem
you're touching before writing any code: `GAMEPLAY.md` (judging, results,
screens), `NETWORK.md` (server traffic), `RENDERING.md` +
`RENDERING_PIPELINE.md` (D3D9/camera/engine), `ASSETS.md` (file formats and
overrides), `RTTI.md` + `CLASSES.txt` (the game's classes by name).

## The smallest mod

To create and build a mod: [GETTING_STARTED.md](GETTING_STARTED.md). The log is
`mods\latest.log` or `mods\mod_loader.log`, depending on `latest_log` in
`modLoaderConfig.ini`. This page says `mod_loader.log` for both.

The whole mod contract is one exported function:

```cpp
#include <chusan/modapi.h>

extern "C" __declspec(dllexport) void ModOnLoad(const ModAPI* api) {
    api->log("my_mod", "hello from my mod");
}
```

The signature must match exactly:
`extern "C" __declspec(dllexport) void ModOnLoad(const ModAPI* api)`.
The `ModAPI*` stays valid for the rest of the session — stash it in a global
if your callbacks need it.

A DLL without a `ModOnLoad` export also works (it is `LoadLibrary`'d like any
other DLL), but then you're on your own for hooking and offsets. Use the
ModAPI.

## The ModAPI contract

- **Additive-only.** Existing `ModAPI` fields never change position or
  meaning across releases; new fields are appended at the end.
  `api->struct_version` is `sizeof(ModAPI)` as seen by the loader — check it
  before touching members your SDK version added recently:
  ```cpp
  if (api->struct_version >= offsetof(ModAPI, resolve_class_vtable)
                            + sizeof(api->resolve_class_vtable)) {
      // safe to call api->resolve_class_vtable(...)
  }
  ```
  The same rule applies to `TrackResult`: `struct_version` there is
  `sizeof(TrackResult)`, and newer fields are only meaningful when
  `struct_version >= sizeof(TrackResult)` — older loaders zero them.
- **No offsets, ever.** Everything game-specific (addresses, layouts, hooks)
  is the loader's job. If a feature isn't available on the running build,
  the `on_*` registration returns `false` and `mod_loader.log` says why.
- **Exception-guarded callbacks.** Every callback the loader invokes —
  `ModOnLoad` itself and anything registered via `on_track_ended`,
  `on_track_started`, `on_screen_entered`, `on_network_sent`,
  `on_network_received`, `register_asset_resolver`, `install_mid_hook` — is
  wrapped: if your code raises a structured exception, the loader catches it,
  logs a warning naming your mod and the callback, and disables your mod for
  the rest of the session. The game and the other mods keep running; the
  underlying hook stays installed, it just stops calling into your mod.
  There is no way to re-enable a disabled mod within the session — relaunch
  after fixing the bug. This is a safety net, not a debugger: the log gives
  you the mod, the callback and the raw exception code; for anything past
  that, attach a real debugger to your DLL.
  **The one exception is `install_inline_hook`'s replacement function** —
  see "Inline hooks" below.

## Events

### on_track_ended — a track finished

```cpp
static void OnTrackEnded(const TrackResult* r, void* user_data) {
    // r->music_id, r->score, r->justice_critical, ... see field list below
}

if (!api->on_track_ended(&OnTrackEnded, /*user_data=*/nullptr)) {
    api->log("my_mod", "loader couldn't locate track state on this build");
    return; // no callbacks will ever fire
}
```

Returns `false` if the loader couldn't locate track state on the running
build — always check it.

**Timing.** On every build the loader's preferred data source is the playlog
serializer hook: it fires once per played track while the game builds its
end-of-credit `UpsertUserAll` request. That means **all tracks of a credit
arrive in a batch at credit end**, with complete and authoritative data (the
exact values the server receives). Only on builds where that recipe doesn't
resolve does the loader fall back to its legacy per-track hook, which fires
at the result screen right after each track. If your mod needs per-track
timing (an overlay that reacts the moment a track ends), use
`chusan/live.h`: it gives the judgements and the score during the track, and
`track_ended()` (example 05). `get_last_track_result` is filled by the same
batch, so it is not faster.

`TrackResult` fields (see `modapi.h` for the authoritative struct):

```
struct_version     uint32  sizeof(TrackResult) as set by the loader
music_id           int
difficulty         Difficulty: Basic=0 Advanced=1 Expert=2 Master=3 Ultima=4 Unknown=-1
total_notes        int    notes judged: the whole chart on a complete track,
                          fewer when it was cut short (skill, track skip)
miss               int
attack             int
justice            int
justice_critical   int
max_combo          int
-- V2 and later (zero-filled by older loaders):
score              int    0..1,010,000
rate_tap           int    per-note-type achievement rate, hundredths of a
rate_hold          int    percent (8866 = 88.66%); can exceed 10000
rate_slide         int
rate_air           int
rate_flick         int
flags              uint32 bit0 fullCombo, bit1 allJustice, bit2 clear,
                          bit3 newRecord, bit4 continueUsed, bit5 freeToPlay
-- V2.1 and later (same zero-fill rule):
track              int    track index within the credit (1-based)
rank               int    rank/grade, game-internal numbering
max_chain          int
player_rating      int    player rating value as stored
event_id           int
character_id       int
skill_id           int
play_kind          int
full_chain_kind    int
```

The V2.1 fields are raw stored values — enum-like fields (`rank`,
`play_kind`, `full_chain_kind`) use the game's own numbering, and their field
offsets were extracted from the playlog serializer's own code and proven
identical across builds. `TrackResult` is produced once per completed track
— for a track in progress, use `chusan/live.h`.

### get_last_track_result — polling instead of subscribing

```cpp
TrackResult result;
if (api->get_last_track_result(&result)) {
    // most recently completed track this session
}
```

Returns `false` if no track has ended yet (or the build is unsupported).

### on_track_started — a song was confirmed

> Outside 2.47 it needs a loader whose log has a `status:` line. `Scene::Track` of
> `chusan/scene.h` (example 04) works with any loader.

Fired once per song **confirmed** at song select (not on every song
highlighted while browsing), right as the game commits to loading it —
before any judgment data exists, so there is no payload, just the
notification:

```cpp
static void OnTrackStarted(void* user_data) { /* a track is about to start */ }

if (!api->on_track_started(&OnTrackStarted, nullptr)) {
    api->log("my_mod", "track-started hook unavailable on this build");
}
```

### on_screen_entered — top-level screen changes

> Outside 2.47 it needs a loader whose log has a `status:` line. `chusan/scene.h`
> (example 04) works with any loader and knows more screens.

```cpp
static void OnScreenEntered(Screen screen, void* user_data) {
    switch (screen) {
        case Screen::SongSelect:   /* ... */ break;
        case Screen::ResultScreen: /* ... */ break;
        default: break;
    }
}

api->on_screen_entered(&OnScreenEntered, nullptr);
```

`Screen` values: `Attract`, `Login`, `SongSelect`, `MapSelect`,
`TicketSelect`, `GameStartOptions`, `Loading`, `InGame`, `ResultScreen`,
`EndCredit` (plus `Unknown = -1`).

It returns `false` when the screens cannot be followed on the running build.
The `status:` line of the log says what the loader found.

### on_network_sent / on_network_received — server traffic

Raw HTTP request/response bodies between the game and its server, captured
by hooking `chusanApp.exe`'s own `WinHttpWriteData`/`WinHttpReadData` calls:

```cpp
static void OnNetworkReceived(const std::uint8_t* body, std::uint32_t body_length,
                              const char* endpoint, void* user_data) {
    // endpoint: e.g. "/SDHD/202/UpsertUserAll" — null-terminated, may be ""
    // body: exactly the bytes WinHTTP had — NOT necessarily text or
    //       null-terminated; valid only for the duration of the callback
}

api->on_network_sent(&OnNetworkSent, nullptr);
api->on_network_received(&OnNetworkReceived, nullptr);
```

**Can you read the body?** On 2.47, yes. After it, `on_network_sent`
returns `false` and what `on_network_received` gives is compressed and
encrypted, unless the game's encryption is turned off ([NETWORK.md](NETWORK.md)).
Never assume that it is text.

Both always return `true` (they hook stable Windows API exports, not
game-version-specific code) — check the log for "network hooks installed" to
confirm. Copy `body` if you need it after returning. Always handle an empty
`endpoint` string — it's what you get when the request handle wasn't seen by
the `WinHttpOpenRequest` hook.

### on_frame — per-frame render callback

Fired once per frame from the game's render thread, inside the game's
Direct3D9 `Present` call right before the frame hits the screen:

```cpp
static void OnFrame(void* d3d9_device, void* user_data) {
    // d3d9_device is the game's own IDirect3DDevice9*, passed as void* so
    // modapi.h has no DirectX dependency — include your own d3d9 headers.
    auto* device = static_cast<IDirect3DDevice9*>(d3d9_device);
}

if (!api->on_frame(&OnFrame, nullptr)) {
    api->log("my_mod", "frame hook failed - check mod_loader.log");
}
```

Caveats:

- **Render thread.** You are inside `Present`. Every millisecond spent here
  costs framerate — stay fast.
- **The device pointer may go stale across a display-mode `Reset`.** Storing
  it between frames is allowed, but re-check it against the one passed to
  the current frame before each use.
- The hook is fully version-independent (it hooks `d3d9.dll`, never game
  code) but installs on a deferred thread right after the loader's `DllMain`
  returns. During `ModOnLoad` it's still pending: registration succeeds and
  callbacks start firing once the game creates its D3D9 device early in
  boot. `on_frame` returns `false` only if the hook is already known to have
  failed — check `mod_loader.log` for "d3d9 frame hook" lines.

## Asset resolver system — replacing game files without patching

`register_asset_resolver` lets a mod redirect individual file opens
(textures, XML, audio — anything opened for plain read access) to its own
files. The loader hooks both `fopen` and `CreateFileW` (the game uses both),
so one resolver covers everything:

```cpp
static const ModAPI* g_api; // captured in ModOnLoad

static void ResolveAsset(const char* real_path, char* out_path,
                         std::uint32_t out_path_size, void* user_data) {
    // real_path: exact absolute path the game is trying to open.
    // out_path: caller-owned, already zeroed. Leave it untouched to
    // decline (next resolver, or the real file, handles the open).
    if (/* I have a replacement for this path */) {
        strncpy_s(out_path, out_path_size, "C:\\my\\replacement\\file.dds", _TRUNCATE);
    }
}

api->register_asset_resolver(&ResolveAsset, nullptr); // always returns true
```

Things to know:

- **A single logical asset can resolve to more than one distinct
  `real_path`** depending on which subsystem requests it (e.g. a jacket seen
  once as `C:\mount\Option\A400\music\music8242\...` and once as
  `F:\...\data\A000\music\music2089\...`). Redirecting an asset fully means
  matching whichever `real_path` is actually read at render time — not just
  the first one you observe.
- Multiple mods can each register a resolver; they're tried in registration
  order and the first one to write a non-empty `out_path` wins. The loader
  has no built-in override-folder convention — how you map `real_path` to a
  replacement is entirely up to your mod.
- Resolvers are exception-guarded like every other callback.

**Never call `fopen`, `CreateFileW` or `CreateFileA` from inside a
resolver.** The loader hooks all of these process-wide (`CreateFileA`
forwards into the hooked `CreateFileW` on modern Windows), so opening the
very path you're resolving re-enters resolver dispatch for that path —
genuine unbounded recursion, confirmed live on every call. To inspect a
file's real content from inside a resolver (e.g. a translation mod parsing
a data table), use the loader's trampoline-based readers, which are
guaranteed never to dispatch to any resolver:

```cpp
std::uint32_t size = g_api->get_real_file_size(real_path);   // 0 = missing/unreadable
if (size > 0) {
    std::vector<std::uint8_t> data(size);
    if (g_api->read_real_file(real_path, data.data(), size) == size) {
        // inspect `data` to decide whether/how to redirect
    }
}
```

**Finding the right `real_path`:** `set_asset_trace_logging(true)` makes the
loader log every intercepted read-only open as `asset trace: <real_path>` in
`mod_loader.log`, whether or not any resolver redirects it:

```cpp
api->set_asset_trace_logging(true);
// trigger the screen/action whose asset you're chasing
api->set_asset_trace_logging(false);
```

The game opens hundreds of files per screen — this is a debugging toggle.
Turn it on right before the action and off right after; never ship a mod
with it enabled.

## Config helpers

Optional convenience for mods that don't want to hand-roll ini handling.
Reads/writes go to the same shared `mods\modLoaderConfig.ini` the loader
auto-generates, under a `[mod_name]` section matching the name you pass to
`log()`:

```cpp
int verbose = api->get_config_int("my_mod", "verbose", 0);

char title[64];
api->get_config_string("my_mod", "title", "default title", title, sizeof(title));
```

The section and key are auto-created with the given default the first time
the key is requested and found missing, so the file ends up documenting
every setting any loaded mod actually uses. A mod is just as free to keep
its own separate config file instead.

## Primitives

### Two offset conventions — get this right

- **`apply_patch` takes raw FILE offsets** — the byte position you'd see in
  a hex editor. The loader converts to the running build's memory layout
  itself.
- **`install_mid_hook`, `install_inline_hook` and `scan_pattern` take RVAs**
  — offsets relative to `chusanApp.exe`'s module base (Ghidra convention).
- `read_memory`/`write_memory` take **absolute pointers**.

`get_module_base()` returns the running exe's base address: add an RVA (e.g.
a `scan_pattern` result) to it for a usable absolute pointer. A
`scan_pattern` result is **not** usable as an `apply_patch` offset.

### apply_patch — verified byte patch

```cpp
std::uint8_t original[] = {0x01};
std::uint8_t patched[]  = {0x00};
bool ok = api->apply_patch("my_mod", "my_patch_name", 0x12345 /* FILE offset */,
                           original, patched, sizeof(original));
```

Verifies `original` matches the current memory at the resolved address and
only then writes `patched` (same length). Returns `false` and writes nothing
on byte mismatch (wrong game build for this patch — never applied blind) or
if memory can't be made writable. `mod_name`/`patch_name` only feed the log
line. Check the return value if your mod needs to know the patch took.

### install_mid_hook — observe/tweak registers at an address

```cpp
static void OnMyHook(RegisterContext& ctx, void* user_data) {
    // ctx.eax/ebx/ecx/edx/esi/edi/ebp are mutable; the game's code resumes
    // with whatever you leave. ctx.esp writes have no effect (matches
    // safetyhook's own behavior).
}

void* handle = api->install_mid_hook("my_mod", 0x1234 /* RVA */, &OnMyHook, nullptr);
if (!handle) { /* failed - check mod_loader.log */ }
```

Fires every time execution reaches module base + `offset`, with a mutable
view of the CPU registers. The original instruction stream resumes
unmodified afterward — a mid-hook can observe and tweak registers, never
skip or replace code. Callbacks are exception-guarded like everything else.
`uninstall_hook(handle)` removes it (safe any time, works for inline hooks
too — the loader tracks which is which).

### install_inline_hook — replace a function entirely

```cpp
static int __stdcall MyReplacement(int a, int b) {
    // original code never runs unless you call original_function yourself
    return a + b;
}

InlineHookResult r = api->install_inline_hook("my_mod", 0x5678 /* RVA */,
                                              reinterpret_cast<void*>(&MyReplacement));
if (!r.hook_handle) { /* failed - check mod_loader.log */ }
// cast r.original_function to the real signature to call through
```

**Unlike every other function in this API, a crash inside the replacement
function crashes the whole game, with no isolation.** The loader's
exception guard only works when the loader itself calls into mod code —
here `chusanApp.exe` calls your replacement directly. Wrap the body in
`__try`/`__except` yourself if you need crash safety.

### scan_pattern — runtime AOB scan

```cpp
std::uintptr_t offset = api->scan_pattern("my_mod", "48 8B ?? ?? E8", 0);
if (offset != 0) {
    // RVA — feeds straight into install_mid_hook / install_inline_hook
    void* handle = api->install_mid_hook("my_mod", offset, &OnMyHook, nullptr);
}
```

Scans `chusanApp.exe`'s loaded memory for a space-separated pattern of
two-hex-digit bytes and `?`/`??` wildcards, starting at `start_offset`.
Returns the first match's RVA, or 0 for no match (0 is inside the PE header,
never a real match). For later occurrences, call again with
`start_offset = previous_result + 1`.

Each search writes a line in the log. To be safe, a pattern must match exactly
once. `code::scan_unique` (or `mod::find`) checks it with a second search, so
a good pattern gives a `found` line, then a `no match` line. **That
`no match` is not an error.**

### read_memory / write_memory — absolute addresses

For live game state reached through pointers (e.g. a register value from a
mid-hook callback that points into a game object):

```cpp
int value = 0;
if (api->read_memory(field_address, &value, sizeof(value))) { /* ok */ }

int new_value = 999;
if (!api->write_memory(field_address,
                       reinterpret_cast<std::uint8_t*>(&new_value), sizeof(new_value))) {
    api->log("my_mod", "write_memory failed - bad address?");
}
```

**`write_memory` cannot change the game's code**: code is read-only, and it
returns `false`. Use `code::patch` (or `mod::patch`). Do not use
`VirtualProtect` yourself: `code::patch` also checks the bytes it replaces.

There is no up-front validation of an arbitrary pointer: an invalid/unmapped
read or write raises a structured exception that the function catches and
turns into `false`. Always check the return value. `write_memory` has no
verify-before-write safety net — it writes unconditionally wherever you
point it. You are fully responsible for what you write and where.

## spawn_3d_object — custom geometry in a game scene

> **Do not use it.** It is an old experiment: in practice, nothing appears. Draw
> from `on_frame` with Direct3D 9 instead ([RENDERING.md](RENDERING.md)).

```cpp
Vertex3D verts[] = {
    {0, 0, 0, 255, 0, 0, 255},
    {1, 0, 0, 0, 255, 0, 255},
    {0, 1, 0, 0, 0, 255, 255},
};
std::uint32_t indices[] = {0, 1, 2}; // triangle list, multiple of 3

std::uint32_t h = api->spawn_3d_object(verts, 3, indices, 3, nullptr);
if (h == 0) { /* scene-constructor hook unavailable on this build */ }
```

Builds a Mesh + GeometryShape (mirroring the engine's own
`fennel::DebugLiner` pattern) and attaches it to the next 3D scene
constructed after the call. Position is in the target scene's local space;
colors are flat RGBA — no lighting/normals/UVs. Proof-of-concept: no
despawn, no per-frame update. Returns a non-zero handle, or 0 if the
underlying hook couldn't be installed (log has details).

## resolve_class_vtable — call the game's own C++ classes

```cpp
std::uintptr_t vtable = api->resolve_class_vtable("projView::PlayMusicResultScoreObject");
if (vtable != 0) {
    // absolute vtable address; first slot = first virtual function
}
```

Resolves any named game class's vtable through `chusanApp.exe`'s own RTTI
metadata — fully version-independent, no offsets involved. Returns 0 if the
class doesn't exist on this build. See [RTTI.md](RTTI.md) for the full
guide: calling virtual functions through the vtable, slot indexing and its
pitfalls, and how to find class names.

## Common pitfalls

- **32-bit only.** The game is x86; build your DLL with `build.bat` (or
  `-A Win32`). With a 64-bit DLL, the log says
  `failed to load my_mod.dll (error 193)`.
- **Check `struct_version`** before reading fields your SDK added recently
  (`ModAPI` members, the V2/V2.1 `TrackResult` fields) — older loaders
  zero them.
- **Check `on_*` return values.** `false` means the feature isn't available
  on this build and no callbacks will ever fire.
- **Two offset conventions.** `apply_patch` = FILE offsets;
  `install_mid_hook`/`install_inline_hook`/`scan_pattern` = RVAs relative to
  the module base (`get_module_base()` converts). A `scan_pattern` result is
  not an `apply_patch` offset.
- **Never call `fopen`/`CreateFileW`/`CreateFileA` inside an asset
  resolver** — unbounded recursion through the loader's own hooks. Use
  `get_real_file_size`/`read_real_file`.
- **Inline hook crashes kill the game.** Wrap your replacement function in
  `__try`/`__except`; the loader's exception guard cannot reach it.
- **Stay fast in `on_frame`.** You're on the render thread inside `Present`,
  and the device pointer can go stale across a display-mode `Reset`.
- **`spawn_3d_object` index_count must be a multiple of 3** (triangle list).
- **`read_memory`/`write_memory` take absolute pointers**, not offsets —
  and always check their `false` return.
