// Card reader (Aime/FeliCa) control for projSys::AimeAccess: start/poll/stop
// a scan from any game state, callable on the game thread. Built on
// ModAPI::resolve_recipe - every function degrades to false/no-op when the
// running build did not resolve the recipe set.
//
// Usage notes:
// - Do not call from ModOnLoad: the projSys::System singleton is created
//   during game boot. First call must happen once the game is running
//   (instance() returns nullptr until then, and retries).
// - start_scan issues the same request the login flow makes
//   (AimeAccess::beginScan(1,1,1)); it returns false while the reader is
//   busy. While a scan runs, is_scanning is true and confirm() becomes
//   != 0 once a card is detected. Always stop_scan when done so the
//   game's own login finds a clean reader.
// - Do NOT call confirm()/is_scanning() every frame while waiting: it ends
//   each read after ~2 s and no card is ever seen. Poll
//   card_detected_like_login() instead, exactly as the login screen does.
// - Never call amdaemon::ctrl::AimeCtrl::start directly with a command
//   above 1: the enum only has values 0/1 and anything else hits a game
//   assertion. All game code goes through AimeAccess; do the same.
// Full semantics: sdk/docs/AIME.md.

#pragma once

#include <cstdint>
#include <cstddef>
#include "modapi.h"
#include "glue.h"

namespace chusan::aime {

namespace detail {

inline bool has_resolve_recipe(const ModAPI* api) {
    return api->struct_version >= offsetof(ModAPI, resolve_recipe) + sizeof(void*);
}

inline std::uintptr_t recipe(const ModAPI* api, const char* name) {
    return has_resolve_recipe(api) ? api->resolve_recipe(name) : 0;
}

inline std::uint32_t read_u32(const ModAPI* api, std::uintptr_t address, bool* ok) {
    std::uint32_t v = 0;
    if (!api->read_memory(reinterpret_cast<const void*>(address), &v, sizeof(v))) {
        *ok = false;
    }
    return v;
}

} // namespace detail

// projSys::AimeAccess instance (embedded in the projSys::System singleton),
// nullptr while unavailable (early boot or unresolved recipes). The resolved
// pointer is cached once the singleton exists.
inline void* instance(const ModAPI* api) {
    static void* cached = nullptr;
    if (cached) {
        return cached;
    }
    std::uintptr_t slot_insn = detail::recipe(api, "system_instance_insn");
    std::uintptr_t off_insn = detail::recipe(api, "aime_access_offset_insn");
    if (!slot_insn || !off_insn) {
        return nullptr;
    }
    bool ok = true;
    // slot_insn is `mov [slot], eax`: imm32 at +1 = link-time slot VA.
    std::uint32_t slot_va = detail::read_u32(api, slot_insn + 1, &ok);
    // off_insn is `add ecx, offset`: imm32 at +2 = AimeAccess offset in System.
    std::uint32_t offset = detail::read_u32(api, off_insn + 2, &ok);
    if (!ok) {
        return nullptr;
    }
    std::uintptr_t slot = api->get_module_base() + (slot_va - 0x400000);
    std::uint32_t system = detail::read_u32(api, slot, &ok);
    if (!ok || !system) {
        return nullptr; // singleton not created yet - retry on next call
    }
    cached = reinterpret_cast<void*>(system + offset);
    return cached;
}

inline bool available(const ModAPI* api) {
    return instance(api) != nullptr;
}

// Starts a card read. This is the exact request the login flow issues
// (AimeAccess::beginScan(1,1,1)): the internal command machine ends in
// AimeCtrl::start(0, AimeCommand 1) and blinks the LED. false = reader
// busy or recipes unavailable.
inline bool start_scan(const ModAPI* api) {
    void* self = instance(api);
    std::uintptr_t fn = detail::recipe(api, "aime_begin_scan");
    if (!self || !fn) {
        return false;
    }
    return call_at<bool>(fn, self, 1, 1, 1);
}

// Raw form of start_scan for the rare cases that need another mode.
// mode selects the AimeCommand (1 -> command 1, 0 -> command 0); the two
// flags are stored on the AimeAccess object (+0x51/+0x52, e.g. LED/beep
// behavior). Login always passes (1,1,1).
inline bool begin_scan(const ModAPI* api, std::uint8_t mode, std::uint8_t flag1, std::uint8_t flag2) {
    void* self = instance(api);
    std::uintptr_t fn = detail::recipe(api, "aime_begin_scan");
    if (!self || !fn) {
        return false;
    }
    return call_at<bool>(fn, self, mode, flag1, flag2);
}

// Restart variant: only works while a confirm from a previous read is
// still pending (it accepts the confirm and re-posts the scan command).
// Returns false otherwise - this cannot start a fresh scan.
inline bool rescan(const ModAPI* api) {
    void* self = instance(api);
    std::uintptr_t fn = detail::recipe(api, "aime_start_scan");
    if (!self || !fn) {
        return false;
    }
    return call_at<bool>(fn, self);
}

// Aborts the read and resets the reader (same cleanup login runs on exit).
inline void stop_scan(const ModAPI* api) {
    void* self = instance(api);
    std::uintptr_t fn = detail::recipe(api, "aime_stop_scan");
    if (self && fn) {
        call_at<void>(fn, self);
    }
}

// A reader command is in flight.
inline bool is_scanning(const ModAPI* api) {
    void* self = instance(api);
    std::uintptr_t fn = detail::recipe(api, "aime_is_scanning");
    if (!self || !fn) {
        return false;
    }
    return call_at<bool>(fn, self);
}

// aime::Reader::Confirm: 0 = nothing detected, != 0 = card present.
inline int confirm(const ModAPI* api) {
    void* self = instance(api);
    std::uintptr_t fn = detail::recipe(api, "aime_get_confirm");
    if (!self || !fn) {
        return 0;
    }
    return call_at<int>(fn, self);
}

inline bool card_detected(const ModAPI* api) {
    return confirm(api) != 0;
}

// Offset of the flag object inside AimeAccess that login checks before
// anything else, read at runtime from login's own code
// (`mov ebx,[esi+0xA0]; add ebx,<imm8>; mov ecx,ebx; call; cmp al,1; jne;
// mov ecx,[esi+0xA0]; call` in projGame::Entry's WaitAimeInLoop update).
// Signature unique on 2.47 and 2.50; kLoginFlagOffset is the fallback.
constexpr std::uint32_t kLoginFlagOffset = 0x54;

inline std::uint32_t login_flag_offset(const ModAPI* api) {
    static std::uint32_t cached = 0;
    if (cached) {
        return cached;
    }
    cached = kLoginFlagOffset;
    std::uintptr_t rva = api->scan_pattern("chusan::aime",
        "8B 9E A0 00 00 00 83 C3 ?? 8B CB E8 ?? ?? ?? ?? 3C 01 0F 85 ?? ?? ?? ?? "
        "8B 8E A0 00 00 00 E8", 0);
    if (rva) {
        std::uint8_t imm = 0;
        if (api->read_memory(reinterpret_cast<const void*>(api->get_module_base() + rva + 8), &imm, 1) && imm) {
            cached = imm;
        }
    }
    return cached;
}

// Plain memory read, no call into the game: safe to poll every frame.
// 1 once the reader has something to report for the running scan.
inline int login_flag(const ModAPI* api) {
    void* self = instance(api);
    if (!self) {
        return -1;
    }
    std::uint8_t flag = 0;
    if (!api->read_memory(static_cast<std::uint8_t*>(self) + login_flag_offset(api), &flag, 1)) {
        return -1;
    }
    return flag;
}

// Login's own decision, to poll every frame after start_scan: touches the
// game only once login_flag() is 1, then card = !is_scanning() || confirm() != 0.
inline bool card_detected_like_login(const ModAPI* api) {
    if (login_flag(api) != 1) {
        return false;
    }
    if (!is_scanning(api)) {
        return true;
    }
    return confirm(api) != 0;
}

} // namespace chusan::aime
