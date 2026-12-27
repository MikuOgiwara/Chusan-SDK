// 07 - Change a time of the game: the score screen of a track stays 60 seconds
// instead of 15. The buttons still work to leave it earlier.

#include <chusan/game.h>

using namespace chusan;

CHUSAN_MOD("example_result_time") {
    if (!mod::enabled()) return;
    const int seconds = mod::setting("seconds", 60);  // from 15 to 3600

    // The SDK finds the place in the game, checks it, and changes the time.
    if (game::set_result_screen_time(seconds)) mod::log("score screen time changed (setting: %d seconds)", seconds);
}
