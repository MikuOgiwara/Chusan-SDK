// Live gameplay sites: the timing judgement, the gauge delta, the end of a
// track. The loader finds them (docs/RECIPES.md); each one is a mid-hook point
// (at least 5 bytes, no relative operand). Details: sdk/docs/GAMEPLAY.md.

#pragma once

#include <cstdint>
#include "code.h"
#include "modapi.h"

namespace chusan::gameplay {

// ---- timing judgement ------------------------------------------------------

// What the timing judge returns.
enum Judgement : std::uint32_t {
    kTooEarly = 0,       // not in the window yet
    kPending = 1,        // in the window, nothing settled
    kEarlyMiss = 2,
    kEarlyAttack = 3,
    kEarlyJustice = 4,
    kEarlyCritical = 5,
    kCritical = 6,
    kLateCritical = 7,
    kLateJustice = 8,
    kLateAttack = 9,
    kLateMiss = 10,
    kLatePassed = 11,    // the window is over
    kJudgementCount = 12,
};

// In the judge function, where the id is settled:
//   xor edx,edx
//   mov eax,[esp+0x1c]; lea esi,[edx+edx*2]   <- hook, edx = the id
//   ... reads row `id` of the result table for the two outputs, returns id
// Writing ctx.edx in a mid-hook there replaces the judgement.
inline std::uintptr_t judged_site(const ModAPI* api, const char*) { return code::site(api, "note_judged"); }

// ---- gauge ---------------------------------------------------------------

// The event handed to the skill evaluation for every gauge change.
struct GaugeEvent {
    std::int32_t kind;      // 1 = a judged note
    std::int32_t weight;    // a per-note value chosen by the judgement (kind == 1)
    std::int32_t group;     // skill judge group 0..8 when kind == 1
    std::int32_t player;    // low byte: player index
    double before;          // the gauge before this event
    double field18;         // not identified
    double own_delta;       // the event's own delta, before the skill's conditions
};

// Right after `call evaluateSkill(event, &delta)` returned:
//   cmp byte [edi+x],1          <- hook
// [esp+4] = the gauge after the event (double) the evaluation produced,
// [esp+0x18] = the GaugeEvent*. The change is `after - event.before`;
// writing the double replaces the result.
inline std::uintptr_t gauge_delta_site(const ModAPI* api, const char*) { return code::site(api, "gauge_delta"); }

// The method every note class shares to report a judgement (vtable slot of
// projView::NotesBase and its 12 note classes), ecx = the note. It runs
// before the gauge event of that note: hooking its entry (8 bytes, no
// relative operand) and comparing `*ecx` with resolve_class_vtable of
// "projView::TapNote", "HoldNote", "SlideNote", "AirNote", "AirHoldNote",
// "AirSlideNote", "AirLadderNote", "AirSolidNote", "HeavenHoldNote",
// "FlickNote", "CharaTapNote", "MineNote" gives the note type.
inline std::uintptr_t note_report_site(const ModAPI* api, const char*) { return code::site(api, "note_report"); }

// ---- end of a track ------------------------------------------------------

// projGame::PlayMusic, update of the "playing" state, once per frame.
struct PlayingUpdate {
    std::uintptr_t start = 0;     // entry of the function, ecx = PlayMusic
    std::uintptr_t hook = 0;      // before the end test, esi = PlayMusic
    std::uint32_t holder = 0;     // address of the pointer data_fn wants
    std::uintptr_t data_fn = 0;   // playData(holder value)
    std::uintptr_t versus_fn = 0; // isVersus(holder value)
    std::uintptr_t timed_fn = 0;  // endsOnTimer(holder value), 0 on builds without that mode
    std::uintptr_t ended_fn = 0;  // trackEnded(playData)
};

inline bool find_playing_update(const ModAPI* api, const char*, PlayingUpdate& out) {
    out = {};
    PlayingUpdate u;
    u.start = code::site(api, "playing_update");
    if (!u.start) return false;
    u.hook = code::site(api, "playing_update_hook");
    u.holder = static_cast<std::uint32_t>(code::site(api, "play_data_holder"));
    u.data_fn = code::site(api, "play_data");
    u.versus_fn = code::site(api, "is_versus");
    u.timed_fn = code::site(api, "ends_on_timer");
    u.ended_fn = code::site(api, "track_ended");
    if (!u.hook || !u.holder || !u.data_fn || !u.versus_fn || !u.ended_fn) return false;
    out = u;
    return true;
}

// What decides that a track may not be restarted or cut by a mod. Offsets.
struct TrackModes {
    std::uint32_t sync = 0;     // PlayMusic: the end is shared with other cabinets (byte)
    std::uint32_t life[3] = {}; // play data: modes that end on the life, courses ... (bytes)
};

inline bool find_track_modes(const ModAPI* api, TrackModes& out) {
    static const char* const kLife[3] = {"track_life_mode_1", "track_life_mode_2", "track_life_mode_3"};
    out.sync = static_cast<std::uint32_t>(code::site(api, "track_sync_offset"));
    bool ok = out.sync && out.sync < 0x10000;
    for (int i = 0; i < 3; ++i) {
        out.life[i] = static_cast<std::uint32_t>(code::site(api, kLife[i]));
        ok = ok && out.life[i] && out.life[i] < 0x10000;
    }
    return ok;
}

// PlayMusic state ids (earth::StateMachine, see statemachine.h).
enum PlayMusicState : std::int32_t {
    kStart = 0,        // (re)start of the track: resets score, counters, audio, chart clock
    kIntroFirst = 1,   // first of the intro waits
    kFastRestart = 6,  // the game's own restart path, skips the intro waits
    kPlaying = 15,
    kEndFirst = 16,    // 16..18: end sequence (FAILED / clear animation)
    kTeardown = 19,    // stops the track's objects; the result is committed after it
    kDone = 20,
};

} // namespace chusan::gameplay
