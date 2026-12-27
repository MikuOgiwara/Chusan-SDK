// earth::StateMachine<T>: every game sequence (projGame::Play, PlayMusic,
// PowerOnTest ...) is one. Its field offsets and its "enter the state" slot
// are read from the class's own "apply the requested transition" function,
// found by shape among the vtable slots - nothing is assumed per build.
// How the machine works and how to drive it: sdk/docs/CODE.md.

#pragma once

#include <cstdint>
#include <cstdio>
#include "code.h"
#include "modapi.h"
#include "util.h"

namespace chusan::statemachine {

// The slot that applies a transition:
//   cmp dword [esi+next],0; jl return
//   call [vt+term]; mov eax,[esi+next]; mov ecx,esi; mov [esi+state],eax
//   mov dword [esi+..],0; mov dword [esi+next],-1; call [vt+init]
inline constexpr const char* kTickPattern =
    "56 8B F1 83 7E ?? 00 7C ?? 8B 06 57 FF 50 ?? 8B 46 ?? 8B CE 89 46 ?? 8B 06 C7 46 ?? 00 00 00 00 "
    "C7 46 ?? FF FF FF FF FF 50 ??";
inline constexpr std::size_t kTickLength = 42;

struct Layout {
    std::uint32_t state_off = 0;  // current state id
    std::uint32_t next_off = 0;   // requested state id, -1 = none
    std::uint32_t tick_slot = 0;  // applies the request: leave, state = next, enter
    std::uint32_t term_slot = 0;  // "leave the state" dispatcher
    std::uint32_t init_slot = 0;  // "enter the state" dispatcher
    std::uintptr_t vtable = 0;
    std::uintptr_t tick_fn = 0;   // absolute, jmp thunks followed
    std::uintptr_t init_fn = 0;
};

// Pure part, unit-testable on bytes dumped from the executables.
inline bool parse_tick(const std::uint8_t* c, std::size_t n, Layout& out) {
    if (n < kTickLength || !code::match(c, n, kTickPattern)) return false;
    if (c[5] != c[17] || c[5] != c[34] || c[5] >= 0x80 || c[22] >= 0x80 || c[14] % 4 || c[41] % 4) return false;
    out.next_off = c[5];
    out.state_off = c[22];
    out.term_slot = c[14] / 4;
    out.init_slot = c[41] / 4;
    return out.state_off != out.next_off;
}

// Layout of the state machine class `class_name` ("projGame::PlayMusic").
inline bool resolve(const ModAPI* api, const char* class_name, Layout& out) {
    const std::uintptr_t vtable = api->resolve_class_vtable(class_name);
    const std::uintptr_t base = api->get_module_base();
    if (!vtable) return false;
    for (std::uint32_t slot = 0; slot < 16; ++slot) {
        const std::uint32_t entry = code::read<std::uint32_t>(api, vtable + slot * 4);
        if (entry < base) break;
        const std::uintptr_t fn = code::follow_jumps(api, entry);
        std::uint8_t bytes[kTickLength] = {};
        if (!code::read_original(api, fn, bytes, sizeof(bytes)) || !parse_tick(bytes, sizeof(bytes), out)) continue;
        out.vtable = vtable;
        out.tick_slot = slot;
        out.tick_fn = fn;
        out.init_fn = code::follow_jumps(api, code::read<std::uint32_t>(api, vtable + out.init_slot * 4));
        return out.init_fn > base;
    }
    return false;
}

inline std::int32_t state(const ModAPI* api, const Layout& l, std::uintptr_t machine) {
    std::int32_t v = -1;
    code::read(api, machine + l.state_off, &v, sizeof(v));
    return v;
}

// Asks for a transition: the machine leaves its state and enters `next` by
// itself on its next tick. The clean way to move a sequence.
inline bool request(const ModAPI* api, const Layout& l, std::uintptr_t machine, std::int32_t next) {
    return code::write(api, machine + l.next_off, next);
}

struct Trace {
    const ModAPI* api;
    const char* mod;
    Layout layout;
    char name[96];
};

inline void trace_entered(RegisterContext& ctx, void* user) {
    const Trace* t = static_cast<const Trace*>(user);
    logf(t->api, t->mod, "%s: entered state %d", t->name, state(t->api, t->layout, ctx.ecx));
}

// Logs every state the machine `class_name` enters ("projGame::PowerOnTest:
// entered state 3"). Hooks the shared enter dispatcher: another mod hooking
// the same site breaks it (docs/CODE.md, "Two mods on one site").
inline bool trace(const ModAPI* api, const char* mod_name, const char* class_name) {
    Layout l;
    if (!resolve(api, class_name, l)) return false;
    Trace* t = new Trace{api, mod_name, l, {}};
    std::snprintf(t->name, sizeof(t->name), "%s", class_name);
    return api->install_mid_hook(mod_name, l.init_fn - api->get_module_base(), &trace_entered, t) != nullptr;
}

} // namespace chusan::statemachine
