# Assets: files, formats, and overriding game content

> Start with example 06 ([06_replace_file](../examples/06_replace_file/main.cpp)):
> it replaces any file by its name.

How a mod replaces or inspects game assets: textures, UI text, 3D stages,
audio. All of it goes through the loader's file-open hooks — you never patch
files on disk.

## The override mechanism (modapi.h)

`register_asset_resolver` intercepts every plain read-only file open the
game makes (both `fopen` and `CreateFileW` — the game uses both, the loader
hooks both). Your callback gets the absolute `real_path` (already past any
virtual mount, e.g. `C:\mount\Option\A400\music\music8242\...dds`) and may
write a replacement path to redirect the open.

Rules that bite if ignored:

- **A single logical asset can resolve to several distinct real_paths**
  (different subsystems request it differently) — your override is only
  visible if you match the path actually read at render time.
- **Never call fopen/CreateFileW from inside your resolver** — the hooks
  dispatch process-wide and you will recurse unboundedly (CreateFileA is a
  wrapper over the hooked CreateFileW, it does not dodge). Use
  `get_real_file_size` / `read_real_file` instead.
- **`set_asset_trace_logging(true)`** logs every intercepted open — this is
  how you find an asset's real_path. Noisy (hundreds per screen): enable it
  right before the action you're investigating, disable right after.
- **Several mods:** for each file, the first resolver that gives a path wins.
  The next ones are not called for that file, so a mod that only watches the
  files can miss some.
- Resolvers can be called from several threads at the same time. Fill your
  tables in `ModOnLoad`, and only read them afterwards.

## File formats

### `.srd` — Surfride scenes (UI layout + text)

Surfride is the UI middleware; `.srd` files describe whole screens.

Structure (confirmed by walking a 1622-block file end-to-end):

```
16-byte "VTBF" header
then a FLAT sequential chain of vtc0 blocks to EOF:
  tag(4) = "vtc0" | size(4) | payload(size)
```

**The size field is load-bearing.** The game's parser
(`FUN_01263c30`/`FUN_01263aa0`, 2.50) trusts each block's declared size to
find the next block — if you resize a string inside a block without
updating that block's size field, the parser walks into garbage and crashes
(0xC0000005). The fix is local: only the *containing* block's size needs
updating (the chain is flat, no upward propagation). The simplest change
keeps the same number of bytes (UTF-8): then no size changes.

Side note: adding **new** scene elements (not just editing text) requires
bumping element-count fields right after the `PROJ` chunk tag.

### Text inside .srd: `surfride::SrTextCast`

The Surfride text object. Resolvable via RTTI
(`resolve_class_vtable("surfride::SrTextCast")`).

- `SrTextCast_data + 0xdc` — the **live displayed text**, MSVC `std::string`
  SSO layout (`+0xdc` data ptr/inline buffer, `+0xec` length, `+0xf0`
  capacity, inline capacity 15)
- `vfunction48` — the text **setter** (confirmed)
- `vfunction33` — the paired **getter** (checks a resource-ready flag, falls
  back to a static empty string)
- Instantiated via `FactoryConstructor<SrTextCast, SrCast>` — data-driven,
  no static call sites

Caveat: a few UI strings double as logic keys (special-cased comparisons
against exact Japanese text were the leading theory for 4 formerly-crashing
screens). Changing text can have non-visual effects.

### `data/db/*TableRecord.bin` — database text

Song names, labels, etc. They can be replaced through the same resolver
mechanism, like any other file.

### `.dds` — textures (some with text baked in)

Some UI text is **pixels, not strings** — text patching can't reach it; you
must replace the texture. Confirmed examples (screen → file):

| Screen | File |
|---|---|
| Music list sort buttons (ASC/DESC) | `data/surfboard/texture/CHU_UI_Sort_00_v12.dds` |
| Result screen score | `.../CHU_UI_Result_score_00.dds` |
| Result screen score digits | `.../CHU_UI_Result_score_NUM_00.dds` |
| Music select | `.../CHU_UI_select_00.dds`, `.../CHU_UI_select_tag_base_v11.dds` |
| Daily bonus | `.../CHU_UI_Common_DailyBonus_00.dds` |

There is no automated "has embedded text" detector — convert to PNG and
look. DXT formats open fine with common image tools.

### `.afb` — 3D stage backgrounds

Chunk-based binary (RIFF-like: tag + size + header-length). Tags seen:
`FILS` (outer) → `FILE` → `AFNC`, plus `PROJ` (camera/projection data),
`PNCT` (vertex buffers: Position/Normal/Color/Texcoord), `AVTS`/`Batch`
geometry batch groupings. Referenced from `Stage.xml` — see
RENDERING_PIPELINE.md.

### Audio: `.acb`/`.awb`

CRIWARE (adx2) container pairs for music. Video playback is `adx2::SofdecScene`.

## Open questions / not yet researched

- Full `.afb` chunk map and `PNCT` vertex layout.
- Which `.srd` strings are also logic keys (needs a read-breakpoint-style
  live trace — note: this game does **not** tolerate debugger attaches;
  use in-process logging hooks, never an external debugger).
- `TableRecord.bin` field schemas per table.
