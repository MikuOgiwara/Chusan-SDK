# Getting started

From nothing to a mod running in the game. You do not need Ghidra, and you do
not need to know the game's code. Some C++ helps, but you can start by changing the examples.

You need Windows, and the game with the mod loader already working: the game
starts, and there is a log in its `mods\` folder.

## 1. Install Visual Studio (once)

1. Download **Visual Studio Community** (free) from
   <https://visualstudio.microsoft.com>.
2. In the installer, tick **Desktop development with C++** and install.

This also installs CMake, the tool that prepares the build. You do not have to
open Visual Studio to build a mod. To edit the files, any editor works.

## 2. Create a mod

Open a terminal (PowerShell or Command Prompt) in the folder where you want
your mods. Use the path of your SDK instead of `C:\sdk`:

```
C:\sdk\new-mod.bat my_mod
```

This creates:

```
my_mod\
  main.cpp          your mod
  CMakeLists.txt    how to build it, usually nothing to change
```

`main.cpp` is a complete mod:

```cpp
#include <chusan/mod.h>

using namespace chusan;

// Runs once, when the game starts.
CHUSAN_MOD("my_mod") {
    if (!mod::enabled()) return;  // [my_mod] enabled=0 in modLoaderConfig.ini
    mod::log("hello");
}
```

## 3. Build it

```
C:\sdk\build.bat my_mod
```

The first build takes a little longer. At the end you see:

```
Built: ...\my_mod\build\Release\my_mod.dll
```

If you see `error` instead: [TROUBLESHOOTING.md](TROUBLESHOOTING.md#the-build-fails).

## 4. Put it in the game

**Close the game**, then copy `my_mod.dll` into the game's `mods\` folder:

```
bin\
  chusanApp.exe
  mod_loader.dll
  mods\
    my_mod.dll              <- here, not in a subfolder
    modLoaderConfig.ini     <- the settings of every mod
    latest.log              <- or mod_loader.log
```

`build.bat` can copy it for you. Give it the `mods` folder as a second
parameter, with quotes if the path has spaces:

```
C:\sdk\build.bat my_mod "D:\game\bin\mods"
```

## 5. Start the game and read the log

Open `mods\latest.log` (or `mods\mod_loader.log`,
[why two names?](TROUBLESHOOTING.md#where-is-the-log)) and search for your
mod's name:

```
[mod_loader] loading my_mod.dll (...)
[my_mod] hello
```

**Your mod works.** If the lines are not there:
[TROUBLESHOOTING.md](TROUBLESHOOTING.md#my-mod-does-nothing).

## 6. Continue

From now on, always the same loop: change `main.cpp`, close the game, build,
start the game, look at the screen and the log.

1. Do the [examples](../examples/README.md) in order. Each one adds one idea.
   Build one with `build.bat`, try it in the game, then change something in it.
2. To start your mod from an example, copy the content of its `main.cpp` into
   yours, and change the name inside `CHUSAN_MOD("...")`.
3. Do not know a word? [CONCEPTS.md](CONCEPTS.md), part 1.
4. Want to do something else? Look in
   ["I want to..."](../README.md#i-want-to). You never need Ghidra for what is
   in that table.

## Share your mod

Give people the DLL from `build\Release\` (and your `mods\my_mod\` folder if
you have one). They need the mod loader, and nothing else to install. Tell them
the game versions you **tested**, and the settings.
