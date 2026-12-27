// The easy way to write a mod, without boilerplate. Include this one header.
//
//   #include <chusan/mod.h>
//   using namespace chusan;
//
//   CHUSAN_MOD("my_mod") {                   // runs once, when the game starts
//       if (!mod::enabled()) return;         // [my_mod] enabled=0 turns it off
//       const int speed = mod::setting("speed", 400);
//       mod::log("hello, speed=%d", speed);
//   }
//
// It only wraps modapi.h: mod::api() is the plain ModAPI, for everything else.
// Use CHUSAN_MOD in one .cpp file only, and do not write ModOnLoad yourself.
//
// The name is your prefix in the log, your section in
// mods\modLoaderConfig.ini and the name of your folder (mods\my_mod\).

#pragma once

#include <cstdarg>
#include <cstdio>
#include <string>
#include "code.h"
#include "glue.h"
#include "modapi.h"
#include "util.h"

namespace chusan::mod {

namespace detail {
inline const ModAPI* g_api = nullptr;
inline const char* g_name = "";
} // namespace detail

inline const ModAPI* api() { return detail::g_api; }
inline const char* name() { return detail::g_name; }

// printf-style line in the log (cut after about 1000 characters).
inline void log(const char* fmt, ...) {
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    api()->log(name(), buf);
}

// A setting the player can change in mods\modLoaderConfig.ini, section
// [<name>]. It is written there with its default the first time it is read.
inline int setting(const char* key, int default_value) {
    return api()->get_config_int(name(), key, default_value);
}

inline std::string setting(const char* key, const char* default_value) {
    char buf[512] = {};
    api()->get_config_string(name(), key, default_value, buf, sizeof(buf));
    return buf;
}

// The "enabled" setting, 1 by default.
inline bool enabled() { return setting("enabled", 1) != 0; }

// Your own folder: "...\mods\<name>\", with the final backslash. It is not
// created for you. Never rely on the current directory.
inline std::string folder() {
    char path[MAX_PATH] = {};
    HMODULE self = nullptr;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<const char*>(&detail::g_api), &self);
    GetModuleFileNameA(self, path, MAX_PATH);
    std::string out = path;
    out.resize(out.find_last_of('\\') + 1);
    return out + name() + "\\";
}

// Address of the only place in the game that matches the pattern, 0 if there
// is none or several (logged). About 30 ms: call it at load, keep the result.
inline std::uintptr_t find(const char* pattern) {
    const std::uintptr_t address = code::scan_unique(api(), name(), pattern);
    if (!address) log("pattern absent, or found more than once: %s", pattern);
    return address;
}

// Calls `callback` each time the game reaches `address`. Takes an address as
// find() gives it: no RVA conversion to do. Where a hook can go: docs/CODE.md.
inline bool hook(std::uintptr_t address, MidHookCallback callback, void* user_data = nullptr) {
    return address && api()->install_mid_hook(name(), address - api()->get_module_base(), callback, user_data);
}

// Replaces bytes of the game's code (write_memory cannot: code is read-only).
inline bool patch(const char* label, std::uintptr_t address, const void* bytes, std::uint32_t size) {
    return code::patch(api(), name(), label, address, bytes, size);
}

// A keyboard key. pressed() is true once per press, and only while the game
// window is in front. Poll it from on_frame. The code is a Windows virtual
// key: VK_F6, 'R' ...
class Key {
public:
    explicit Key(int virtual_key = 0) : key_(virtual_key) {}

    bool pressed() {
        const bool down = key_ > 0 && key_ < 256 && (GetAsyncKeyState(key_) & 0x8000) != 0;
        const bool hit = down && !down_ && game_in_front();
        down_ = down;
        return hit;
    }

private:
    static bool game_in_front() {
        DWORD process = 0;
        GetWindowThreadProcessId(GetForegroundWindow(), &process);
        return process == GetCurrentProcessId();
    }

    int key_;
    bool down_ = false;
};

} // namespace chusan::mod

#define CHUSAN_MOD(mod_name_text)                                                       \
    static void ChusanModMain();                                                        \
    extern "C" __declspec(dllexport) void ModOnLoad(const ModAPI* loader_api) {         \
        chusan::mod::detail::g_api = loader_api;                                        \
        chusan::mod::detail::g_name = mod_name_text;                                    \
        ChusanModMain();                                                                \
    }                                                                                   \
    static void ChusanModMain()
