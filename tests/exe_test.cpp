// Runs the SDK's helpers on real executables, without starting the game:
//   exe_test.exe chusanApp.exe
// Only built in the full project: it needs the loader's recipes.
// The exe is mapped like the game (same addresses, nothing in it is run) and
// the helpers get a ModAPI that reads it. One exe per run: each one must be at
// its own preferred address.

#include <chusan/game.h>
#include <chusan/live.h>
#include <chusan/scene.h>
#include <chusan/sound.h>

#include <cstdio>
#include <cstring>
#include <string>

#include "engine.h"

namespace {

ResolvedSet g_sites;
std::uintptr_t Site(const char* name) {
    const auto it = g_sites.found.find(name);
    if (it == g_sites.found.end()) std::printf("      no address for %s\n", name);
    return it == g_sites.found.end() ? 0 : static_cast<std::uintptr_t>(it->second);
}

std::uintptr_t g_base = 0;
std::size_t g_size = 0;
std::uintptr_t g_code = 0, g_code_end = 0;
int g_failed = 0;

void Check(bool ok, const char* what) {
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++g_failed;
}

void Log(const char*, const char* message) { std::printf("      log: %s\n", message); }
std::uintptr_t Base() { return g_base; }

bool Read(const void* address, void* out, std::uint32_t length) {
    __try {
        std::memcpy(out, address, length);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

std::uintptr_t Scan(const char*, const char* pattern, std::uintptr_t start) {
    const std::uint8_t* memory = reinterpret_cast<const std::uint8_t*>(g_base);
    const std::size_t length = chusan::code::length(pattern);
    for (std::uintptr_t i = start > g_code ? start : g_code; i + length <= g_code_end; ++i)
        if (chusan::code::match(memory + i, length, pattern)) return i;
    return 0;
}

std::uint32_t U32(std::uintptr_t address) { return *reinterpret_cast<const std::uint32_t*>(address); }

// Address of the next dword equal to `value` in the read-only data.
std::uintptr_t FindDword(std::uintptr_t from, std::uint32_t value) {
    for (std::uintptr_t a = from; a + 4 <= g_base + g_size; a += 4)
        if (U32(a) == value) return a;
    return 0;
}

std::uintptr_t Vtable(const char* class_name) {
    const std::string name = class_name;  // "projGame::Play" -> ".?AVPlay@projGame@@"
    const std::size_t sep = name.rfind("::");
    const std::string mangled = ".?AV" + name.substr(sep + 2) + "@" + name.substr(0, sep) + "@@";
    std::uintptr_t descriptor = 0;
    for (std::uintptr_t a = g_base + g_code_end; a + mangled.size() + 1 < g_base + g_size && !descriptor; a += 4)
        if (!std::memcmp(reinterpret_cast<const void*>(a), mangled.c_str(), mangled.size() + 1)) descriptor = a - 8;
    if (!descriptor) return 0;
    for (std::uintptr_t a = FindDword(g_base + g_code_end, static_cast<std::uint32_t>(descriptor)); a;
         a = FindDword(a + 4, static_cast<std::uint32_t>(descriptor))) {
        const std::uintptr_t locator = a - 12;
        if (U32(locator) || U32(locator + 4)) continue;  // signature 0, the class's main table
        const std::uintptr_t slot = FindDword(g_base + g_code_end, static_cast<std::uint32_t>(locator));
        if (slot) return slot + 4;
    }
    return 0;
}

int g_hooks = 0;
void* Hook(const char*, std::uintptr_t rva, MidHookCallback, void*) {
    ++g_hooks;
    return rva >= g_code && rva < g_code_end ? &g_hooks : nullptr;
}

// What another mod's hook looks like: a jmp to somewhere outside the game.
void FakeHook(std::uintptr_t address) {
    DWORD old = 0;
    VirtualProtect(reinterpret_cast<void*>(address), 5, PAGE_EXECUTE_READWRITE, &old);
    std::uint8_t* bytes = reinterpret_cast<std::uint8_t*>(address);
    const std::int32_t away = static_cast<std::int32_t>(reinterpret_cast<std::uintptr_t>(&g_hooks) - address - 5);
    bytes[0] = 0xE9;
    std::memcpy(bytes + 1, &away, 4);
}

// The game has no relocation table: it only works at its preferred address
// (0x400000), which Windows usually gives to something else. So the test
// starts itself again, suspended, and takes the place before anything else.
constexpr std::uintptr_t kGameBase = 0x400000;
constexpr std::size_t kReserved = 0x2400000;

int RunWithRoomForTheGame(const char* exe) {
    char self[MAX_PATH];
    GetModuleFileNameA(nullptr, self, MAX_PATH);
    std::string command = std::string("\"") + self + "\" \"" + exe + "\" child";
    for (int attempt = 0; attempt < 50; ++attempt) {
        STARTUPINFOA start{};
        start.cb = sizeof(start);
        PROCESS_INFORMATION child{};
        if (!CreateProcessA(self, &command[0], nullptr, nullptr, TRUE, CREATE_SUSPENDED, nullptr, nullptr, &start, &child))
            break;
        DWORD result = 2;
        const bool room = VirtualAllocEx(child.hProcess, reinterpret_cast<void*>(kGameBase), kReserved, MEM_RESERVE,
                                         PAGE_NOACCESS) != nullptr;
        if (room) {
            ResumeThread(child.hThread);
            WaitForSingleObject(child.hProcess, INFINITE);
            GetExitCodeProcess(child.hProcess, &result);
        } else {
            TerminateProcess(child.hProcess, 2);
        }
        CloseHandle(child.hThread);
        CloseHandle(child.hProcess);
        if (room) return static_cast<int>(result);
    }
    std::printf("could not get the game's address\n");
    return 2;
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::printf("usage: exe_test.exe <chusanApp.exe>\n");
        return 2;
    }
    if (argc == 2) return RunWithRoomForTheGame(argv[1]);
    VirtualFree(reinterpret_cast<void*>(kGameBase), 0, MEM_RELEASE);
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    const HMODULE exe = LoadLibraryExA(argv[1], nullptr, DONT_RESOLVE_DLL_REFERENCES);
    if (!exe) {
        std::printf("cannot map %s (error %lu)\n", argv[1], GetLastError());
        return 2;
    }
    g_base = reinterpret_cast<std::uintptr_t>(exe);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS32*>(
        g_base + reinterpret_cast<const IMAGE_DOS_HEADER*>(g_base)->e_lfanew);
    const IMAGE_SECTION_HEADER* text = IMAGE_FIRST_SECTION(nt);
    g_size = nt->OptionalHeader.SizeOfImage;
    g_code = text->VirtualAddress;
    g_code_end = g_code + text->Misc.VirtualSize;
    std::printf("%s: mapped at 0x%X, build 0x%lX\n", argv[1], static_cast<unsigned>(g_base),
                nt->FileHeader.TimeDateStamp);

    ModAPI api{};
    api.struct_version = sizeof(api);
    api.log = &Log;
    api.read_memory = &Read;
    api.scan_pattern = &Scan;
    api.get_module_base = &Base;
    api.resolve_class_vtable = &Vtable;
    api.install_mid_hook = &Hook;
    g_sites = ResolveAll(LoadPeImageFromFile(argv[1]), LoadRecipes(RECIPES));
    for (const auto& [name, why] : g_sites.failed) std::printf("FAIL  recipe %s: %s\n", name.c_str(), why.c_str());
    g_failed += static_cast<int>(g_sites.failed.size());
    api.resolve_recipe = &Site;

    using namespace chusan;
    Check(gameplay::judged_site(&api, "t") && gameplay::gauge_delta_site(&api, "t") && gameplay::note_report_site(&api, "t"),
          "gameplay: judgement, gauge and note report");
    gameplay::PlayingUpdate playing;
    Check(gameplay::find_playing_update(&api, "t", playing), "gameplay: playing update is found");
    const std::uintptr_t update = playing.start;

    const sound::Api sound_api = sound::resolve(&api, "t");
    Check(sound_api.ok() && sound_api.set_paused && sound_api.stop && sound_api.stop_all, "sound: every function found");

    statemachine::Layout play;
    Check(statemachine::resolve(&api, "projGame::Play", play) && play.state_off != play.next_off,
          "statemachine: projGame::Play");
    Check(scene::follow(&api, "t", nullptr, nullptr) && g_hooks == 3 && scene::follower.machines[0].hooked &&
              scene::follower.machines[1].hooked,
          "scene: attract, login and credit are followed");
    const std::uintptr_t enter[3] = {scene::follower.machines[0].layout.init_fn,
                                     scene::follower.machines[1].layout.init_fn,
                                     scene::follower.machines[2].layout.init_fn};
    Check(enter[0] != enter[1] && enter[1] != enter[2] && enter[0] != enter[2], "scene: three different functions");
    for (const std::uintptr_t fn : enter) {
        // push ebx; mov ebx,ecx; push ebp; push esi: 5 bytes that can be moved
        std::uint8_t head[5] = {};
        Check(code::read_original(&api, fn, head, 5) && code::match(head, 5, "53 8B D9 55 56"),
              "scene: a hook fits at the start of the function");
    }

    live::Reader live;
    Check(live.resolve(&api, "t") && live.layout.timing_off, "live: counters and FAST / LATE");
    std::printf("      first +%u, stride %u, types %u, kinds +0x%X, timing +0x%X\n", live.layout.first,
                live.layout.stride, live.layout.types, live.layout.kind_off, live.layout.timing_off);

    // The ready-made functions, as a mod calls them.
    mod::detail::g_api = &api;
    mod::detail::g_name = "t";
    game::detail::ScoreBoard board;
    Check(game::detail::resolve_score(board) && board.maximum == 1010000 && board.loss_offset, "game: change_score");
    Check(game::change_score([](const game::Score& score) { return score.current; }), "game: change_score, hooked");
    Check(game::change_judgement([](game::Judgement judgement) { return judgement; }), "game: change_judgement");
    Check(game::change_gauge([](const game::GaugeChange& change) { return change.after; }), "game: change_gauge");
    for (const char* place : {"result_time_1", "result_time_2"}) {
        std::uint32_t milliseconds = 0;
        Check(code::read_original(&api, code::site(&api, place), &milliseconds, 4) && milliseconds == 15000,
              "game: set_result_screen_time");
    }
    Check(game::enable_restart(), "game: enable_restart");
    std::printf("      sync +0x%X, modes +0x%X +0x%X +0x%X\n", game::detail::track.modes.sync,
                game::detail::track.modes.life[0], game::detail::track.modes.life[1],
                game::detail::track.modes.life[2]);
    sound::Mixer mixer;
    Check(mixer.resolve(&api, "t"), "sound: the mixer");

    // Same again after other mods hooked the places they usually hook.
    const std::uintptr_t tick_thunk = U32(play.vtable + play.tick_slot * 4);
    const std::uintptr_t init_thunk = U32(play.vtable + play.init_slot * 4);
    FakeHook(tick_thunk);
    FakeHook(init_thunk);
    FakeHook(play.tick_fn);
    FakeHook(update);
    FakeHook(playing.hook);
    statemachine::Layout hooked;
    Check(statemachine::resolve(&api, "projGame::Play", hooked) && hooked.init_fn == play.init_fn &&
              hooked.tick_fn == play.tick_fn,
          "statemachine: same result when another mod hooked it");
    live::Reader live_again;
    Check(live_again.resolve(&api, "t") && live_again.holder == live.holder && live_again.ended_fn == live.ended_fn,
          "live: same result when another mod hooked it");

    Check(game::enable_restart(), "game: enable_restart when another mod hooked it");

    std::uint8_t byte = 0;
    Check(!code::read_original(&api, reinterpret_cast<std::uintptr_t>(&g_hooks), &byte, 1),
          "read_original: refuses an address outside the game");

    std::printf(g_failed ? "%d FAILED\n" : "all passed\n", g_failed);
    return g_failed;
}
