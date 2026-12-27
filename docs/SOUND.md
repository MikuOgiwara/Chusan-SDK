# Sound

## Music and effects volume

**Start here** (example 09). `sound::Mixer` changes the volume of everything of
one kind:

```cpp
#include <chusan/sound.h>

static chusan::sound::Mixer g_mixer;

g_mixer.resolve(api, "my_mod");                    // once, in ModOnLoad
g_mixer.set_volume(chusan::sound::kMusic, 0.5f);   // in on_frame
g_mixer.bypass_cabinet_equalizers(true);           // in on_frame, for headphones
```

| bus | what goes through it |
|---|---|
| `kMusic` | the music |
| `kEffects` | the sound effects |
| `kMusicWoofer`, `kEffectsWoofer` | the same two, for the cabinet's woofers |

The game's own volume is not always 1.0: read it with `get_volume` before the
first change. These functions return `false` until the sound is started, and
the game can set its own values again, so set yours again about once a second.
This class has not been run in the game yet.

# Sound channels

For one kind of sound only (tap, slide, air...).

The game plays everything through a fixed set of channels (51 on 2.50) on
top of CRI Atom. `chusan/sound.h` resolves the game's own channel functions
by signature (unique on 2.47 and 2.50).

```cpp
#include <chusan/sound.h>

chusan::sound::Api snd = chusan::sound::resolve(api, "my_mod");   // at load
if (snd.ok()) {
    std::uint32_t ch = 2;
    snd.set_volume(&ch, 0.5f);
}
```

| function | does |
|---|---|
| `count()` | number of channels |
| `set_volume(&ch, volume)` | 1.0 = the channel's normal volume |
| `set_paused(&ch, paused)` | pause / resume |
| `stop(&ch)` | stops what the channel plays (refused for channels the game marks as protected) |
| `stop_all()` | every channel |

All are cdecl and take a **pointer** to the channel index. Call them on the
game / render thread (`on_frame`, a mid-hook), not from another thread. An
index out of range is ignored by the game.

## Keeping a volume

The game sets volumes itself (options, fades), so a volume set once does not
stay. `Api::set_volume_load` is a mid-hook point inside "set channel volume",
on the instruction that loads the volume about to be given to the channel:

- `[esp+8]`: pointer to the channel index;
- `[esp+0xC]`: the volume (float) - overwrite it to replace it.

Your own `set_volume` calls go through the same hook: use a flag to leave
them alone.

This is not enough to change a channel for good: every play sets the
channel's volume back to 1.0 by calling `setVolume` on the channel's
`sound::Sound` object directly (vtable +0x54, thiscall `(float volume)`),
without going through "set channel volume". To keep a volume, hook that
virtual instead (`resolve_class_vtable("sound::Sound")`); the object of
channel `n` is what the recipe `sound_channel_object` returns for `n`.

## Channel use

The executable holds no channel names. Use observed on 2.50:

| ch | use | ch | use |
|---|---|---|---|
| 0 | test tone | 24 | chara tap |
| 1 | error | 25 | game effects |
| 2, 3 | music | 26 | skill action |
| 4 | air | 27..32 | slide hold (start, 1..4, end) |
| 5..7 | tap (justice critical, critical, attack) | 33..38 | air hold (start, 1..4, end) |
| 8, 9 | hold (justice critical, critical) | 44, 45 | song preview (song select, one after the other) |
| 17 | guide tone | 46, 47 | song music in game (`projGame::PlayMusic`) |
| 18..20 | air hold (justice critical, critical, attack) | 10..16, 39..43, 48, 49 | not identified |
| 21..23 | flick (justice critical, critical, attack) | 50 | system voice |

These functions have not been run in the game through the SDK yet.
