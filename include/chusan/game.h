// Ready-made changes to the game. You do not need to know its code: each
// function below finds its place by itself, on 2.47 and 2.50.
//
//   #include <chusan/game.h>
//   using namespace chusan;
//
//   static int ShowScore(const game::Score& s) { return s.maximum - s.lost; }
//
//   CHUSAN_MOD("my_mod") {
//       game::change_score(&ShowScore);
//   }
//
// Call the functions that start with "change_", "set_" or "enable_" in
// CHUSAN_MOD, once each. They return false, and write why in the log, when
// this version of the game is different: nothing is changed then.
//
// This header contains mod.h. Examples: 07, 08, 11 and 12.

#pragma once

#include <cstddef>
#include <cstdint>
#include "gameplay.h"
#include "live.h"
#include "mod.h"
#include "statemachine.h"

namespace chusan::game {

namespace detail {
inline bool unknown(const char* what) {
    mod::log("%s: this version of the game is different, nothing was changed", what);
    return false;
}

inline bool placed(const char* what, bool ok) {
    if (!ok) mod::log("%s: the hook could not be placed", what);
    return ok;
}
} // namespace detail

// ---- the score at the top of the play screen -------------------------------

struct Score {
    int current;  // what the game was going to show
    int lost;     // points lost so far
    int maximum;  // 1,010,000
};

// Returns the number to show instead. It only changes what is displayed: the
// real score and the result stay the same.
using ScoreFunction = int (*)(const Score& score);

namespace detail {
struct ScoreBoard {
    ScoreFunction function = nullptr;
    std::uintptr_t set_score = 0;
    std::uintptr_t return_address = 0;  // of the call made by the board
    std::uint32_t loss_offset = 0;      // from the play data
    std::int32_t maximum = 0;
};
inline ScoreBoard score_board;

inline bool resolve_score(ScoreBoard& out) {
    const ModAPI* api = mod::api();
    std::uint8_t tracker[4] = {}, loss[7] = {};
    out.set_score = code::site(api, "score_board_set");
    out.return_address = code::site(api, "score_board_set_return");
    out.maximum = static_cast<std::int32_t>(code::site(api, "score_maximum"));
    // tracker: lea eax,[ecx+d8]; ret      loss: mov eax,[ecx+d32]; ret
    if (!out.set_score || !out.return_address || out.maximum <= 0 ||
        !code::read_original(api, code::site(api, "score_loss_tracker"), tracker, sizeof(tracker)) ||
        !code::read_original(api, code::site(api, "score_loss"), loss, sizeof(loss)) ||
        !code::match(tracker, sizeof(tracker), "8D 41 ?? C3") || tracker[2] >= 0x80 ||
        !code::match(loss, sizeof(loss), "8B 81 ?? ?? ?? ?? C3"))
        return false;
    out.loss_offset = tracker[2] + code::u32(loss + 2);
    return true;
}

// Entry of setScore: [esp] = return address, [esp+4] = score.
inline void on_set_score(RegisterContext& ctx, void*) {
    const ModAPI* api = mod::api();
    Score s{0, 0, score_board.maximum};
    if (code::read<std::uint32_t>(api, ctx.esp) != score_board.return_address) return;  // another caller
    if (!code::read(api, ctx.esp + 4, &s.current, 4) || !code::read(api, ctx.esi + score_board.loss_offset, &s.lost, 4))
        return;
    code::write<std::int32_t>(api, ctx.esp + 4, score_board.function(s));
}
} // namespace detail

inline bool change_score(ScoreFunction function) {
    if (!detail::resolve_score(detail::score_board)) return detail::unknown("change_score");
    detail::score_board.function = function;
    return detail::placed("change_score", mod::hook(detail::score_board.set_score, &detail::on_set_score));
}

// ---- judgements ------------------------------------------------------------

using gameplay::Judgement;  // kEarlyMiss ... kCritical ... kLateMiss

// Receives a judgement and returns the one to use instead (the same one to
// change nothing). The game can ask several times for one note: do not count
// in here, use live.h to count.
using JudgementFunction = Judgement (*)(Judgement judgement);

namespace detail {
inline JudgementFunction judgement_function = nullptr;

inline void on_judged(RegisterContext& ctx, void*) {
    // Below and above: "not yet" and "too late", which are not judgements.
    // Changing them would judge notes before they arrive.
    if (ctx.edx < gameplay::kEarlyMiss || ctx.edx > gameplay::kLateMiss) return;
    const std::uint32_t wanted = judgement_function(static_cast<Judgement>(ctx.edx));
    if (wanted >= gameplay::kEarlyMiss && wanted <= gameplay::kLateMiss) ctx.edx = wanted;
}
} // namespace detail

inline bool change_judgement(JudgementFunction function) {
    const std::uintptr_t site = gameplay::judged_site(mod::api(), mod::name());
    if (!site) return detail::unknown("change_judgement");
    detail::judgement_function = function;
    return detail::placed("change_judgement", mod::hook(site, &detail::on_judged));
}

// ---- gauge -----------------------------------------------------------------

struct GaugeChange {
    double before;      // the gauge before this change
    double after;       // what the game was going to set
    bool from_note;     // true when a note caused it
};

// Returns the gauge to use instead of `after`.
using GaugeFunction = double (*)(const GaugeChange& change);

namespace detail {
inline GaugeFunction gauge_function = nullptr;

// [esp+4] = gauge after the event (double), [esp+0x18] = the event.
inline void on_gauge(RegisterContext& ctx, void*) {
    const ModAPI* api = mod::api();
    gameplay::GaugeEvent event{};
    double after = 0;
    if (!code::read(api, code::read<std::uint32_t>(api, ctx.esp + 0x18), &event, sizeof(event)) ||
        !code::read(api, ctx.esp + 4, &after, sizeof(after)))
        return;
    const double wanted = gauge_function({event.before, after, event.kind == 1});
    if (wanted != after) code::write(api, ctx.esp + 4, wanted);
}
} // namespace detail

inline bool change_gauge(GaugeFunction function) {
    const std::uintptr_t site = gameplay::gauge_delta_site(mod::api(), mod::name());
    if (!site) return detail::unknown("change_gauge");
    detail::gauge_function = function;
    return detail::placed("change_gauge", mod::hook(site, &detail::on_gauge));
}

// ---- the score screen of a track -------------------------------------------

// How long the score screen of a track stays when nobody presses a button.
// The game's own value is 15. Accepted: 15 to 3600.
inline bool set_result_screen_time(int seconds) {
    if (seconds < 15) seconds = 15;
    if (seconds > 3600) seconds = 3600;
    const std::uint32_t milliseconds = static_cast<std::uint32_t>(seconds) * 1000u;
    // The second place is for a player who skipped the counting. Both or none.
    const std::uintptr_t numbers[2] = {code::site(mod::api(), "result_time_1"), code::site(mod::api(), "result_time_2")};
    if (!numbers[0] || !numbers[1]) return detail::unknown("set_result_screen_time");
    for (const std::uintptr_t number : numbers)
        if (!mod::patch("result screen time", number, &milliseconds, sizeof(milliseconds))) return false;
    return true;
}

// ---- restart the track ------------------------------------------------------

namespace detail {
struct TrackControl {
    live::Reader reader;
    statemachine::Layout machine;
    std::uintptr_t update = 0;        // the playing state's update
    std::uintptr_t versus_fn = 0;     // (holder value) -> played with other cabinets
    std::uintptr_t timed_fn = 0;      // (holder value) -> the track ends on a timer, 0 = no such mode
    gameplay::TrackModes modes;
    volatile LONG wanted = 0;         // when a restart was asked for (GetTickCount), 0 = no
};
inline TrackControl track;

inline bool resolve_track(TrackControl& t) {
    const ModAPI* api = mod::api();
    if (!t.reader.resolve(api, mod::name()) || !statemachine::resolve(api, "projGame::PlayMusic", t.machine)) return false;
    gameplay::PlayingUpdate update;
    if (!gameplay::find_playing_update(api, mod::name(), update) || !gameplay::find_track_modes(api, t.modes)) return false;
    t.update = update.start;
    t.versus_fn = update.versus_fn;
    t.timed_fn = update.timed_fn;
    return true;
}

// Entry of the playing state's update, once per frame, ecx = PlayMusic.
inline void on_playing(RegisterContext& ctx, void*) {
    const LONG asked = InterlockedExchange(&track.wanted, 0);
    if (!asked || GetTickCount() - static_cast<DWORD>(asked) > 500) return;  // too old: meant for something else
    const ModAPI* api = mod::api();
    const std::uintptr_t self = ctx.ecx;
    const std::uintptr_t data = track.reader.play_data();
    const std::uintptr_t owner = code::read<std::uint32_t>(api, track.reader.holder);
    if (code::read<std::uint32_t>(api, self) != track.machine.vtable ||
        statemachine::state(api, track.machine, self) != gameplay::kPlaying || !data || !owner)
        return;

    // The default of every check is "no": a failed read never means "go".
    unsigned char versus = 1, timed = track.timed_fn ? 1 : 0, sync = 1;
    bool refuse = !guarded([&] { versus = call_at<unsigned char>(track.versus_fn, reinterpret_cast<void*>(owner)); }) ||
                  versus ||
                  (track.timed_fn && !guarded([&] { timed = call_at<unsigned char>(track.timed_fn, reinterpret_cast<void*>(owner)); })) ||
                  timed || !code::read(api, self + track.modes.sync, &sync, 1) || sync;
    for (const std::uint32_t offset : track.modes.life) {
        unsigned char mode = 1;
        if (!code::read(api, data + offset, &mode, 1) || mode) refuse = true;
    }
    if (refuse) {
        mod::log("restart refused: course, or play with other cabinets");
        return;
    }
    if (track.reader.track_ended()) return;  // too late: the end sequence starts now
    statemachine::request(api, track.machine, self, gameplay::kStart);
}
} // namespace detail

// Call it once in CHUSAN_MOD if you want to use restart_track().
inline bool enable_restart() {
    if (!detail::resolve_track(detail::track)) return detail::unknown("enable_restart");
    return detail::placed("enable_restart", mod::hook(detail::track.update, &detail::on_playing));
}

// Restarts the track being played, on the game's next frame. Call it from
// anywhere, for example for a hotkey in on_frame. Nothing happens outside a
// track. Refused in courses and when playing with other cabinets.
inline void restart_track() { InterlockedExchange(&detail::track.wanted, static_cast<LONG>(GetTickCount() | 1)); }

} // namespace chusan::game
