// Small header-only helpers: formatted logging, "does this loader have X",
// reverse RTTI lookup (vtable -> class name).

#pragma once

#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include "code.h"
#include "modapi.h"

namespace chusan {

// printf-style api->log.
inline void logf(const ModAPI* api, const char* mod_name, const char* fmt, ...) {
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    api->log(mod_name, buf);
}

} // namespace chusan

// True when the loader's ModAPI is new enough to hold `field`; reading a
// member past struct_version reads garbage. Example:
//   if (!CHUSAN_HAS(api, resolve_recipe)) return;
#define CHUSAN_HAS(api, field) \
    ((api)->struct_version >= offsetof(ModAPI, field) + sizeof(((ModAPI*)nullptr)->field))

namespace chusan::rtti {

// ".?AVAirNote@projView@@" -> "projView::AirNote". False for anything that is
// not a plain class/struct name (templates, anonymous namespaces).
inline bool demangle(const char* raw, char* out, std::size_t out_size) {
    if (raw[0] != '.' || raw[1] != '?' || raw[2] != 'A' || (raw[3] != 'V' && raw[3] != 'U')) return false;
    const char* parts[16];
    std::size_t len[16], count = 0, total = 0;
    const char* p = raw + 4;
    while (*p && *p != '@' && count < 16) {
        const char* start = p;
        while (*p && *p != '@') {
            if (*p == '?') return false;
            ++p;
        }
        if (*p != '@') return false;
        parts[count] = start;
        len[count] = static_cast<std::size_t>(p - start);
        total += len[count] + 2;
        ++count;
        ++p;
    }
    if (!count || *p != '@' || total - 2 >= out_size) return false;
    std::size_t at = 0;
    for (std::size_t i = count; i-- > 0;) {
        for (std::size_t k = 0; k < len[i]; ++k) out[at++] = parts[i][k];
        if (i) {
            out[at++] = ':';
            out[at++] = ':';
        }
    }
    out[at] = 0;
    return true;
}

// Reverse of ModAPI::resolve_class_vtable: the plain name of the class whose
// vtable is at `vtable` (x86 MSVC: complete-object-locator at vtable[-1]).
// Typical use: name the class of an object found in a register,
// `class_name(api, code::read<std::uint32_t>(api, ctx.ecx), buf, sizeof(buf))`.
inline bool class_name(const ModAPI* api, std::uintptr_t vtable, char* out, std::size_t out_size) {
    const std::uintptr_t locator = code::read<std::uint32_t>(api, vtable - 4);
    const std::uintptr_t descriptor = locator ? code::read<std::uint32_t>(api, locator + 12) : 0;
    char raw[128] = {};
    if (!descriptor || !code::read(api, descriptor + 8, raw, sizeof(raw) - 1)) return false;
    return demangle(raw, out, out_size);
}

} // namespace chusan::rtti
