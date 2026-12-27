// 10 - React when something happens: each new MISS shows a red "MISS!" for
// one second, with the number of misses so far.

#include <chusan/draw.h>
#include <chusan/live.h>
#include <chusan/mod.h>

using namespace chusan;

static live::Reader g_live;
static live::Changes g_changes;
static ULONGLONG g_hide_at = 0;

static void OnFrame(void* device, void*) {
    live::Counts now;
    if (!g_live.read(now)) return;

    // `added` is what is new since the frame before. Try .attack or .late.
    const live::Counts added = g_changes.update(now);
    if (added.miss > 0) g_hide_at = GetTickCount64() + 1000;  // in one second
    if (g_changes.restarted) g_hide_at = 0;                   // new track, or a retry
    if (GetTickCount64() >= g_hide_at) return;

    draw::Canvas canvas(device);
    if (!canvas.ok()) return;
    canvas.text(canvas.width() / 2 - 150, canvas.height() / 4, 80, draw::rgb(255, 60, 60), "MISS! %d", now.miss);
}

CHUSAN_MOD("example_miss_alert") {
    if (!mod::enabled()) return;
    if (!g_live.resolve(mod::api(), mod::name())) return;  // the reason is in the log
    mod::api()->on_frame(&OnFrame, nullptr);
}
