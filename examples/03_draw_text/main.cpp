// 03 - Draw on the screen: a small panel with the time and the frame rate, at
// the top left of the picture. F6 hides it and shows it again.

#include <chusan/draw.h>
#include <chusan/mod.h>

using namespace chusan;

static mod::Key g_key(VK_F6);
static bool g_visible = true;

// Frames shown during the last full second. Call it once per frame.
static int FramesPerSecond() {
    static int count = 0, last = 0;
    static ULONGLONG start = GetTickCount64();
    ++count;
    if (GetTickCount64() - start >= 1000) {
        last = count;
        count = 0;
        start = GetTickCount64();
    }
    return last;
}

static void OnFrame(void* device, void*) {
    const int fps = FramesPerSecond();
    if (g_key.pressed()) g_visible = !g_visible;
    if (!g_visible) return;

    // A canvas lives for one frame. It goes to the screen at the end of this
    // function, on top of everything the game drew.
    draw::Canvas canvas(device);
    if (!canvas.ok()) return;

    SYSTEMTIME now;
    GetLocalTime(&now);
    canvas.rect(20, 20, 230, 90, draw::rgb(0, 0, 0, 160));  // half-transparent black
    canvas.text(32, 24, 32, draw::rgb(255, 255, 255), "%02d:%02d:%02d", now.wHour, now.wMinute, now.wSecond);
    canvas.text(32, 66, 24, draw::rgb(120, 220, 255), "%d fps", fps);
}

CHUSAN_MOD("example_draw_text") {
    if (!mod::enabled()) return;
    if (!mod::api()->on_frame(&OnFrame, nullptr)) mod::log("cannot draw: see the loader's lines in the log");
}
