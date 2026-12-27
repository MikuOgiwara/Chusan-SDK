// Header-only helpers to read game code: byte patterns, unique scans, call
// targets, jmp thunks, RVA <-> file offset. Everything a mod needs to derive
// an address or an offset from the code instead of hardcoding it.
// Rules for placing a mid-hook, and what ctx.esp is: sdk/docs/CODE.md.

#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include "modapi.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace chusan::code {

inline int nibble(char c) {
    return c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10 : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}

// Byte pattern with "??" wildcards, same syntax as ModAPI::scan_pattern.
// Pure: usable in unit tests against bytes dumped from the executables.
inline bool match(const std::uint8_t* bytes, std::size_t size, const char* pattern) {
    std::size_t i = 0;
    for (const char* p = pattern; *p;) {
        if (*p == ' ') {
            ++p;
            continue;
        }
        if (i >= size) return false;
        if (p[0] == '?' && p[1] == '?') {
            p += 2;
        } else {
            const int hi = nibble(p[0]), lo = nibble(p[1]);
            if (hi < 0 || lo < 0 || bytes[i] != static_cast<std::uint8_t>(hi * 16 + lo)) return false;
            p += 2;
        }
        ++i;
    }
    return true;
}

// Number of bytes a pattern covers.
inline std::size_t length(const char* pattern) {
    std::size_t n = 0;
    for (const char* p = pattern; *p;) {
        if (*p == ' ') {
            ++p;
            continue;
        }
        p += 2;
        ++n;
    }
    return n;
}

inline std::uint32_t u32(const std::uint8_t* bytes) {
    std::uint32_t v;
    std::memcpy(&v, bytes, 4);
    return v;
}

inline bool read(const ModAPI* api, std::uintptr_t address, void* out, std::size_t size) {
    return address && api->read_memory(reinterpret_cast<const void*>(address), out, static_cast<std::uint32_t>(size));
}

template <typename T>
T read(const ModAPI* api, std::uintptr_t address) {
    T value{};
    read(api, address, &value, sizeof(T));
    return value;
}

template <typename T>
bool write(const ModAPI* api, std::uintptr_t address, const T& value) {
    return address && api->write_memory(reinterpret_cast<void*>(address),
                                        reinterpret_cast<const std::uint8_t*>(&value), sizeof(T));
}

// Address of a place of the game the loader knows by name (docs/RECIPES.md), 0
// when this loader or this build does not have it; the loader logs why.
// Prefer it to a pattern: a new version of the game is then repaired by a new
// loader, without rebuilding the mods, and other mods' hooks cannot hide it.
inline std::uintptr_t site(const ModAPI* api, const char* name) {
    const bool has = api->struct_version >= offsetof(ModAPI, resolve_recipe) + sizeof(void*) && api->resolve_recipe;
    return has ? api->resolve_recipe(name) : 0;
}

// Absolute address of the only match of a pattern, 0 when it is absent or
// matches more than once. A signature that is not unique is not a signature.
inline std::uintptr_t scan_unique(const ModAPI* api, const char* mod_name, const char* pattern) {
    const std::uintptr_t rva = api->scan_pattern(mod_name, pattern, 0);
    if (!rva || api->scan_pattern(mod_name, pattern, rva + 1)) return 0;
    return api->get_module_base() + rva;
}

// scan_unique restricted to [start_rva, end_rva): "this pattern, inside this
// function". Both bounds are RVAs; two matches inside the range give 0.
inline std::uintptr_t scan_unique_in(const ModAPI* api, const char* mod_name, const char* pattern,
                                     std::uintptr_t start_rva, std::uintptr_t end_rva) {
    const std::uintptr_t rva = api->scan_pattern(mod_name, pattern, start_rva);
    if (!rva || rva >= end_rva) return 0;
    const std::uintptr_t next = api->scan_pattern(mod_name, pattern, rva + 1);
    if (next && next < end_rva) return 0;
    return api->get_module_base() + rva;
}

// RVA -> raw file offset from the running image's section table, 0 when the
// file holds no byte for it. ModAPI::apply_patch takes a file offset.
inline std::uintptr_t rva_to_file_offset(const ModAPI* api, std::uintptr_t rva) {
    const std::uintptr_t base = api->get_module_base();
    const std::uint32_t pe = read<std::uint32_t>(api, base + 0x3C);
    const std::uint16_t sections = read<std::uint16_t>(api, base + pe + 6);
    const std::uint16_t optional_size = read<std::uint16_t>(api, base + pe + 20);
    const std::uintptr_t table = base + pe + 24 + optional_size;
    for (std::uint16_t i = 0; i < sections; ++i) {
        const std::uintptr_t s = table + i * 40u;
        const std::uint32_t virtual_address = read<std::uint32_t>(api, s + 12);
        const std::uint32_t raw_size = read<std::uint32_t>(api, s + 16);
        const std::uint32_t raw_offset = read<std::uint32_t>(api, s + 20);
        if (rva >= virtual_address && rva < virtual_address + raw_size) return rva - virtual_address + raw_offset;
    }
    return 0;
}

// The game's own bytes at an absolute address, as they are in chusanApp.exe on
// disk: what a hook or a patch placed by any mod changed in memory is not
// seen. False outside the game's image. Absolute addresses inside the bytes
// are valid as they are (the game is always loaded at its preferred base).
// Not from inside an asset resolver: the first call opens the exe.
inline bool read_original(const ModAPI* api, std::uintptr_t address, void* out, std::size_t size) {
    static const HANDLE file = [api] {
        wchar_t path[MAX_PATH] = {};
        GetModuleFileNameW(reinterpret_cast<HMODULE>(api->get_module_base()), path, MAX_PATH);
        return CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                           OPEN_EXISTING, 0, nullptr);
    }();
    const std::uintptr_t base = api->get_module_base();
    if (file == INVALID_HANDLE_VALUE || address < base || !size) return false;
    const std::uintptr_t first = rva_to_file_offset(api, address - base);
    const std::uintptr_t last = rva_to_file_offset(api, address - base + size - 1);
    if (!first || last != first + size - 1) return false;
    OVERLAPPED at{};
    at.Offset = static_cast<DWORD>(first);
    DWORD got = 0;
    return ReadFile(file, out, static_cast<DWORD>(size), &got, &at) && got == size;
}

// Follows `jmp rel32` thunks (the game calls most functions through one).
// Reads the original bytes: a thunk hooked by another mod is still followed to
// the game's function, not into that mod's hook.
inline std::uintptr_t follow_jumps(const ModAPI* api, std::uintptr_t address) {
    for (int i = 0; i < 8; ++i) {
        std::uint8_t op = 0;
        std::int32_t rel = 0;
        if (!read_original(api, address, &op, 1) || op != 0xE9 || !read_original(api, address + 1, &rel, 4)) return address;
        address = address + 5 + static_cast<std::uintptr_t>(rel);
    }
    return address;
}

// Target of the `call rel32` at `call` (original bytes), thunks followed; 0 if
// it is not one.
inline std::uintptr_t call_target(const ModAPI* api, std::uintptr_t call) {
    std::uint8_t op = 0;
    std::int32_t rel = 0;
    if (!read_original(api, call, &op, 1) || op != 0xE8 || !read_original(api, call + 1, &rel, 4)) return 0;
    return follow_jumps(api, call + 5 + static_cast<std::uintptr_t>(rel));
}

// Verified in-place patch at an absolute address: the current bytes are read
// and given to apply_patch as "original". True when the bytes are already
// the wanted ones. No undo: patch the old bytes back to restore.
inline bool patch(const ModAPI* api, const char* mod_name, const char* label, std::uintptr_t address,
                  const void* bytes, std::uint32_t size) {
    std::uint8_t current[64];
    if (!address || !size || size > sizeof(current) || !read(api, address, current, size)) return false;
    if (std::memcmp(current, bytes, size) == 0) return true;
    const std::uintptr_t offset = rva_to_file_offset(api, address - api->get_module_base());
    return offset && api->apply_patch(mod_name, label, offset, current, static_cast<const std::uint8_t*>(bytes), size);
}

} // namespace chusan::code
