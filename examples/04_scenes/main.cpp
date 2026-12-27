// 04 - Scenes: know which screen the game is on.
//
// Each change is written in the log:
//   [example_scenes] SongSelect (state 6)
// and the name of the current scene is shown at the top left of the picture.
//
// The list of scenes is in include/chusan/scene.h.

#include <chusan/draw.h>
#include <chusan/mod.h>
#include <chusan/scene.h>

using namespace chusan;

// Called when the scene changes. This is not a place to draw: only remember
// things here, and draw in OnFrame.
static void OnScene(scene::Scene s, int state, void*) {
    mod::log("%s (state %d)", scene::name(s), state);
    if (s == scene::Scene::Track) mod::log("a track starts");
}

static void OnFrame(void* device, void*) {
    draw::Canvas canvas(device);
    if (!canvas.ok()) return;
    canvas.text(20, 20, 32, draw::rgb(255, 255, 0), "%s", scene::name(scene::current()));
}

CHUSAN_MOD("example_scenes") {
    if (!mod::enabled()) return;
    if (!scene::follow(mod::api(), mod::name(), &OnScene, nullptr)) {
        mod::log("the scenes cannot be followed on this version of the game");
        return;
    }
    mod::api()->on_frame(&OnFrame, nullptr);
}
