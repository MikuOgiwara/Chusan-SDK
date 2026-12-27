// Header-only helpers on top of modapi.h. The game is 32-bit: its member
// functions are __thiscall (this in ecx), reproduced here with __fastcall
// (ecx = this, edx = dummy). This trick does not work for methods that take
// float/double parameters or return structs by value - call those from a
// mid-hook context instead (see docs/RTTI.md).

#pragma once

#include <excpt.h>
#include <cstdint>
#include "modapi.h"

namespace chusan {

inline void* vtable_entry(std::uintptr_t vtable, std::uint32_t index) {
    return reinterpret_cast<void**>(vtable)[index];
}

// Virtual method of a class resolved by name:
//   auto vt = api->resolve_class_vtable("sea::Camera");
//   chusan::call_virtual<void>(vt, 3, instance);
template <typename Ret, typename... Args>
Ret call_virtual(std::uintptr_t vtable, std::uint32_t index, void* self, Args... args) {
    using Fn = Ret(__fastcall*)(void*, void*, Args...);
    return reinterpret_cast<Fn>(vtable_entry(vtable, index))(self, nullptr, args...);
}

// Non-virtual member function at a known RVA (from scan_pattern or notes):
template <typename Ret, typename... Args>
Ret call_member(const ModAPI* api, std::uintptr_t rva, void* self, Args... args) {
    using Fn = Ret(__fastcall*)(void*, void*, Args...);
    auto fn = reinterpret_cast<Fn>(api->get_module_base() + rva);
    return fn(self, nullptr, args...);
}

// Free/static function at a known RVA:
template <typename Ret, typename... Args>
Ret call_function(const ModAPI* api, std::uintptr_t rva, Args... args) {
    using Fn = Ret(__cdecl*)(Args...);
    return reinterpret_cast<Fn>(api->get_module_base() + rva)(args...);
}

// Member function at an absolute runtime address (from resolve_recipe):
template <typename Ret, typename... Args>
Ret call_at(std::uintptr_t address, void* self, Args... args) {
    using Fn = Ret(__fastcall*)(void*, void*, Args...);
    return reinterpret_cast<Fn>(address)(self, nullptr, args...);
}

// Runs fn() under an SEH guard: false if it faulted (bad pointer, freed
// object...), the game keeps running. Wrap any call to a game function:
//   int r = 0;
//   if (!chusan::guarded([&] { r = chusan::call_at<int>(addr, self, 1); })) return;
// fn must hold no C++ object needing destruction (MSVC C2712): captures by
// reference and plain locals only.
template <typename Fn>
bool guarded(Fn fn) {
    __try {
        fn();
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

} // namespace chusan
