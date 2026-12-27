// 12 - Restart the track with a key (F8).
//
// It does nothing outside a track. It is refused in courses and when you play
// with other cabinets: the log says so.

#include <chusan/game.h>

using namespace chusan;

static mod::Key g_key;

static void OnFrame(void*, void*) {
    if (g_key.pressed()) game::restart_track();
}

CHUSAN_MOD("example_restart_key") {
    if (!mod::enabled()) return;
    g_key = mod::Key(mod::setting("hotkey", VK_F8));

    if (!game::enable_restart()) return;  // the reason is in the log
    mod::api()->on_frame(&OnFrame, nullptr);
}
