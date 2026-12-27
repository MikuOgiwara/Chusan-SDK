# RTTI: calling the game's own C++ classes

> **Advanced: not needed to use the SDK's ready-made functions.**
> Unknown words (vtable, slot, `__thiscall`...): [CONCEPTS.md](CONCEPTS.md).

## What RTTI is

`chusanApp.exe` was built with MSVC run-time type information enabled: every
polymorphic class in the binary carries its own mangled name string, and that
name is recoverable — the game binary literally names its own classes. Over
4600 polymorphic classes are resolvable this way on supported builds
(`projView::*` for game/view code, `sea::*`/`air::*`/`fennel::*` for the
engine layers, and many more).

`ModAPI::resolve_class_vtable` turns one of those names into the class's
vtable address at runtime, by walking the exe's RTTI metadata:

```cpp
std::uintptr_t (*resolve_class_vtable)(const char* class_name);
```

```cpp
std::uintptr_t vtable = api->resolve_class_vtable("projView::PlayMusicResultScoreObject");
if (vtable == 0) {
    api->log("my_mod", "class not present on this build");
    return;
}
// vtable = absolute address of the vtable; first slot = first virtual function
```

Pass the plain C++ name (`"projView::PlayMusicResultScoreObject"`), not the
mangled MSVC form. Returns 0 if the class doesn't exist on this build. No
offsets are involved — the same call works on every supported game version.

## Calling a virtual function through the vtable

A vtable is an array of function pointers. Slot index = the virtual
function's declaration order in the class. To call slot N on an object
instance:

```cpp
// vtable from resolve_class_vtable; `instance` is a pointer to a live
// object of that class (e.g. read out of a RegisterContext register in a
// mid-hook callback).
void** slots = reinterpret_cast<void**>(vtable);

// x86: MSVC member functions use __thiscall — `this` goes in ecx,
// remaining arguments on the stack, callee cleans up.
using FnType = int(__thiscall*)(void* self, int arg);
auto fn = reinterpret_cast<FnType>(slots[N]);
int result = fn(instance, 42);
```

`include/chusan/glue.h` packages this as ready-made templates
(`chusan::call_virtual`, `call_member`, `call_function`) so you don't have
to write the cast boilerplate yourself.

Two warnings before you trust a slot number:

- **Slots 0/1 are the virtual destructors** when the class has them (MSVC
  emits both the deleting and non-deleting destructor variants). Every other
  virtual shifts down by two. When in doubt, assume slots 0/1 are taken.
- **Slot order must be verified per class.** Declaration order is the rule,
  but you confirm a slot by matching it against something observable —
  cross-check against the decompiled class, against a build where the
  function is already known, or by behavior (call it and see what changes).
  Resolve a class you already understand first and verify your indexing
  scheme against it before trusting numbers for an unexplored class.

The hard part is usually not the call but getting a valid `instance` — the
vtable alone doesn't give you one. Typical source: a mid-hook installed at a
member function of that class, where `ctx.ecx` *is* the `this` pointer
(that's what `__thiscall` means in practice), captured and reused later.

## Going the other way: vtable -> class name

```cpp
#include <chusan/util.h>
char name[128];
std::uint32_t vt = chusan::code::read<std::uint32_t>(api, ctx.ecx);   // vtable of *this
if (chusan::rtti::class_name(api, vt, name, sizeof(name)))
    chusan::logf(api, "my_mod", "this is a %s", name);
```

Reads the RTTI locator at `vtable[-1]`, so it works on any vtable address.
Template and anonymous-namespace classes are refused (their mangled name does
not map to a plain one). With it a mod can walk an object graph and name what
it finds.

## `vtables.h` / `classes.h` naming

A generated C++ identifier cannot be both a class and a namespace: when a
class has nested classes (`PlaySelectMusicObject` has `Impl`), the namespace
keeps the name and the class itself gets a **trailing underscore**:
`chusan::vt::projView::PlaySelectMusicObject_::class_name` is
`"projView::PlaySelectMusicObject"`, and `...::PlaySelectMusicObject::Impl`
is the nested class. Search the header for `Name_` when `Name` only gives you
a namespace.

## Finding class names

Three routes:

- **`include/chusan/classes.h`** — compile-time constants for the 2204
  classes whose names are plain identifier paths:
  `chusan::classes::sea::Camera` instead of the string `"sea::Camera"`.
  Typos become compile errors and your IDE autocompletes. Template and
  anonymous-namespace classes aren't representable this way — use their
  string names from CLASSES.txt.
- **`docs/VTABLES.txt`** — every class's vtable slot map: slot count and
  the RVA behind each slot. Function *names* don't survive compilation
  (MSVC strips them; only class names remain in RTTI), so a slot is
  anonymous — but it is callable at runtime
  (`chusan::call_virtual(vtable, slot, instance)`), and the RVA lets you
  decompile exactly that function in Ghidra (ImageBase + RVA) to learn what
  it does. Slot indices survive game updates far more often than addresses.
- **`include/chusan/vtables.h`** — the same data as compile-time structs:
  `chusan::vt::sea::Camera::class_name`, `::slot_count`, `::bases[]`.
  Deliberately contains **no addresses** (those are per-build; they stay in
  VTABLES.txt), so code written against it keeps compiling and working
  across game versions. Use `slot_count` to bounds-check before calling a
  slot.

- **`docs/CLASSES.md`** — the class catalog, grouped by subsystem with a
  one-line description of each namespace (`projView` = view layer,
  `sea` = renderer, `earth` = object framework…). Start here to discover
  what exists.
- **`docs/CLASSES.txt`** — the flat list: every resolvable class of the
  reference build (4642), sorted, with its vtable VA for that build. Grep it
  for a keyword (`AirNote`, `Camera`, `Stage`…). The 98 std::function /
  boost::bind internals that need full function-signature demangling stay in
  raw mangled form at the bottom — they still resolve via
  `resolve_class_vtable` if you pass the mangled name verbatim, but have no
  modding value.
- **Ghidra**: run its `RecoverClassesFromRTTI` script on `chusanApp.exe` to see
  the classes next to their code, sorted by namespace.
- **In the game**: `resolve_class_vtable` returns 0 when a class does not exist
  in your version.

## Verified example classes

These resolve on the supported builds and are known-good entry points:

| Class | Role |
|---|---|
| `projView::PlayMusicResultScoreObject` | result screen score object — the panel that displays score/judgments after a track (the loader's own ResultScreen hook anchors on one of its virtuals) |
| `projView::AirNote` | gameplay note object for AIR notes (the hold-your-hand-up notes) |
| `projView::CacheManager` | asset cache manager in the view layer |

## Limits — read this before designing around RTTI

- **No field layouts.** RTTI gives you the class name and its vtable —
  nothing about where members live inside the object. Read field offsets
  from the game's code ([WALKTHROUGH.md](WALKTHROUGH.md), part 2, step 2).
- **No parameter or return types.** A vtable slot is a raw code pointer.
  You supply the signature yourself, from decompilation or experimentation.
- **Classes without virtual methods have no vtable** and do not appear in
  the RTTI index at all — `resolve_class_vtable` returns 0 for them even
  though the class exists in the binary. Pure-data structs and classes with
  only non-virtual methods are invisible to this API.
- **Slot order is per-class homework** (see the warnings above). Nothing in
  RTTI tells you which slot does what.
