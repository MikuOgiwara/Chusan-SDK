// 05 - Live counters: the judgements and the score while you play.
//
// During a track, a panel shows the four judgements, FAST / LATE, the score
// earned so far, and the best score still possible.

#include <chusan/draw.h>
#include <chusan/live.h>
#include <chusan/mod.h>
#include <chusan/scene.h>

using namespace chusan;

static live::Reader g_live;
static bool g_scenes = false;

static void OnFrame(void* device, void*) {
    // The counters keep their values after a track: only show them during one.
    if (g_scenes && scene::current() != scene::Scene::Track) return;
    live::Counts c;
    if (!g_live.read(c) || g_live.track_ended()) return;

    draw::Canvas canvas(device);
    if (!canvas.ok()) return;

    const struct {
        const char* label;
        int value;
        draw::Color color;
    } lines[] = {
        {"JUSTICE CRITICAL", c.justice_critical, draw::rgb(255, 210, 60)},
        {"JUSTICE", c.justice, draw::rgb(255, 140, 60)},
        {"ATTACK", c.attack, draw::rgb(90, 220, 110)},
        {"MISS", c.miss, draw::rgb(190, 190, 190)},
        {"FAST", c.fast, draw::rgb(90, 190, 255)},
        {"LATE", c.late, draw::rgb(255, 110, 110)},
        {"SCORE", c.score(), draw::rgb(255, 255, 255)},
        {"MAX", c.max_score(), draw::rgb(255, 255, 255)},
    };

    const int line_height = 32;
    canvas.rect(20, 20, 380, line_height * 8 + 16, draw::rgb(0, 0, 0, 160));
    int y = 24;
    for (const auto& line : lines) {
        canvas.text(32, y, 24, line.color, "%s", line.label);
        canvas.text(280, y, 24, line.color, "%d", line.value);
        y += line_height;
    }
}

CHUSAN_MOD("example_live_counters") {
    if (!mod::enabled()) return;
    if (!g_live.resolve(mod::api(), mod::name())) return;  // the reason is in the log
    g_scenes = scene::follow(mod::api(), mod::name(), nullptr, nullptr);
    mod::api()->on_frame(&OnFrame, nullptr);
}
