# Rendering & camera (D3D9 layer)

> To show text or boxes, you do not need this page: use `chusan/draw.h`
> (example 03).

## Drawing without breaking the game's picture

`on_frame` runs just before the picture is shown. If you use Direct3D there
yourself, restore **everything** you change, or the game's next picture will
be wrong. `Canvas::flush` in `draw.h` is a complete example to copy:

1. Create a state block (`CreateStateBlock(D3DSBT_ALL)`): it remembers the
   states, shaders, textures and viewport. Create it for each frame and
   release it after: one that you keep makes a display mode change fail.
2. Remember the render target and the depth surface yourself: a state block
   does not.
3. Draw on the back buffer (`GetBackBuffer`): another target may be active.
4. Set every state you need. The game uses shaders, so to draw without one,
   set both shaders to `nullptr` first.
5. Put the target and the depth surface back, **then** apply the state block:
   a target change resets the viewport.

Also release any `D3DPOOL_DEFAULT` resource before a display mode change.
`draw.h` has none.

**Do not cover a screen of the game to replace it.** A panel drawn over
another screen can flicker with what is behind it. Writing the text with the game's
own text fields solves it.

The game is fully shader-based: its camera matrices **never** pass through
fixed-function `SetTransform` (verified live — hooking it catches nothing).
Everything goes through `IDirect3DDevice9::SetVertexShaderConstantF`.

This is good news for mods: the D3D9 device is reachable version-independently
via `on_frame` (the loader hooks `Present`), and patching one vtable slot
(94) intercepts every matrix the game uploads.

## The view-projection convention (measured live, 2.50)

Matrix uploads are 16-float blocks (4 vectors). A view-projection block looks
like (row-vector D3D convention):

```
x' = dot(v, column 0)   -> clean x scale, e.g. [0.80, 0, 0, 0]
y' = dot(v, column 1)   -> y scale + camera tilt mix
z'/w' = columns 2/3     -> depth; column 3 depends on position (NOT affine)
```

Distinguishing it from affine matrices (world, skinning, UI): affine uploads
have a w column of exactly `0,0,0,1` (indices 3,7,11,15). Projection-derived
blocks don't. Additional guards: `m[0] != 0`, `m[5] != 0`, `m[1] == 0`,
`m[2] == 0`.

- **FOV zoom**: multiply columns 0 and 1 (indices 0,1,4,5,8,9,12,13) by k.
  k < 1 widens the FOV, k > 1 narrows it.
- During gameplay the same filter legitimately matches several constant
  registers (c0/c4/c10 on 2.50) — different objects upload their own
  view-projection variants; scaling all of them keeps the scene coherent.


## Free camera (freeze + premultiply)

The robust way to build a controllable camera, validated live:

1. **Snapshot while idle**: keep the latest viewproj block seen per constant
   slot (`start_register + block/4`). This is the game camera's pose.
2. **Freeze on takeover**: as soon as the user moves, stop refreshing the
   snapshots and keep uploading `V_off * snapshot[slot]` instead of the live
   matrix. The game camera stays frozen; only the user's camera moves. This
   avoids fighting the game's own camera animation frame to frame.
3. **V_off = T(-pos) * R^T** (row-vector): the inverse of the virtual
   camera's model matrix, premultiplied in world space. FPS feel =
   `R = R_y(yaw) * R_x(pitch)` (yaw around world Y first, then pitch).
4. **Release** resets offsets to zero and resumes live passthrough.

What does NOT work (tried, rejected):

- **Extracting the camera position from the viewproj** to rotate around it:
  the engine's projection is not a textbook D3D perspective (the
  decomposition assumptions break), and the different viewproj variants per
  frame decompose inconsistently — objects stretch/shear.
- **Composing the offset in the game camera's local space**
  (`M_final = M_game * ...`): rotations inherit the game camera's tilt,
  producing unwanted roll.

HUD/2D elements are unaffected: they use orthographic or affine uploads that
the filter above rejects.

## Performance note

`SetVertexShaderConstantF` fires hundreds of times per frame. Keep the hook
trivial (compare, multiply, memcpy of a bounded block) and never log from it
in a shipped mod.
