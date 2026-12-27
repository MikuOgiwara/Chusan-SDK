// Shared API surface handed to every mod DLL by mod_loader.dll.
//
// A mod is any DLL dropped into the game's mods/ folder; the loader
// LoadLibrary()'s it, then calls its exported ModOnLoad once with a ModAPI*.
// Full documentation for every member: sdk/docs/API.md (MAKING_MODS.md for
// the tutorial). This header is declarations only, on purpose.
//
// Binary contract: both structs are additive-only - fields are appended,
// never moved; struct_version (= sizeof) says what the loader provides.

#pragma once

#include <cstdint>

extern "C" {

enum class Difficulty : int {
    Basic = 0,
    Advanced = 1,
    Expert = 2,
    Master = 3,
    Ultima = 4,
    Unknown = -1,
};

struct TrackResult {
    std::uint32_t struct_version; // sizeof(TrackResult), set by the loader

    int music_id;
    Difficulty difficulty;
    int total_notes;
    int miss;
    int attack;
    int justice;
    int justice_critical; // derived: total_notes - justice - attack - miss
    int max_combo;

    // V2
    int score;             // 0..1,010,000
    int rate_tap;          // hundredths of a percent (8866 = 88.66%)
    int rate_hold;
    int rate_slide;
    int rate_air;
    int rate_flick;
    std::uint32_t flags;   // bit0 fullCombo, bit1 allJustice, bit2 clear,
                           // bit3 newRecord, bit4 continueUsed, bit5 freeToPlay

    // V2.1
    int track;             // 1-based index within the credit
    int rank;
    int max_chain;
    int player_rating;
    int event_id;
    int character_id;
    int skill_id;
    int play_kind;
    int full_chain_kind;
};

using TrackEndedCallback = void (*)(const TrackResult* result, void* user_data);
using TrackStartedCallback = void (*)(void* user_data);

enum class Screen : int {
    Unknown = -1,
    Attract = 0,
    Login = 1,
    SongSelect = 2,
    MapSelect = 3,
    TicketSelect = 4,
    GameStartOptions = 5,
    Loading = 6,
    InGame = 7,
    ResultScreen = 8,
    EndCredit = 9,
};

using ScreenEnteredCallback = void (*)(Screen screen, void* user_data);

// body/endpoint valid only for the duration of the callback; body not
// necessarily null-terminated; endpoint may be "" - always check.
using NetworkSentCallback = void (*)(const std::uint8_t* body, std::uint32_t body_length,
                                      const char* endpoint, void* user_data);
using NetworkReceivedCallback = void (*)(const std::uint8_t* body, std::uint32_t body_length,
                                          const char* endpoint, void* user_data);

// offset = raw FILE offset into chusanApp.exe (patch-catalog convention).
using ApplyPatchFn = bool (*)(const char* mod_name, const char* patch_name,
                               std::uintptr_t offset,
                               const std::uint8_t* original_bytes,
                               const std::uint8_t* patched_bytes,
                               std::uint32_t length);

// esp writes have no effect (matches the underlying hook library).
struct RegisterContext {
    std::uint32_t eax, ebx, ecx, edx, esi, edi, ebp, esp;
    std::uint32_t eflags;
};

using MidHookCallback = void (*)(RegisterContext& ctx, void* user_data);

// offset = RVA (module base + offset). Observe/tweak registers only.
using InstallMidHookFn = void* (*)(const char* mod_name, std::uintptr_t offset,
                                    MidHookCallback callback, void* user_data);

struct InlineHookResult {
    void* original_function;
    void* hook_handle;
};

// offset = RVA. A crash inside replacement_fn crashes the game: no exception
// guard here - wrap replacement_fn in __try/__except yourself.
using InstallInlineHookFn = InlineHookResult (*)(const char* mod_name, std::uintptr_t offset, void* replacement_fn);

using UninstallHookFn = void (*)(void* hook_handle);

// pattern = space-separated hex bytes with ?/?? wildcards; returns an RVA
// (0 = no match), NOT usable as an apply_patch file offset.
using ScanPatternFn = std::uintptr_t (*)(const char* mod_name, const char* pattern, std::uintptr_t start_offset);

// Absolute addresses; invalid memory returns false instead of crashing.
using ReadMemoryFn = bool (*)(const void* address, void* out_buffer, std::uint32_t length);
using WriteMemoryFn = bool (*)(void* address, const std::uint8_t* data, std::uint32_t length);

// Write a replacement path into out_path to redirect the open, or leave it
// untouched to decline. Never call fopen/CreateFileW/CreateFileA from inside
// a resolver (unbounded recursion) - use get_real_file_size/read_real_file.
using AssetResolverFn = void (*)(const char* real_path, char* out_path,
                                  std::uint32_t out_path_size, void* user_data);
using RegisterAssetResolverFn = bool (*)(AssetResolverFn callback, void* user_data);

using GetRealFileSizeFn = std::uint32_t (*)(const char* path);
using ReadRealFileFn = std::uint32_t (*)(const char* path, std::uint8_t* out_buffer, std::uint32_t buffer_size);

using SetAssetTraceLoggingFn = void (*)(bool enabled);

using GetConfigIntFn = int (*)(const char* mod_name, const char* key, int default_value);
using GetConfigStringFn = void (*)(const char* mod_name, const char* key, const char* default_value,
                                     char* out_value, std::uint32_t out_size);

struct Vertex3D {
    float x, y, z;
    std::uint8_t r, g, b, a;
};

// Proof-of-concept: no despawn, no per-frame update, flat colors only.
using Spawn3DObjectFn = std::uint32_t (*)(const Vertex3D* vertices, std::uint32_t vertex_count,
                                           const std::uint32_t* indices, std::uint32_t index_count,
                                           void* user_data);

// Fires inside the game's Present, on the render thread. d3d9_device is the
// game's IDirect3DDevice9* (as void*; bring your own d3d9 headers).
using FrameCallback = void (*)(void* d3d9_device, void* user_data);

struct ModAPI {
    std::uint32_t struct_version; // sizeof(ModAPI), set by the loader

    void (*log)(const char* mod_name, const char* message);

    bool (*on_track_ended)(TrackEndedCallback callback, void* user_data);
    bool (*get_last_track_result)(TrackResult* out);
    bool (*on_track_started)(TrackStartedCallback callback, void* user_data);
    bool (*on_screen_entered)(ScreenEnteredCallback callback, void* user_data);

    bool (*on_network_sent)(NetworkSentCallback callback, void* user_data);
    bool (*on_network_received)(NetworkReceivedCallback callback, void* user_data);

    ApplyPatchFn apply_patch;

    InstallMidHookFn install_mid_hook;
    InstallInlineHookFn install_inline_hook;
    UninstallHookFn uninstall_hook;

    ScanPatternFn scan_pattern;

    ReadMemoryFn read_memory;
    WriteMemoryFn write_memory;

    RegisterAssetResolverFn register_asset_resolver;
    SetAssetTraceLoggingFn set_asset_trace_logging;
    GetRealFileSizeFn get_real_file_size;
    ReadRealFileFn read_real_file;

    GetConfigIntFn get_config_int;
    GetConfigStringFn get_config_string;

    Spawn3DObjectFn spawn_3d_object;

    bool (*on_frame)(FrameCallback callback, void* user_data);

    // Plain C++ name ("projView::AirNote"), 0 if absent on this build.
    std::uintptr_t (*resolve_class_vtable)(const char* class_name);

    std::uintptr_t (*get_module_base)(void);

    // Named address from the embedded recipe set (recipe-engine/recipes.json,
    // resolved against the running build at startup): absolute runtime
    // address, 0 when the recipe is unknown or failed to resolve. Recipe
    // names and what each points at: sdk/docs/RECIPES.md.
    std::uintptr_t (*resolve_recipe)(const char* recipe_name);

    // Live on/off of a loaded mod, by file name ("score_countdown.dll").
    // Off = its callbacks and mid-hooks are skipped, its inline hooks are
    // disabled and its apply_patch bytes are put back; on = all restored.
    // get_mod_state returns ModState flags; when the mod cannot be switched
    // live, `reason` (may be null) says why. set_mod_active is refused
    // without ModLiveToggle.
    std::uint32_t (*get_mod_state)(const char* file, char* reason, std::uint32_t reason_size);
    bool (*set_mod_active)(const char* file, bool active);
};

enum ModState : std::uint32_t {
    ModLoaded = 1,      // loaded this session
    ModActive = 2,      // loaded and not switched off
    ModLiveToggle = 4,  // set_mod_active works on it
    ModCrashed = 8,     // disabled after a crash, for the whole session
};

// A mod whose effect cannot be undone while the game runs (state set once,
// boot-time patches...) exports this to be switched at restart only:
//   extern "C" __declspec(dllexport) int ModRestartToToggle = 1;
// Mods importing VirtualProtect, CreateThread or LoadLibrary are treated the
// same way: the loader cannot undo what they do outside the API.

// A mod DLL may export this. Signature must match exactly:
//   extern "C" __declspec(dllexport) void ModOnLoad(const ModAPI* api);
using ModOnLoadFn = void (*)(const ModAPI* api);

} // extern "C"
