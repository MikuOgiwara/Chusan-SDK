// Sound: the volume of the music and of the effects (Mixer), and the game's
// sound channels (Api).
//
//   static chusan::sound::Mixer g_mixer;
//   g_mixer.resolve(api, "my_mod");                        // in ModOnLoad
//   g_mixer.set_volume(chusan::sound::kMusic, 0.5f);       // in on_frame
//
// The functions are the game's own, found by signature (unique on 2.47
// and 2.50); they are cdecl and take a pointer to the channel index.
// Call them on the game / render thread. Details: sdk/docs/SOUND.md.

#pragma once

#include <cstdint>
#include "code.h"
#include "glue.h"
#include "modapi.h"

namespace chusan::sound {

struct Api {
    std::uint32_t(__cdecl* count)() = nullptr;
    void(__cdecl* set_volume)(std::uint32_t* channel, float volume) = nullptr;
    void(__cdecl* set_paused)(std::uint32_t* channel, int paused) = nullptr;
    void(__cdecl* stop)(std::uint32_t* channel) = nullptr;
    void(__cdecl* stop_all)() = nullptr;
    std::uintptr_t set_volume_load = 0;  // a mid-hook there can read the channel (pointer at
                                         // [esp+8]) and replace the volume (float at [esp+0xC])

    bool ok() const { return count && set_volume; }
};

inline Api resolve(const ModAPI* api, const char*) {
    Api out;
    out.count = reinterpret_cast<decltype(out.count)>(code::site(api, "sound_channel_count"));
    out.set_volume = reinterpret_cast<decltype(out.set_volume)>(code::site(api, "sound_set_volume"));
    out.set_paused = reinterpret_cast<decltype(out.set_paused)>(code::site(api, "sound_set_paused"));
    out.stop = reinterpret_cast<decltype(out.stop)>(code::site(api, "sound_stop"));
    out.stop_all = reinterpret_cast<decltype(out.stop_all)>(code::site(api, "sound_stop_all"));
    out.set_volume_load = code::site(api, "sound_set_volume_load");
    return out;
}

// ---- the mixer -------------------------------------------------------------

// The buses of the game: all the sounds of a kind go through one of them.
inline constexpr const char* kMusic = "BGM_Main";
inline constexpr const char* kEffects = "SE_Main";
inline constexpr const char* kMusicWoofer = "BGM_Sub";    // the cabinet's woofers
inline constexpr const char* kEffectsWoofer = "SE_Sub";

// Volume of each bus. Call it on the game / render thread (on_frame), once the
// sound is started: before that, get_volume and set_volume return false. The
// game can set its own volumes again: set yours again about once a second.
class Mixer {
public:
    // Call once, from ModOnLoad. False when the functions are not found.
    bool resolve(const ModAPI* api, const char* mod_name) {
        set_ = reinterpret_cast<SetFn>(code::site(api, "bus_set_volume"));
        get_ = reinterpret_cast<GetFn>(code::site(api, "bus_get_volume"));
        bypass_ = reinterpret_cast<BypassFn>(code::site(api, "bus_effect_bypass"));
        if (!ok()) api->log(mod_name, "sound mixer: not recognised on this build");
        return ok();
    }

    bool ok() const { return set_ && get_ && bypass_; }

    bool get_volume(const char* bus, float& volume) const {
        float value = -1.0f;
        if (!ok() || !guarded([&] { get_(0, bus, &value); }) || value < 0.0f) return false;
        volume = value;
        return true;
    }

    // 0 = silent. "Normal" is the game's own value, which is not always 1:
    // read it with get_volume before the first change.
    bool set_volume(const char* bus, float volume) const {
        float now = 0.0f;  // also tells if the sound is started
        return volume >= 0.0f && get_volume(bus, now) && guarded([&] { set_(0, bus, volume); });
    }

    // Turns the cabinet's speaker equalizers off (true) or on (false). On
    // headphones or PC speakers, they make the bass much too loud.
    bool bypass_cabinet_equalizers(bool off) const {
        static const char* const kEqualizers[3][2] = {{"Phone_2pass", "CRIWARE/32BandsEQ"},
                                                      {"BGM_Main", "CRIWARE/3BandsEQ"},
                                                      {"SE_Main", "CRIWARE/3BandsEQ"}};
        float now = 0.0f;
        if (!get_volume(kMusic, now)) return false;
        return guarded([&] {
            for (const auto& e : kEqualizers) bypass_(0, e[0], e[1], off ? 1 : 0);
        });
    }

private:
    // CRI's own functions, cdecl; rack 0 is the one the game uses.
    using SetFn = void(__cdecl*)(int rack, const char* bus, float volume);
    using GetFn = void(__cdecl*)(int rack, const char* bus, float* volume);
    using BypassFn = void(__cdecl*)(int rack, const char* bus, const char* effect, int bypass);

    SetFn set_ = nullptr;
    GetFn get_ = nullptr;
    BypassFn bypass_ = nullptr;
};

} // namespace chusan::sound
