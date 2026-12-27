# Concepts

The words used in this SDK, in plain language. **Part 1 is enough to write
mods.** Part 2 is for people who look for new places in the game, to add
something the SDK does not have yet.

## Part 1: how a mod works

**Mod.** A DLL file (a library of code) in the game's `mods\` folder. Once
loaded, it runs inside the game: it can read and change everything the game
can. That is also why a mistake can crash the game.

**Loader.** `mod_loader.dll`. It starts with the game, loads every DLL of
`mods\`, and gives each one a list of functions: the **ModAPI**.

**Callback.** A function **you** write and the loader calls later. You give it
its name once, at the start ("registering"):

```
game starts ──> loader ──> your CHUSAN_MOD block     runs once:
                           registers OnFrame          "call OnFrame for each frame"

each frame ───> loader ──> your OnFrame               does the work
```

So a mod has no main loop. It answers when it is called, then gives control
back quickly: while your function runs, the game waits.

**`void* user_data`.** When you register a callback, you can give one pointer.
You get it back on each call, as the last parameter. Most mods do not need it
and write `nullptr`.

**Frame.** One picture of the game, about 60 or 120 times per second.
`on_frame` is called for each of them, on the **render thread**. It is the only
place where you can draw.

**Thread.** The game does several things at once. Two callbacks can run at the
same time on two threads. Simple rule: in the other callbacks, only store
values (`std::atomic<int>` is safe for a number), and use them in `on_frame`.

**Log.** The text file where the loader and all mods write. It is your main
tool to see what happens. Which file it is: see
[TROUBLESHOOTING.md](TROUBLESHOOTING.md#where-is-the-log).

**32-bit.** The game is a 32-bit program, so a mod must be one too.
`build.bat` takes care of it.

## Part 2 (advanced): inside the game

You do not need this part to use the functions of the SDK.

**Byte, hexadecimal.** Memory is a row of bytes (0 to 255), written as two
hexadecimal digits: `00` to `FF`. `0x` in front of a number means hexadecimal:
`0x10` is 16. Numbers of several bytes are stored **in reverse**: 15000 is
`0x3A98`, stored as `98 3A 00 00`.

**Address.** The position of a byte in memory. The same byte has three
different "addresses", and mixing them up is the most common mistake:

| name | what it counts from | example | used by |
|---|---|---|---|
| **address** (VA) | the start of memory | `0x00CED6D1` | `read_memory`, `write_memory`, `mod::find`, `mod::hook`, `mod::patch`, Ghidra |
| **RVA** | the start of the game in memory | `0x008ED6D1` | `scan_pattern`, `install_mid_hook`, `install_inline_hook` |
| **file offset** | the start of `chusanApp.exe` on the disk | | `apply_patch`, hex editors |

`address = RVA + get_module_base()`. On the current versions the game starts at
`0x400000`. With the functions of `chusan/mod.h`, you only use addresses.

**Disassembler.** A program that shows the game's code (Ghidra, for example).
The game's source code is not available: you read processor instructions, or a
guess of the original code ("decompiled" code).

**Register.** A small box inside the processor that holds one number: `eax`,
`ebx`, `ecx`, `edx`, `esi`, `edi`, `ebp`, `esp`. In a hook you read them as
`ctx.eax` and so on.

**Stack.** Memory used for function calls; `esp` points to its top. At the
first instruction of a function:

```
[esp]      the address the function will return to
[esp+4]    1st parameter (4 bytes each, when it is on the stack)
[esp+8]    2nd parameter
```

It has little room (1 MB). Put big arrays in `static` variables, not in local
ones.

**Calling convention.** Where a function expects its parameters. If yours is
different from the game's, the game crashes.

| convention | parameters | found on |
|---|---|---|
| `__cdecl` | all on the stack, the caller cleans up | plain functions |
| `__stdcall` | all on the stack, the function cleans up | Windows functions |
| `__thiscall` | the object (`this`) in `ecx`, the rest on the stack | methods of a class |

**Pattern** (signature). A description of a piece of code by its bytes, with
`??` for those that change between versions: `6A 06 8B CF E8 ?? ?? ?? ??`.
This is how a mod finds a place without its address. It must match **exactly
once**. [WALKTHROUGH.md](WALKTHROUGH.md) shows how to make one.

**Offset.** A distance in bytes. "The score is at offset 0x20 of the object"
means: at the address of the object + 0x20. Offsets change between versions
too, so read them from the game's code when you can.

**Patch.** Replacing bytes of the game's code. Use `mod::patch`. The game's
code is read-only, so `write_memory` cannot change it; that function is for
data.

**Hook.** Making the game run your function when it reaches a place.

| | mid-hook (`mod::hook`) | inline hook (`install_inline_hook`) |
|---|---|---|
| where | almost any instruction | the start of a function |
| what it does | runs your function, then the game continues | your function **replaces** the game's one |
| can read and change the registers and the stack | yes | it receives the parameters |
| can stop the game's code from running | no | yes: do not call the original |
| if your code crashes | your mod is turned off, the game continues | **the game crashes** |

Start with a mid-hook.

**Class, object.** The game is written in C++. A class is a type (`TapNote`),
an object is one thing of that type (this note).

**Vtable.** A class's table of functions. Each object of a class that has one
starts with the address of this table. A **slot** is a line of the table.

**RTTI.** Information that C++ leaves in the exe. It contains the **names** of
the game's classes, so `resolve_class_vtable("projView::TapNote")` works on
every version. It gives no function names and no list of fields.
[RTTI.md](RTTI.md)

**Thunk.** A tiny function that only jumps to the real one. The game calls
most of its functions through thunks. `code::follow_jumps` goes to the real
one.

**State machine.** How the game runs a sequence, such as a credit or a track:
a current state with a number, and functions to enter, update and leave each
state. `chusan/scene.h` follows them for you. [CODE.md](CODE.md)

**Recipe.** A place in the game that the loader already knows how to find.
`resolve_recipe("name")` gives its address. [RECIPES.md](RECIPES.md)
