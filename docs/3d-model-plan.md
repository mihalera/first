# MiBoX 3D model plan

## Purpose and current state

The deck's transport is drawn as real geometry on the GPU: `Source/GUI/TapeScene.cpp`
turns the constants in `Source/GUI/SceneLayout.h` into a reel, a tape pack, a
ribbon and a head, `Source/GUI/TapeSceneFrame.cpp` builds one `SceneFrame` per
frame, and the backends that draw
that same frame today are OpenGL, sokol, D3D11, D3D12, Metal, Vulkan and bgfx,
each gated on its shader tool (glslang / shaderc) and SDK being present at
configure time; without the tool that backend stays PENDING on the CPU fallback. Nothing in the scene is an image or a hand-drawn triangle list;
it is a few thousand triangles produced by arithmetic at start-up.

That is enough for the four shapes the scene has now, and it is the reason the
scene has exactly those four shapes. A gate arm, a capstan, a knurled guide
roller, a cast head block with a shield can - the parts that would make the
window read as a machine rather than as a diagram - are hand-written triangle
lists away, and each one is a C++ builder nobody can iterate on.

This plan replaces those builders with **model files**, when and only when a
model earns its place. The ground is laid in this pass; no part is swapped yet.

### What is already in place

| Piece | File | What it fixes |
| --- | --- | --- |
| Format, reader, writer | [`Source/GUI/SceneModelFormat.h`](../Source/GUI/SceneModelFormat.h) | The byte layout, the limits, and every refusal - `decodeSceneModel()` / `encodeSceneModel()` |
| Slot table | [`Source/GUI/SceneModelSlots.h`](../Source/GUI/SceneModelSlots.h) | The six parts, their storage names, triangle budgets and procedural fallbacks |
| Exporter | [`Assets/models/export_model.py`](../Assets/models/export_model.py) | OBJ (positions, normals, faces) to `.j37mesh`, with the format's own limits enforced |
| Harness | [`tests/scene_models/run.sh`](../tests/scene_models/run.sh) | Round trip, every refusal, the budget, the slot table |
| Directory | [`Assets/models/README.md`](../Assets/models/README.md) | Where a model goes and what its name must be |

Verified end to end in this pass: a 12-triangle cube exported by
`export_model.py` is 764 bytes on disk and reads back through
`decodeSceneModel()` as 24 vertices, 36 indices and bounds −0.5 … 0.5, with
normals intact.

## The parts

Each row is a slot in `SceneModelSlots.h`. The triangle budget is a ceiling per
part, and the six sum to **6 500 triangles / 156 000 bytes** of geometry - about
a fifth of one 512 px RGBA panel image, which is why a model is cheaper than the
artwork it replaces.

| Slot (`symbol`) | Part | Budget | Measured | Until a model ships |
| --- | --- | ---: | ---: | --- |
| `model_reel_flange` | Reel flange, hub, winding spokes | 1 200 | 776 | `TapeScene::buildReel()` |
| `model_tape_pack` | The wound roll between the flanges | 400 | procedural | `TapeScene::buildTapePack()` |
| `model_head_block` | Reproduce head, shield can, mounting plate | 800 | 252 | `TapeScene::buildHead()` |
| `model_guide_roller` | Guide roller and capstan beside the head | 600 | 600 | `TapeScene::buildGuideRoller()` |
| `model_chassis_panel` | Deck face plate, rails, transport cut-outs | 2 000 | 228 | The layout boxes in `SceneLayout.h` |
| `model_control_bank` | Knob bodies and keycaps in front of the deck | 1 500 | 500 | `TapeScene::buildControlBank()` |

All six slots now carry a procedural fallback in `TapeScene.cpp`, so removing or
invalidating any `.j37mesh` leaves complete geometry in place. `model_tape_pack`
intentionally stays procedural (see Non-goals below) so its vertices carry the
shader wind payload.

### Order of work

The reels first: they are the largest visible surface, they already carry the
motion (the supply and take-up angles), and a flange model is a lathe form rather
than a designed part - the safest place to prove the pipeline on screen. The head
block second, because it is where the ribbon meets the machine and therefore
where the eye is. The control bank last: its knobs are hit-tested by
`TapeScene::controlIndexAt()`, so their geometry has to keep the placement and
radius contract in `SceneLayout.h`, and a model that ignores it would make the
picture and the mouse disagree.

## The contract a model must keep

These are not preferences; a model that breaks one is refused by the reader or
misplaced on the deck.

1. **Units and frame.** Right-handed, +x right, +y up, +z toward the eye, in the
   scene's own units - the supply reel's radius is 0.22, the bank is 0.69 wide.
   A model authored in metres, millimetres or pixels is refused by the bounds
   check, not rescaled silently.
2. **Origin at the pivot.** A part is drawn about its own origin, so a reel's
   origin is its hub and a head's is its mounting face. There is no per-model
   matrix in the frame builder; `SceneDraw::model` places the part.
3. **Normals are unit length and authored per face.** The solid shader path does
   not renormalise them. `export_model.py` normalises; a hand-written exporter
   must too.
4. **One mesh per slot, solid material.** No UVs, no textures, no skinning, no
   scene graph, no animation. Motion is the scene's: the reels rotate, the ribbon
   flutters, the knobs turn - all in the frame builder, from live UI state.
5. **No audio, no allocation on the render thread.** Decoding happens on the
   message thread when the editor builds its scene; the resulting `SceneMesh`
   joins the shared mesh array and is uploaded once, exactly like the procedural
   ones.
6. **Optional.** A missing, truncated, wrong-version or malformed file leaves the
   procedural builder's geometry in place. The panel is never left with a hole.

## The pipeline

```
Forma / Sculta (parametric) ──eval --strict──▶ part.obj (+ preview.png / .svg)
  or Blender / DCC          ──export OBJ────▶ part.obj
        │
        │  python Assets/models/export_model.py part.obj Assets/models/model_reel_flange.j37mesh
        ▼
Assets/models/model_reel_flange.j37mesh  (J37M, little-endian)
        │
        │  CMake: juce_add_binary_data(PluginResources ... Assets/models/model_reel_flange.j37mesh)
        ▼
BinaryData::model_reel_flange    BinaryData::model_reel_flangeSize
        │
        │  decodeSceneModel() on the message thread, once, at scene build
        ▼
j37::render::SceneMesh  ──▶  sharedSceneMeshes()  ──▶  every backend
```

The exporter is authoring-only, like `Assets/generate_asset_pack.py`: Python 3
and its standard library, no Pillow, no CMake, no runtime dependency.

### Parametric authoring with Forma (Sculta)

Models can be authored directly as code-defined Forma-Pipe scripts (`npx -y forma-3d`
or the `forma` MCP server) instead of hand-modeling in a GUI DCC:

- **Strict watertightness:** run `eval --strict` so every exported mesh is
  verified (`WT=ok`, `NM=0`, `B=0`) before `export_model.py` converts it.
- **Coordinate conversion:** Forma is Z-up by default; rotate (`rot(-90, 0, 0)`)
  or author directly in MiBoX's +Y-up, +Z-toward-eye scene units (not `mm`,
  unless scaled to scene units before OBJ export).
- **Visual review before embedding:** render a 4-view studio preview (`--render`)
  and dimensioned blueprint (`--draw`) to inspect silhouette, spokes, and pivot
  alignment before adding the `.j37mesh` to `CMakeLists.txt`.

### Adding a model

1. Author the part about its origin, in scene units, with normals (if using
   Forma, verify `eval --strict` passes with `WT=ok`, `NM=0`, `B=0` and
   inspect the 4-view `.png` preview).
2. Export it to `.obj` and run `export_model.py`; the printed triangle count
   must be inside the slot's budget in `SceneModelSlots.h`.
3. Drop the `.j37mesh` file in `Assets/models/` under its slot's symbol.
4. Add the file to the `juce_add_binary_data` list in `CMakeLists.txt`.
5. Add one decode site: `decodeSceneModel(BinaryData::<symbol>, BinaryData::<symbol>Size, mesh)`
   and use the result **in place of** the builder named by the fallback - not
   beside it, so a valid model is one mesh and not two overlapping parts.
6. Add the file to `Assets/models/manifest.json` with provenance and licence.
7. Run the checks below, and add the draw site to this plan.

## Memory and cost

| Quantity | Value |
| --- | ---: |
| Vertex | 24 bytes (position xyz, normal xyz) |
| Index | 4 bytes |
| Six slots at budget | 6 500 triangles, about 156 KB |
| Largest legal model | 2.50 MiB (65 536 vertices, 87 381 triangles) |
| Decoded per slot, at the budget | 12-50 KB |

The ceiling exists so that a corrupt header cannot ask for 4 GiB, and so that a
mistake is a refusal rather than a memory report from a user.

## Verification

```sh
bash tests/scene_models/run.sh                          # format, refusals, budget, slot table
J37_SANITIZE=address,undefined bash tests/scene_models/run.sh
bash tests/scene_frame/run.sh                           # the frame the model becomes part of
bash tests/render_smoke/run.sh all                      # runtime draw check for D3D11/D3D12/Vulkan/bgfx/Sokol/(Metal on macOS) where SDKs/tools exist
bash tests/editor/check_editor_juce.sh                  # the header compiles in the plugin
```

The harness compiles the shipping headers with no JUCE, no GPU and no host, and
it checks both halves of the format against each other: what
`encodeSceneModel()` writes is what `decodeSceneModel()` reads, and what either
refuses, the other refuses too.

## Non-goals

- **Textures and materials beyond the scene's existing palette.** `SceneMaterial`
  has seven values and the shaders light them by hand; a PBR material is a
  different renderer, not a different model.
- **Animation in the file.** The transport is animated from live state. A baked
  animation would be a second clock beside the one the audio drives.
- **glTF, OBJ, FBX or any other format at runtime.** Model files ship as the
  project's own six-float vertex format; conversion happens at authoring time.
- **Per-user models.** There is no file picker and no model directory in user
  preferences: the parts of the deck are the product's, not the session's.
- **Replacing the ribbon or the tape pack's motion.** Those two are procedural on
  purpose - their vertices carry the payload the shader uses to wind the pack and
  flutter the tape. A model can replace the pack's *shape*, not its animation.

## Phases

### P0 - The ground (this pass, done)

Format, reader, writer, limits, slot table, exporter, harness, directory and this
plan. No part of the scene changes.

**Done when:** `tests/scene_models/run.sh` passes, ordinary and under ASan/UBSan;
the exporter's output decodes through the shipping reader with the triangle count
and bounds it printed; `graphify update .` is clean.

### P1 - The first part on screen (done)

`model_reel_flange` (`Assets/models/model_reel_flange.j37mesh`, 776 tris / 1 200 budget):
authored via Forma (`Assets/models/generate_models.py`), exported through
`export_model.py`, embedded in `PluginResources`, decoded in `TapeScene::sharedSceneMeshes()`
(and uploaded on OpenGL init), and drawn at `reelMeshIndex = 0` in `TapeSceneFrame.cpp`.
Absent or malformed bytes fall back to `TapeScene::buildReel()`.

### P2 - Head and guide roller (done)

`model_head_block` (`Assets/models/model_head_block.j37mesh`, 252 tris / 800 budget)
and `model_guide_roller` (`Assets/models/model_guide_roller.j37mesh`, 600 tris / 600 budget):
`TapeScene::buildHead()` now obeys the pivot-at-origin contract, `SceneLayout.h`
defines the guide roller constants (`guideRollerCentreX/Y/Z`, `guideRollerRadius`,
`guideRollerHalfZ`), `SceneModelSlots.h` points `model_guide_roller` at the new
procedural fallback `TapeScene::buildGuideRoller()`, and `TapeSceneFrame.cpp`
draws both (`headMeshIndex = 3`, `guideRollerMeshIndex = 8`).

### P3 - The remaining parts, and a second look at the budget (done)

`model_chassis_panel` (`Assets/models/model_chassis_panel.j37mesh`, 228 tris / 2 000 budget)
and `model_control_bank` (`Assets/models/model_control_bank.j37mesh`, 500 tris / 1 500 budget):
wired into `bankBodyMeshIndex = 4` (`bankModel` transform aligned with `bankFaceZ`)
and `bankKnobMeshIndex = 5` while keeping `bankKnobRadius`, `controlPlacements`,
and `controlIndexAt()` hit-testing intact. Five static `.j37mesh` slots + procedural
`buildTapePack()` total 2 356 exported triangles (plus ~192 procedural pack triangles),
well inside the 6 500-triangle ceiling.

## Ownership and licensing

Every model is original project work released CC0-1.0, recorded in
`Assets/models/manifest.json` with author, tool and date, exactly as
`Assets/manifest.json` records the panel art. Third-party models - including
"free" ones from asset stores - are not added without a compatible licence and a
recorded provenance line; a model's shape and its topology are both
copyrightable.
