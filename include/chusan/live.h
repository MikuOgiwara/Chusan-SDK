// Live judgement counters of the track being played. Read them whenever you
// like (every frame is fine); no hook is placed.
//
//   static chusan::live::Reader g_live;
//   g_live.resolve(api, "my_mod");            // in ModOnLoad, check the result
//
//   chusan::live::Counts c;                   // then, in on_frame
//   if (g_live.read(c)) { c.miss, c.justice, c.score() ... }
//
// Everything is found from the game's own code (the test that decides that a
// track is over, and the functions it calls): no offset is stored. On 2.50 the
// totals and the score equal the game's final result on complete tracks.
// Full example: examples/05_live_counters.

#pragma once

#include <cstddef>
#include <cstdint>
#include "code.h"
#include "gameplay.h"
#include "glue.h"
#include "modapi.h"

namespace chusan::live {

// Counters object (playData + judged_off): a flag byte, then `types` blocks
// (one per note type) of `stride` bytes. In a block: +0 = notes of the type,
// +kind_off + 4*kind = judgements of that kind,
// +timing_off + 4*(kind*3 + timing) = the same, split by timing.
struct Layout {
    std::uint32_t first = 0;
    std::uint32_t stride = 0;
    std::uint32_t types = 0;
    std::uint32_t kind_off = 0;
    std::uint32_t timing_off = 0;  // 0 = FAST / LATE not available
    std::size_t size() const { return first + std::size_t(types) * stride; }
};

struct Counts {
    int notes = 0;             // notes of the chart
    int miss = 0;
    int attack = 0;
    int justice = 0;
    int justice_critical = 0;
    int fast = 0;              // fast and late stay 0 when Layout::timing_off is 0
    int late = 0;

    int judged() const { return miss + attack + justice + justice_critical; }

    // Score so far, out of 1,010,000: a justice critical is worth 101 % of a
    // note, a justice 100 %, an attack 50 %.
    int score() const { return notes ? points(justice_critical) : 0; }

    // Best score still reachable: 1,010,000 at the start, then going down.
    int max_score() const { return notes ? points(notes - miss - attack - justice) : 1010000; }

private:
    int points(int critical) const {
        return static_cast<int>((1010000ll * critical + 1000000ll * justice + 500000ll * attack) / notes);
    }
};

// ---- parsers: bytes in, layout out (tested on 2.47 and 2.50) ---------------

// trackEnded(playData): lea ecx,[esi+judged_off]; call allNotesJudged
inline constexpr const char* kEndedPattern = "53 56 8B F1 32 DB 8D 4E ?? E8";
inline constexpr std::size_t kEndedLength = 10;
inline constexpr std::size_t kEndedJudgedCall = 9;

inline bool parse_ended(const std::uint8_t* c, std::size_t n, std::uint32_t& judged_off) {
    if (n < kEndedLength || !code::match(c, n, kEndedPattern) || c[8] >= 0x80) return false;
    judged_off = c[8];
    return true;
}

// allNotesJudged(counters): sums the notes of every block and compares them
// with the total returned by the call at kJudgedSumCall.
inline constexpr const char* kJudgedPattern =
    "53 57 8B F9 32 DB 80 3F 01 75 ?? 56 33 F6 8D 57 ?? 33 C0 83 F8 04 76 04 33 C9 EB 02 8B 0A 40 03 F1 "
    "81 C2 ?? ?? ?? ?? 83 F8 ?? 7C ?? 8B CF E8";
inline constexpr std::size_t kJudgedLength = 47;
inline constexpr std::size_t kJudgedSumCall = 46;

inline bool parse_judged(const std::uint8_t* c, std::size_t n, Layout& out) {
    if (n < kJudgedLength || !code::match(c, n, kJudgedPattern)) return false;
    out.first = c[16];
    out.stride = code::u32(c + 35);
    out.types = c[41];
    return out.first < 0x80 && out.stride && out.stride < 0x1000 && out.types && out.types <= 16;
}

// The totalling function, somewhere in its body:
//   lea eax,[edi+first]; lea edx,[eax+span]; ... lea edi,[edi*4+kind_off];
//   add esi,[edi+eax]; add eax,stride; cmp eax,edx; jne
inline constexpr const char* kSumPattern =
    "8D 47 ?? 8D 90 ?? ?? ?? ?? 3B C2 74 ?? 0F B6 FB 8D 3C BD ?? ?? ?? ?? 03 34 07 05 ?? ?? ?? ?? 3B C2 75 F4";
inline constexpr std::size_t kSumLength = 35;

inline bool parse_sum(const std::uint8_t* c, std::size_t n, Layout& out) {
    for (std::size_t i = 0; i + kSumLength <= n; ++i) {
        const std::uint8_t* p = c + i;
        if (!code::match(p, n - i, kSumPattern)) continue;
        if (p[2] != out.first || code::u32(p + 27) != out.stride || code::u32(p + 5) != out.stride * out.types)
            return false;
        out.kind_off = code::u32(p + 19);
        return out.kind_off + 5 * 4 <= out.stride;
    }
    return false;
}

// "Add a judgement" bumps the dword at block + timing_off + 4*(kind*3 + timing).
inline constexpr const char* kTimingPattern =
    "8D 04 48 03 C1 8D 14 83 8B 42 ?? 8D 48 01 3B C8 72 05 83 F9 FF 72 03 83 C9 FF 89 4A ??";
inline constexpr std::size_t kTimingLength = 29;

inline bool parse_timing(const std::uint8_t* c, std::size_t n, Layout& out) {
    if (n < kTimingLength || !code::match(c, n, kTimingPattern) || c[10] != c[28] || c[10] >= 0x80) return false;
    if (c[10] < out.kind_off + 5 * 4 || c[10] + 15u * 4 > out.stride) return false;
    out.timing_off = c[10];
    return true;
}

// Totals over the note types, from a copy of the counters object. Kinds: 0
// miss, 1 attack, 2 justice, 3 and 4 justice critical (the game splits it in
// two). Timing ids: 1 = FAST, 2 = LATE; the game's own FAST / LATE totals
// leave kind 4 out. False when no chart is loaded.
inline bool parse_counts(const std::uint8_t* c, std::size_t n, const Layout& l, Counts& out) {
    if (!l.types || n < l.size() || c[0] != 1) return false;
    std::uint32_t notes = 0, kind[5] = {}, timing[3] = {};
    for (std::uint32_t t = 0; t < l.types; ++t) {
        const std::uint8_t* block = c + l.first + t * l.stride;
        notes += code::u32(block);
        for (int k = 0; k < 5; ++k) kind[k] += code::u32(block + l.kind_off + 4 * k);
        if (!l.timing_off) continue;
        for (int k = 1; k <= 3; ++k)
            for (int i = 0; i < 3; ++i) timing[i] += code::u32(block + l.timing_off + 4 * (k * 3 + i));
    }
    if (!notes || notes > 100000) return false;
    out.notes = static_cast<int>(notes);
    out.miss = static_cast<int>(kind[0]);
    out.attack = static_cast<int>(kind[1]);
    out.justice = static_cast<int>(kind[2]);
    out.justice_critical = static_cast<int>(kind[3] + kind[4]);
    out.fast = static_cast<int>(timing[1]);
    out.late = static_cast<int>(timing[2]);
    return true;
}

// ---- the reader ------------------------------------------------------------

struct Reader {
    const ModAPI* api = nullptr;
    Layout layout;
    std::uint32_t judged_off = 0;
    std::uintptr_t holder = 0;        // global holding the object play_data_fn wants
    std::uintptr_t play_data_fn = 0;
    std::uintptr_t ended_fn = 0;

    bool ok() const { return ended_fn != 0; }

    // Call once, from ModOnLoad. False (with the reason in the log) when the
    // game's code has another shape; read() then always returns false.
    bool resolve(const ModAPI* a, const char* mod_name) {
        api = a;
        layout = {};
        ended_fn = 0;
        gameplay::PlayingUpdate update;
        std::uint8_t ended[kEndedLength] = {}, judged[kJudgedLength] = {}, sum[128] = {};
        if (!gameplay::find_playing_update(a, mod_name, update)) {
            a->log(mod_name, "live counters: playing update not recognised on this build");
            return false;
        }
        const std::uintptr_t data_fn = update.data_fn;
        const std::uintptr_t end_fn = update.ended_fn;
        if (!data_fn || !end_fn || !code::read_original(a, end_fn, ended, sizeof(ended)) ||
            !parse_ended(ended, sizeof(ended), judged_off)) {
            a->log(mod_name, "live counters: end-of-track test not recognised on this build");
            return false;
        }
        const std::uintptr_t judged_fn = code::call_target(a, end_fn + kEndedJudgedCall);
        const std::uintptr_t sum_fn = code::call_target(a, judged_fn + kJudgedSumCall);
        if (!code::read_original(a, judged_fn, judged, sizeof(judged)) || !parse_judged(judged, sizeof(judged), layout) ||
            !code::read_original(a, sum_fn, sum, sizeof(sum)) || !parse_sum(sum, sizeof(sum), layout)) {
            a->log(mod_name, "live counters: counters layout not recognised on this build");
            return false;
        }
        std::uint8_t timing[kTimingLength] = {};
        const std::uintptr_t timing_fn = code::site(a, "count_timing");
        if (!timing_fn || !code::read_original(a, timing_fn, timing, sizeof(timing)) ||
            !parse_timing(timing, sizeof(timing), layout))
            a->log(mod_name, "live counters: FAST / LATE not available on this build");
        holder = update.holder;
        play_data_fn = data_fn;
        ended_fn = end_fn;
        return true;
    }

    // The game's object for the current track, 0 when there is none.
    std::uintptr_t play_data() const {
        const std::uintptr_t owner = ok() ? code::read<std::uint32_t>(api, holder) : 0;
        std::uintptr_t data = 0;
        if (!owner || !guarded([&] { data = call_at<std::uintptr_t>(play_data_fn, reinterpret_cast<void*>(owner)); }))
            return 0;
        return data;
    }

    // The counters now. After a track they keep their values until the next
    // one starts. False when there is nothing to read.
    bool read(Counts& out) const {
        const std::uintptr_t data = play_data();
        std::uint8_t copy[0x1000];
        return data && layout.size() <= sizeof(copy) && code::read(api, data + judged_off, copy, layout.size()) &&
               parse_counts(copy, layout.size(), layout, out);
    }

    // The game's own "this track is over" test: every note judged, life out,
    // or cut short by a skill or a track skip. False when there is no track.
    bool track_ended() const {
        const std::uintptr_t data = play_data();
        unsigned char over = 0;
        return data && guarded([&] { over = call_at<unsigned char>(ended_fn, reinterpret_cast<void*>(data)); }) &&
               over == 1;
    }
};

// ---- what is new -----------------------------------------------------------

// "A MISS just happened": give it the counters of each frame, it returns what
// was added since the frame before.
//
//   static chusan::live::Changes g_changes;
//   if (g_live.read(c) && g_changes.update(c).miss > 0) { /* a new miss */ }
struct Changes {
    // `notes` is the notes of the chart, not a difference. Everything else is
    // 0 on the first call and when a track starts or restarts.
    Counts update(const Counts& now) {
        Counts added;
        added.notes = now.notes;
        const bool same_track = known && now.notes == last.notes && now.judged() >= last.judged() &&
                                now.miss >= last.miss && now.attack >= last.attack && now.justice >= last.justice &&
                                now.justice_critical >= last.justice_critical;
        restarted = !same_track;
        if (same_track) {
            added.miss = now.miss - last.miss;
            added.attack = now.attack - last.attack;
            added.justice = now.justice - last.justice;
            added.justice_critical = now.justice_critical - last.justice_critical;
            added.fast = now.fast - last.fast;
            added.late = now.late - last.late;
        }
        last = now;
        known = true;
        return added;
    }

    bool restarted = false;  // the last update() found another track, or a restart
    bool known = false;
    Counts last;
};

} // namespace chusan::live
