// 08 - Change what the game shows: the SCORE at the top of the play screen
// starts at 1,010,000 and goes down instead of counting up.
//
// Only the number on the screen changes. The real score and the result stay
// the same.

#include <chusan/game.h>

using namespace chusan;

// Called each time the game shows the score. Return the number to show.
//   score.current   what the game was going to show
//   score.lost      the points lost so far
//   score.maximum   1,010,000
static int ShowScore(const game::Score& score) {
    const int left = score.maximum - score.lost;
    return left > 0 ? left : 0;
}

CHUSAN_MOD("example_score_display") {
    if (!mod::enabled()) return;
    if (game::change_score(&ShowScore)) mod::log("the score counts down");
}
