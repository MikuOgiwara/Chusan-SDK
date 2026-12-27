// 11 - Change the rules: a hard mode. An ATTACK becomes a MISS, and the gauge
// goes down twice as fast.
//
// WARNING: this changes the real result, and the game sends it to the server.
// Only use it where that is allowed, for example on your own server.

#include <chusan/game.h>

using namespace chusan;

// Receives each judgement, returns the one to use instead.
static game::Judgement ChangeJudgement(game::Judgement judgement) {
    switch (judgement) {
        case gameplay::kEarlyAttack: return gameplay::kEarlyMiss;
        case gameplay::kLateAttack:  return gameplay::kLateMiss;
        default:                     return judgement;  // not changed
    }
}

// Receives each change of the gauge, returns the new value of the gauge.
static double ChangeGauge(const game::GaugeChange& gauge) {
    const double change = gauge.after - gauge.before;
    if (!gauge.from_note || change >= 0) return gauge.after;  // not changed
    const double wanted = gauge.before + change * 2;
    return wanted > 0 ? wanted : 0;
}

CHUSAN_MOD("example_hard_mode") {
    if (!mod::enabled()) return;
    if (game::change_judgement(&ChangeJudgement)) mod::log("ATTACK becomes MISS");
    if (game::change_gauge(&ChangeGauge)) mod::log("the gauge goes down twice as fast");
}
