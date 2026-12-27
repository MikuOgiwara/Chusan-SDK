# Advanced: adding something new

> **You do not need this page to write a mod.** Look in
> ["I want to..."](../README.md#i-want-to) first: what is there needs no Ghidra
> and no byte pattern. This page is for people who want to find something that
> **the SDK does not have yet**, usually to add it to the SDK for everyone.

It shows how two functions of [`game.h`](../include/chusan/game.h) were made:
`set_result_screen_time` and `change_score`. Words in *italics* are explained
in [CONCEPTS.md](CONCEPTS.md), part 2.

You need a *disassembler* to look at the game's code.
[Ghidra](https://ghidra-sre.org) is free. Open `chusanApp.exe` in it, accept
the default analysis (it is long, an hour or more), and save the project.

## Part 1: change a number (`set_result_screen_time`)

**The idea.** The score screen closes after 15 seconds. We want 60.

### Step 1. Guess what to look for

The game must say "15 seconds" somewhere. Programs often count time in
milliseconds, so we look for **15000**. In hexadecimal that is `3A98`, and the
processor stores the bytes of a number in reverse: `98 3A 00 00`.

The instruction "push this number" is `68` followed by the number:
`68 98 3A 00 00`.

### Step 2. Find every place, keep the right ones

In Ghidra: *Search > Memory*, hex, `68 98 3A 00 00`. There are **8** places on
2.50 and 6 on 2.47. Only some of them are about the score screen.

To know which ones, find which class each place belongs to. The class of the
score screen is easy to guess from [CLASSES.md](CLASSES.md):
`projView::PlayMusicResultScoreObject`. Its code is in the functions of its
*vtable* ([VTABLES.txt](VTABLES.txt) lists them) and the functions they call.
Two of the places are there. They look like this on 2.50:

```
6A 06             push 6
8B CF             mov  ecx, edi
E8 FC 8B 75 FF    call setStep       (a name we chose, the game has none)
68 98 3A 00 00    push 15000
8B CF             mov  ecx, edi
E8 ...            call setWait
```

"Go to step 6, wait 15000 ms": this is our number. The second place is the same
with one more instruction, for a player who skips the counting.

### Step 3. Describe the place without its address

The address is different in each version, so we must not write it down. We
describe the **bytes around it** instead: this is a *pattern*, also called a
signature.

Here is the same place in the two versions:

```
2.50   6A 06 8B CF E8 FC 8B 75 FF 68 98 3A 00 00 8B CF E8
2.47   6A 06 8B CF E8 D2 D9 77 FF 68 98 3A 00 00 8B CF E8
                      ^^^^^^^^^^^
```

Only four bytes changed: the distance to the function that is called. Replace
them with `??`, which means "any byte":

```
6A 06 8B CF E8 ?? ?? ?? ?? 68 98 3A 00 00 8B CF E8
```

**What to replace with `??`**

| bytes | why |
|---|---|
| the 4 bytes after `E8` (call) or `E9` (jump) | a distance, it changes when the code moves |
| an address inside the game (on these versions, a number from `00400000` to about `02300000`) | things move |
| the place of a field in an object, if you can | fields move when the game adds one |

Keep the rest. With too many `??`, the pattern matches other places.

### Step 4. Check that it matches exactly once

| pattern | 2.50 | 2.47 |
|---|---|---|
| `68 98 3A 00 00` | 8 places | 6 places |
| the full pattern | **1** | **1** |

A pattern that matches several times is not a pattern: make it longer. A
pattern you checked on one version only will often fail on the next one.

Two ways to check:
- in Ghidra, with the search of step 2 (`.` or `??` for any byte);
- in the game, with `mod::find`: it returns 0 and writes a line in the log when
  the pattern is absent or is there several times.

### Step 5. Count to the number, and write the code

The number starts 10 bytes after the start of the pattern:

```
6A 06 8B CF E8 ?? ?? ?? ?? 68 98 3A 00 00
0  1  2  3  4  5  6  7  8  9  10
```

```cpp
const std::uintptr_t start = mod::find("6A 06 8B CF E8 ?? ?? ?? ?? 68 98 3A 00 00 8B CF E8");
const std::uint32_t milliseconds = 60000;
if (start) mod::patch("score screen time", start + 10, &milliseconds, 4);
```

`mod::find` already refuses a pattern that matches zero or several times.
`set_result_screen_time` does one more thing: it finds **both** places before it changes the
first. If the next version of the game is different, the mod does nothing
instead of changing half of it.

## Part 2: change a value on its way (`change_score`)

**The idea.** The SCORE at the top of the play screen goes up from 0. We want
it to start at 1,010,000 and go down.

There is no number to replace this time: the score changes all the time. We
want to run our own code each time the game shows it. That is a *hook*.

### Step 1. Find who already knows the answer

Before you compute something, check if the game already does. One of the
game's own display options shows "maximum minus the points lost", so the game
already counts the points lost. This code must contain the maximum, 1010000
(`0F6950`, so the bytes `50 69 0F 00`). Many places use this number, so we
narrow the search down:

| search (same counts on 2.47 and 2.50) | places |
|---|---|
| `50 69 0F 00` | 23 |
| `BB 50 69 0F 00` (`mov ebx, 1010000`) | 2 |
| the full pattern (`kLossPattern` in `game.h`) | **1** |

You cannot know at the start that `mov ebx` is the right one: look at the
places one by one in Ghidra. The one we want must **check an option**
(`cmp ..., 2`, then a jump), **call functions** to get a value, and **use the
maximum**. The full pattern covers these three things, so it matches only
there:

```
+0x33   call tracker(playData)
+0x3A   call loss(tracker)
+0x3F   mov  ebx, 1010000        (the number itself is at +0x40)
```

### Step 2. Read the positions from the code

`tracker` and `loss` are tiny functions. They only say **where** things are:

```
8D 41 XX            lea eax, [ecx + XX]         C3   ret
8B 81 XX XX XX XX   mov eax, [ecx + XXXXXXXX]   C3   ret
```

The points lost are at `playData + XX + XXXXXXXX`. These numbers can change
with the version, so the mod does not contain them. It **reads them in the
code of the running game**:

```cpp
code::call_target(api, loss_code + 0x33)         // where does this call go?
code::read_original(api, address, bytes, size)   // the game's own bytes there
code::match(bytes, size, "8D 41 ?? C3")          // is it what we expect?
```

If a function has another shape, `match` fails and the mod stays off. This is
the most important habit: **check, and do nothing when in doubt**. A mod that
does nothing is a small problem. A mod that writes to the wrong place crashes
the game.

### Step 3. Choose where to hook

The game calls `setScore(board, score)` to refresh the board. We hook the start
of `setScore`. When our code runs:

- the *stack* (`ctx.esp`) holds the address `setScore` will return to, then
  the score;
- the *register* `esi` still holds the play data, because the code that calls
  `setScore` keeps it there (seen in Ghidra).

`setScore` is also called from other places, where `esi` is something else. The
return address tells who is calling, so we only act for the board:

```cpp
if (code::read<std::uint32_t>(api, ctx.esp) != return_address) return;
code::write<std::int32_t>(api, ctx.esp + 4, new_score);
```

Not every address can be hooked: see [CODE.md](CODE.md), "Where a mid-hook can
go". The start of a function is usually a good place.

### Step 4. Test

Start the game, read the log, play a track. When it does not work, one of these
questions finds the cause:

1. Is the mod loaded? (its first line in the log)
2. Is the pattern found? (`scan_pattern: found`)
3. Does the hook run? (write one line in the log, the first time only)
4. Are the values the ones you expect? (write them in the log)

More in [TROUBLESHOOTING.md](TROUBLESHOOTING.md).

## Put it in the SDK

Once it works, nobody else should have to search for it:

1. Put the pattern and the checks in a header, behind **one function with a
   clear name** that returns `false` when the game is different. `game.h` is
   the model: the patterns stay in `namespace detail`, and nobody has to look
   at them.
2. Add the function to `tests/exe_test.cpp`, and run the test on the exe of
   **each** version.
3. Write a short example that only calls the function, with no pattern in it.
4. Add a line to the "I want to..." table of the README.

## A method for your own idea

1. Say what you want in one sentence, with something you can **see** change.
2. Look in the SDK first: [the table in the README](../README.md#i-want-to).
3. Find a way in. One of these usually works:
   - a **class name** in [CLASSES.md](CLASSES.md);
   - a **number** you know (15000 ms, 1010000 points);
   - a **text** that is in the exe;
   - a **sequence**: `statemachine::trace` writes its states in the log while
     you play;
   - a **file** that is opened at that moment: `trace` in example 06.
4. Write a pattern, check that it matches once in each version you have.
5. First version of the mod: only write in the log. Change things after.
6. Change one thing at a time, and test.

More ways to search: [STATIC_ANALYSIS.md](STATIC_ANALYSIS.md).
