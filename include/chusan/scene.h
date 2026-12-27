// Which screen the game is on, on every supported build (2.47, 2.50, 2.55).
// Works with any loader and knows more screens than ModAPI::on_screen_entered
// (which needs a loader whose log has a "status:" line outside 2.47).
//
//   void OnScene(chusan::scene::Scene s, int, void*) {
//       if (s == chusan::scene::Scene::Track) { /* a track starts loading */ }
//   }
//   chusan::scene::follow(api, "my_mod", &OnScene, nullptr);   // in ModOnLoad
//
// How: the game runs its attract loop, its login and its credit as three state
// machines. Their classes are found by name, and each "enter a state" function
// is hooked. Full example: examples/04_scenes.

#pragma once

#include <cstdint>
#include "code.h"
#include "modapi.h"
#include "statemachine.h"

namespace chusan::scene {

enum class Scene : int {
    Unknown = -1,
    Attract,            // title / demo loop, nobody is playing
    Login,              // from the card to the start of the credit
    Between,            // between two steps of the credit (continue bonus, tutorial ...)
    CourseSelect,
    MapSelect,
    TicketSelect,
    SongSelect,
    CourseReady,
    LinkedVerseSelect,
    LinkedVerse,
    NetBattle,
    Track,              // loading and playing a track; a retry stays in it
    Result,             // score screen of one track
    TotalResult,        // recap of the credit
    UserBox,
    CreditEnd,          // game over and what comes just before it
};

inline const char* name(Scene s) {
    static const char* const kNames[] = {
        "Attract", "Login", "Between", "CourseSelect", "MapSelect", "TicketSelect", "SongSelect", "CourseReady",
        "LinkedVerseSelect", "LinkedVerse", "NetBattle", "Track", "Result", "TotalResult", "UserBox", "CreditEnd"};
    const int i = static_cast<int>(s);
    return i >= 0 && i < static_cast<int>(sizeof(kNames) / sizeof(kNames[0])) ? kNames[i] : "Unknown";
}

// State id of projGame::Play -> scene. The ids 0..14 are the same on 2.47 and
// 2.50; 2.50 inserted one at 15 and moved the game over to 16, so everything
// from 15 up is one scene.
inline Scene from_play_state(int id) {
    if (id < 0) return Scene::Unknown;
    if (id <= 2) return Scene::Between;
    if (id >= 15) return Scene::CreditEnd;
    return static_cast<Scene>(static_cast<int>(Scene::CourseSelect) + id - 3);
}

// Called on a game thread when the scene changes, never twice in a row for the
// same scene. `state` is the raw state id of the machine, for tracing.
using Callback = void (*)(Scene scene, int state, void* user_data);

struct Machine {
    const char* class_name;
    Scene fixed;  // the scene of every state; Unknown = from_play_state
    statemachine::Layout layout;
    bool hooked;
};

struct Follower {
    const ModAPI* api = nullptr;
    Callback callback = nullptr;
    void* user_data = nullptr;
    volatile LONG current = static_cast<LONG>(Scene::Unknown);
    Machine machines[3] = {{"projGame::Advertise", Scene::Attract, {}, false},
                           {"projGame::Entry", Scene::Login, {}, false},
                           {"projGame::Play", Scene::Unknown, {}, false}};
};

inline Follower follower;  // one per mod

inline Scene current() { return static_cast<Scene>(follower.current); }

inline void entered(RegisterContext& ctx, void* user) {
    const Machine& m = *static_cast<const Machine*>(user);
    if (code::read<std::uint32_t>(follower.api, ctx.ecx) != m.layout.vtable) return;
    const int state = statemachine::state(follower.api, m.layout, ctx.ecx);
    const Scene scene = m.fixed == Scene::Unknown ? from_play_state(state) : m.fixed;
    if (InterlockedExchange(&follower.current, static_cast<LONG>(scene)) == static_cast<LONG>(scene)) return;
    if (follower.callback) follower.callback(scene, state, follower.user_data);
}

// Call once, from ModOnLoad. `callback` may be null when current() is enough.
// False when the credit's machine (projGame::Play) could not be followed: no
// screen of a credit will be reported.
inline bool follow(const ModAPI* api, const char* mod_name, Callback callback, void* user_data) {
    follower.api = api;
    follower.callback = callback;
    follower.user_data = user_data;
    for (Machine& m : follower.machines) {
        m.hooked = statemachine::resolve(api, m.class_name, m.layout) &&
                   api->install_mid_hook(mod_name, m.layout.init_fn - api->get_module_base(), &entered, &m) != nullptr;
        if (!m.hooked) logf(api, mod_name, "scene: %s cannot be followed on this build", m.class_name);
    }
    return follower.machines[2].hooked;
}

} // namespace chusan::scene
