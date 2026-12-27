#include <chusan/mod.h>

using namespace chusan;

// Runs once, when the game starts.
CHUSAN_MOD("MY_MOD") {
    if (!mod::enabled()) return;  // [MY_MOD] enabled=0 in modLoaderConfig.ini
    mod::log("hello");
}
