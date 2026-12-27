// 01 - Hello: write in the log, and get the result of every track.
//
// You will see in the log (mods\latest.log or mods\mod_loader.log):
//   [hello_mod] hello, the mod is loaded
//   [hello_mod] music 2332: score 1009777, 2541 / 12 / 3 / 0, combo 2553
//
// The results come all together when the CREDIT ends, not after each track.
// For numbers during a track, see 05_live_counters.

#include <chusan/mod.h>

using namespace chusan;

// The loader calls this once per track. `r` only exists during the call: copy
// what you want to keep. The second parameter is not used in this mod (it is
// the `nullptr` given below).
static void OnTrackEnded(const TrackResult* r, void*) {
    mod::log("music %d: score %d, %d / %d / %d / %d, combo %d", r->music_id, r->score, r->justice_critical,
             r->justice, r->attack, r->miss, r->max_combo);
}

// Runs once, when the game starts. Tell the loader which functions to call
// later, then leave.
CHUSAN_MOD("hello_mod") {
    mod::log("hello, the mod is loaded");

    // false = the loader cannot do it on this version of the game.
    if (!mod::api()->on_track_ended(&OnTrackEnded, nullptr)) mod::log("no track results on this version");
}
