// Pure checks of the SDK's code-reading headers on real 2.47 / 2.50 bytes.
// Build and run: see CMakeLists.txt in this folder.
#include <chusan/code.h>
#include <chusan/statemachine.h>
#include <chusan/sound.h>
#include <chusan/gameplay.h>
#include <chusan/glue.h>
#include <chusan/util.h>
#include <chusan/live.h>
#include <chusan/scene.h>
#include <chusan/draw.h>
#include <chusan/mod.h>
#include <cstring>
#include "real_bytes.h"
#include <cstdio>
static int fail = 0;
#define FAIL() (std::printf("FAILED at line %d\n", __LINE__), ++fail)

static std::uintptr_t fake_scan(const char*, const char*, std::uintptr_t start) {
    static const std::uintptr_t hits[] = {0x100, 0x180, 0x400};
    for (auto h : hits) if (h >= start) return h;
    return 0;
}
static std::uintptr_t fake_base() { return 0x400000; }
static bool guarded_ok(int& ran) { return chusan::guarded([&] { ran = 1; }); }
static bool guarded_fault() { volatile int* p = nullptr; return chusan::guarded([&] { *p = 1; }); }

int main() {
    using namespace chusan;
    for (int v = 0; v < 2; ++v) {
        statemachine::Layout l;
        if (!statemachine::parse_tick(v ? kTick247 : kTick250, statemachine::kTickLength, l) || l.state_off != 0x10 ||
            l.next_off != 0x14 || l.init_slot != 4 || l.term_slot != 6) FAIL();
    }
    if (code::length(statemachine::kTickPattern) != statemachine::kTickLength) FAIL();
    if (code::length("8B ?? 01") != 3) FAIL();
    char name[64];
    if (!rtti::demangle(".?AVAirNote@projView@@", name, sizeof(name)) || std::strcmp(name, "projView::AirNote")) FAIL();
    if (!rtti::demangle(".?AUAckAdale@@", name, sizeof(name)) || std::strcmp(name, "AckAdale")) FAIL();
    if (rtti::demangle(".?AV?$StateMachine@VImpl@@@earth@@", name, sizeof(name))) FAIL();
    if (rtti::demangle(".?AVAirNote@projView@@", name, 8)) FAIL();
    ModAPI api{};
    api.struct_version = offsetof(ModAPI, get_module_base) + sizeof(api.get_module_base);
    api.scan_pattern = &fake_scan;
    api.get_module_base = &fake_base;
    if (!CHUSAN_HAS(&api, get_module_base) || CHUSAN_HAS(&api, resolve_recipe)) FAIL();
    if (code::scan_unique_in(&api, "t", "", 0x80, 0x200) != 0) FAIL();
    if (code::scan_unique_in(&api, "t", "", 0x150, 0x300) != 0x400000 + 0x180) FAIL();
    if (code::scan_unique_in(&api, "t", "", 0x150, 0x180) != 0) FAIL();

    // live counters: layout from the real bytes, totals from a made-up object
    for (int v = 0; v < 2; ++v) {
        std::uint32_t off = 0;
        live::Layout l;
        if (!live::parse_ended(v ? kEnded247 : kEnded250, live::kEndedLength, off) || off != 0x18 ||
            !live::parse_judged(v ? kJudged247 : kJudged250, live::kJudgedLength, l) ||
            !live::parse_sum(v ? kSum247 : kSum250, sizeof(kSum250), l) ||
            !live::parse_timing(v ? kTiming247 : kTiming250, live::kTimingLength, l) || l.kind_off != 0x2c ||
            l.timing_off != 0x58) FAIL();
        std::uint8_t object[0x400] = {1};
        for (std::uint32_t t = 0; t < l.types; ++t) {
            std::uint8_t* block = object + l.first + t * l.stride;
            const std::uint32_t notes = 200, kinds[5] = {1, 2, 3, 94, 100}, fast = 4, late = 5;
            std::memcpy(block, &notes, 4);
            std::memcpy(block + l.kind_off, kinds, sizeof(kinds));
            std::memcpy(block + l.timing_off + 4 * (3 * 3 + 1), &fast, 4);
            std::memcpy(block + l.timing_off + 4 * (3 * 3 + 2), &late, 4);
            std::memcpy(block + l.timing_off + 4 * (4 * 3 + 1), &late, 4);  // kind 4: not in FAST / LATE
        }
        live::Counts c;
        if (!live::parse_counts(object, sizeof(object), l, c) || c.notes != 1000 || c.miss != 5 || c.attack != 10 ||
            c.justice != 15 || c.justice_critical != 970 || c.fast != 20 || c.late != 25 || c.judged() != 1000 ||
            c.score() != 999700 || c.max_score() != c.score()) FAIL();
        object[0] = 0;
        if (live::parse_counts(object, sizeof(object), l, c)) FAIL();
    }
    // a real result of the game: 954 notes, 491 / 233 / 230 / 0 -> 884601
    live::Counts real;
    real.notes = 954, real.justice_critical = 491, real.justice = 233, real.attack = 230;
    if (real.score() != 884601) FAIL();

    // what is new since the frame before
    live::Changes changes;
    live::Counts frame;
    frame.notes = 100;
    if (changes.update(frame).miss || !changes.restarted) FAIL();
    frame.miss = 2, frame.justice = 3;
    live::Counts added = changes.update(frame);
    if (added.miss != 2 || added.justice != 3 || added.attack || changes.restarted) FAIL();
    if (changes.update(frame).judged()) FAIL();
    frame.miss = 0, frame.justice = 1;  // a retry
    added = changes.update(frame);
    if (added.judged() || !changes.restarted) FAIL();
    frame.notes = 200, frame.miss = 9;  // another chart
    if (changes.update(frame).miss || !changes.restarted) FAIL();

    using scene::Scene;
    if (scene::from_play_state(4) != Scene::MapSelect || scene::from_play_state(5) != Scene::TicketSelect ||
        scene::from_play_state(6) != Scene::SongSelect || scene::from_play_state(11) != Scene::Track ||
        scene::from_play_state(12) != Scene::Result || scene::from_play_state(13) != Scene::TotalResult ||
        scene::from_play_state(14) != Scene::UserBox || scene::from_play_state(15) != Scene::CreditEnd ||
        scene::from_play_state(16) != Scene::CreditEnd || scene::from_play_state(-1) != Scene::Unknown ||
        std::strcmp(scene::name(Scene::CreditEnd), "CreditEnd")) FAIL();

    const char* text = "a\xC3\xA9\xE3\x81\x82\xF0\x9F\x8E\xB5\xFF\xE3";
    const unsigned expected[] = {'a', 0xE9, 0x3042, 0x1F3B5, 0xFFFD, 0xFFFD};
    for (unsigned e : expected)
        if (draw::next_character(text) != e) FAIL();
    if (*text) FAIL();

    int ran = 0;
    if (!guarded_ok(ran) || ran != 1 || guarded_fault()) FAIL();
    std::printf(fail ? "%d FAILED\n" : "all passed\n", fail);
    return fail;
}
