// 09 - Change the sound: F7 mutes the music, F7 again brings it back. The
// sound effects do not change.
//
// Use sound::kEffects instead of sound::kMusic to mute the effects.

#include <chusan/mod.h>
#include <chusan/sound.h>

using namespace chusan;

static sound::Mixer g_mixer;
static mod::Key g_key;
static bool g_muted = false;
static float g_normal = 0.0f;  // the game's own volume

// The sound must be changed from on_frame, not from CHUSAN_MOD: when the mod
// is loaded, the sound of the game is not started yet.
static void OnFrame(void*, void*) {
    if (!g_key.pressed()) return;

    if (!g_muted && !g_mixer.get_volume(sound::kMusic, g_normal)) {
        mod::log("the sound is not started yet");
        return;
    }
    if (g_mixer.set_volume(sound::kMusic, g_muted ? g_normal : 0.0f)) {
        g_muted = !g_muted;
        mod::log(g_muted ? "music off" : "music on");
    }
}

CHUSAN_MOD("example_music_volume") {
    if (!mod::enabled()) return;
    g_key = mod::Key(mod::setting("hotkey", VK_F7));

    if (!g_mixer.resolve(mod::api(), mod::name())) return;  // the reason is in the log
    mod::api()->on_frame(&OnFrame, nullptr);
}
