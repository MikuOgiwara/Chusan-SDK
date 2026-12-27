// 02 - Settings, a hotkey, and a file of your own.
//
// After the first launch, mods\modLoaderConfig.ini contains:
//   [example_settings]
//   enabled=1
//   hotkey=117
//   greeting=Hello
// Change a value with the game closed. 117 is F6 (112 = F1 ... 123 = F12).
//
// Press F6 in the game: the log shows the greeting, and the first line of
// mods\example_settings\message.txt if you created that file.

#include <chusan/mod.h>

#include <fstream>
#include <string>

using namespace chusan;

static mod::Key g_key;
static std::string g_greeting;

static std::string FirstLine(const std::string& path) {
    std::ifstream file(path);
    std::string line;
    std::getline(file, line);  // stays empty when the file does not exist
    return line;
}

// Called for every frame the game shows, so keep it fast. This is the place to
// look at the keyboard. (Reading a file is slow: here it is tiny, and only
// read when the key is pressed.)
static void OnFrame(void*, void*) {
    if (!g_key.pressed()) return;
    const std::string message = FirstLine(mod::folder() + "message.txt");
    mod::log("%s %s", g_greeting.c_str(), message.empty() ? "(no message.txt)" : message.c_str());
}

CHUSAN_MOD("example_settings") {
    if (!mod::enabled()) return;

    // Read the settings once, here, not on every frame.
    g_key = mod::Key(mod::setting("hotkey", VK_F6));
    g_greeting = mod::setting("greeting", "Hello");

    if (!mod::api()->on_frame(&OnFrame, nullptr)) mod::log("no frames: the hotkey will not work");
}
