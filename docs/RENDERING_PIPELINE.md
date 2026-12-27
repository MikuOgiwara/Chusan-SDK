# Render pipeline: engine architecture

How the engine renders, top to bottom. Companion to RENDERING.md, which
covers the **live-validated** D3D9 matrix path (the one mods can use). This file documents the engine's internal
architecture from static analysis; treat its specific addresses as 2.50
unless noted, and note the "superseded" section at the bottom.

## The frame loop

The graphics subsystem is called **teaGfx** (its own log strings:
`"[teaGfx] system initialize start."` — 16 `[teaGfx]` strings make good
anchors). Rendering runs on a **dedicated render thread**:

```
ceylon::DrawThread  (started via _beginthreadex)
  └─ vtable slot 1 → thread main loop
       └─ per frame: flush deferred deletes, flip double-buffer index,
          release queued GPU resources, run async task queue,
          then THE RENDER: BeginScene → draw callback → EndScene+Present
```

Key addresses (2.50):

| What | RVA |
|---|---|
| Per-frame function | `0x00a8b9e0` |
| Render step (BeginScene/draw/Present) | `0x00a8a360` |
| teaGfx device object | `0x01cc5158` (`+0x78` = `IDirect3DDevice9*`) |
| App/frame object | `0x01cc5220` (`+0x20` = draw callback) |

The per-frame draw callback (`*(app+0x20)`, called via `vtable+8`) is a
**`ceylon::scene::SceneManager`** (two vtables — multiple inheritance with
`SwapSyncTemplate<SetScene>` at `+0x0C`, mind which vtable you read slots
from). It iterates its scene list and calls `vtable[0xC]` or `vtable[0x8]`
on each registered scene.

**Thread affinity is enforced**: teaGfx checks `GetThreadId` against a
stored render-thread id (`"getDeviceCondition() failed. [caller thread
missmatch]"`). D3D9 calls must come from the render thread — which is
exactly what `on_frame` gives you (it fires inside the game's own `Present`
call, on the right thread, every frame).

The device wrapper maps `Present`'s HRESULT into an internal status enum at
`gfx+0x48` (`DEVICELOST`→1, `DEVICENOTRESET`→2, …) and has an
"inside BeginScene" flag at `gfx+0x2e9`. The device may be recreated on
`Reset` — always re-check the `on_frame` device pointer per frame.

## Deferred command-queue rendering

The engine does **not** scatter raw D3D9 calls through gameplay code.
Everything goes through a **command-pattern queue**:

- `sea::BaseCommand` is the root of a family of small tagged command
  records: `ceylon::command::DrawCommand`, `BlendStateCommand`,
  `DepthStateCommand`, `CullStateCommand`, `StencilStateCommand`,
  `ScissorStateCommand`, `ColorMaskStateCommand`, `FillStateCommand`,
  `ShaderCommand`, `RenderTargetCommandWithoutLink`, … Each carries only a
  destructor override — execution is tag-switched by a central dispatcher
  (the dispatcher itself was not pinned down).
- Scene classes queue commands; a per-scene ring buffer
  (`thunk_FUN_006014a0`, 0x38-byte stride) receives tagged records.
- `sea::StaticPrimitiveModule::vfunction8` is the draw-submission path for
  primitives: appends a 0x130-byte draw-command record into a command
  buffer, with **state-diffing batching** (identical consecutive commands
  get merged via memcmp). Batch-eligibility check (`vfunction3`) is a plain
  threshold: `field_0x168 > 0x20`.

Scene hierarchy (`sea::BasicScene` = common base, 92 vfunctions):

```
sea::BasicScene
  ├─ sea::DefaultScene        ← seen constructing camera params
  ├─ sea::DebugScene
  ├─ air::Scene               ← confirmed UNUSED for gameplay bg (2 live tests)
  ├─ air::DebugCameraScene
  ├─ adx2::SofdecScene        (video playback)
  ├─ sea::WaterScene
  └─ sea::ShadowParalellScene (directional shadows)
```

**Content is spawned by a data-driven factory**, not hardcoded call sites:
`FactoryConstructor<T, Base>` RTTI templates register classes by name, and
level data instantiates them. This is why static call-graph tracing finds
zero callers for nearly every scene/model class — don't bother, hook live.

## The gameplay background: `projView::BgStageObject` + Stage.xml/.afb

The stage background pipeline is the best-documented content path:

- **Files on disk**: `data/A000/stage/stage<NNNNNN>/Stage.xml`
  (human-readable!) naming per-stage assets:
  - `<baseFile>` → the 3D background `.afb` (what you actually see)
  - `<notesFieldFile>` → the note-lane visual `.afb`
  - `<objectFile>` → **empty in every shipped stage** (schema field for an
    unused scattered-object feature)
- **`projView::BgStageObject`** (derives from `projView::GameObjectBase`) is
  the owning class — confirmed by an exact field-list match between its XML
  deserializer and the real `Stage.xml` schema, and by a debug
  string of the game naming `projView::BgStageObject::load()`. Its vfunctions
  4/5/7/8 form an async-load state machine (load `.afb` → transition state).
  `load()` builds a `ParamCtrlTemplate<star::ForesterPlayer>` → the
  **Forester** subsystem (`star::ForesterPlayer`, `air::InstancingModel`)
  renders scattered decorative props (per-stage, not universal).
- Objects appear to be **pooled at early boot** — constructors don't fire
  per song (confirmed live); hook the load/state-transition path instead.
- **`.afb` format**: RIFF-like hierarchical chunks (`FILS` outer, `FILE`,
  `AFNC`, …; tag + size + header-length). Contains `PROJ` chunks
  (projection/camera setup) and `PNCT` vertex data
  (Position/Normal/Color/Texcoord) grouped in `AVTS`/`Batch` pairs (two
  geometry batches seen in the sample). Same chunk-walking approach as the
  solved `.srd` format applies — not fully decoded yet.

## Camera classes

- `sea::Camera` — scene-graph-facing camera type.
- `star::SglBasicCamera` ← `SglCamera` ← `SpkSpangle`/`SpkBase`. `SglCamera`
  stores orientation as 3 rows of 5 floats (identity at init) at `+0x00..+0x28`.
- One camera path decompiled (`FUN_01050350`) builds the view with genuine
  `D3DXMatrixLookAtLH` (with a sign-flip on element [0][0] — mirroring quirk)
  and a hand-built orthographic-ish projection — but it belongs to
  **e-mote** (2D character animation middleware), not the gameplay camera.
- `FUN_0075b9d0` is real orbital-camera math (pitch/yaw in degrees × π/360,
  rotate-around-target) — likely a character-preview screen camera.

## Drawing your own geometry

`ModAPI::spawn_3d_object` (proof-of-concept) constructs a
`ceylon::scene::element::Mesh` + `GeometryShape` pair mirroring the engine's
own `fennel::DebugLiner` pattern and attaches it to the next constructed
scene. Known construction facts (2.50):

- `Mesh::Mesh()` takes **no** data parameters (bare init + instance counter);
  vertex data is attached after construction via a setter triggering
  `GeometryShape::vfunction3`'s dirty-flag double-buffered vertex update.
- `GeometryShape` has no standalone ctor symbol — it's inlined into
  `SwapSyncTemplate<GeometryShape::NextBatch>`'s ctor (`0x0041f05a` /
  `0x00e5e950`).
- `GeometryShape::vfunction4` returns FourCC `0x43536847` ("GhSC").
- `air::Primitive` (+ `sea::DynamicPrimitiveUtil`) is the engine's own
  debug-draw path (`air::FilterNodeDebug::vfunction10` walks scene nodes and
  draws position/direction markers, behind a debug flag at
  `*(0x01c603e8+0x66)`).
- **Avoid** `sea::Shape`/`PrimitiveDummyShape` — despite the name, that's
  the collision/bounding-shape system.

## Superseded by live validation (September) — read RENDERING.md instead

July's investigation hooked the device at `*(0x01c84828+0x78)` (2.47) and
saw **zero** `SetTransform`/`SetVertexShaderConstantF` calls during gameplay,
concluding those paths were unused. September's live-validated work (FOV mod)
proved the opposite on the `on_frame` device: **every matrix goes through
`SetVertexShaderConstantF`** (vtable slot 94). The discrepancy is explained by
device/wrapper identity (the global points at a wrapper, possibly not the
instance that renders gameplay) — the `on_frame` device is the one that
matters, because it's the one inside `Present`. For camera/matrix work, trust
RENDERING.md.

## Open questions / not yet researched

- The central command-queue dispatcher (the tag-switch consumer).
- The exact `GeometryShape` vertex setter (only reachable via virtual
  dispatch; needs a live write-trace on `GeometryShape+0x4/0x8`).
- Full `.afb` chunk map and PNCT vertex layout.
- Which concrete scene class renders gameplay's background (14 hypotheses
  ruled out live; likely pooled `BgStageObject` loaded at boot — hook the
  load path, not the ctor).
- `air::BasicModel`'s ~46 vfunctions (the model hierarchy — a Draw/Render
  method likely lives there).
