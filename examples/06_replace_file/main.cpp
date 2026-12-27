// 06 - Replace a file of the game (a picture, a sound ...) without touching
// the game's own files.
//
// Put your file in mods\example_replace_file\ with the same name as the
// game's file, for example CHU_UI_Common_DailyBonus_00.dds.
//
// To find the name of a file: set trace=1 in the [example_replace_file]
// section, go to the screen, close the game, and look for "asset trace" in
// the log. Put trace=0 back afterwards (hundreds of lines per screen).

#include <chusan/mod.h>

#include <cctype>
#include <cstring>
#include <map>
#include <string>

using namespace chusan;

// File name in lower case -> full path of our version. Filled once at load and
// only read after that, because the game opens files from several threads.
static std::map<std::string, std::string> g_files;

static std::string Lower(std::string text) {
    for (char& c : text) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return text;
}

// Called each time the game is about to open a file. Write another path in
// out_path to change the file, or do nothing to let the game open its own.
//
// IMPORTANT: never open a file in here (fopen, std::ifstream, CreateFile...).
// That would call this function again, without end, and crash the game.
static void OnOpen(const char* real_path, char* out_path, std::uint32_t out_path_size, void*) {
    const std::string path = real_path;
    const std::string file_name = path.substr(path.find_last_of("\\/") + 1);
    const auto found = g_files.find(Lower(file_name));
    if (found != g_files.end()) strncpy_s(out_path, out_path_size, found->second.c_str(), _TRUNCATE);
}

static void ListFiles(const std::string& folder) {
    WIN32_FIND_DATAA entry;
    const HANDLE search = FindFirstFileA((folder + "*").c_str(), &entry);
    if (search == INVALID_HANDLE_VALUE) return;
    do {
        if (!(entry.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
            g_files[Lower(entry.cFileName)] = folder + entry.cFileName;
    } while (FindNextFileA(search, &entry));
    FindClose(search);
}

CHUSAN_MOD("example_replace_file") {
    if (!mod::enabled()) return;
    if (mod::setting("trace", 0)) mod::api()->set_asset_trace_logging(true);

    ListFiles(mod::folder());
    mod::log("%d file(s) to replace, from %s", static_cast<int>(g_files.size()), mod::folder().c_str());
    if (!g_files.empty()) mod::api()->register_asset_resolver(&OnOpen, nullptr);
}
