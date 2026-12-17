# MiBoX 3D models

The deck's transport is geometry, not artwork: the reel, the tape pack, the
ribbon and the head are built from constants today, and a model file can replace
any of them when a part needs a shape arithmetic cannot reach. The scene is
complete without this directory - a missing, truncated or malformed model leaves
the procedural part in place, exactly as a missing PNG leaves the vector panel.

- The byte layout, the limits and every refusal: [`Source/GUI/SceneModelFormat.h`](../../Source/GUI/SceneModelFormat.h).
- The slots, their budgets and their fallbacks: [`Source/GUI/SceneModelSlots.h`](../../Source/GUI/SceneModelSlots.h).
- Provenance and licence: [`manifest.json`](manifest.json).

## Files

| Name | What |
| --- | --- |
| `model_reel_flange.j37mesh` | Reel flange, hub and spokes (authored, 776 / 1 200 tris) |
| `model_tape_pack.j37mesh` | The wound roll between the flanges (stays procedural so vertices carry wind payload) |
| `model_head_block.j37mesh` | Reproduce head, shield can, mounting plate (authored, 252 / 800 tris) |
| `model_guide_roller.j37mesh` | Guide roller and capstan beside the head (authored, 600 / 600 tris; fallback `TapeScene::buildGuideRoller()`) |
| `model_chassis_panel.j37mesh` | Deck face plate and rails (authored, 228 / 2 000 tris) |
| `model_control_bank.j37mesh` | Knob bodies and keycaps (authored, 500 / 1 500 tris) |

A file's name is its slot's `symbol`. A model under any other name is not read,
and a slot with no file is drawn by its fallback.

## The format in one paragraph

44-byte header (`"J37M"`, version 1, a `SceneMaterial` value, vertex and index
counts, bounds, one reserved word), then 24 bytes per vertex - position xyz and
normal xyz - and 4 bytes per index. Little-endian throughout. Positions are in the
scene's own units (+x right, +y up, +z toward the eye, the supply reel's radius
is 0.22) with the origin at the part's pivot. Normals are unit length and are not
renormalised by the shader, so the exporter normalises them.

## Exporting

```sh
python Assets/models/export_model.py part.obj Assets/models/model_reel_flange.j37mesh
```

The exporter takes positions, normals and faces from an OBJ, triangulates fans,
normalises normals, and enforces the format's limits - 65 536 vertices,
262 143 indices in whole triangles, indices inside the list, no degenerate
triangle, bounds inside 64 scene units. It prints the triangle count, the file
size and the part's span, which is the fastest way to catch a unit mix-up.

A DCC export is enough: no UVs, no materials, no animation. Author the part about
its origin and in scene units.

## Shipping a model

1. Export it and check the printed triangle count against the slot's budget in
   `SceneModelSlots.h`.
2. Add the file to the `juce_add_binary_data` list in `CMakeLists.txt`.
3. Decode it once on the message thread at scene build, and use the result **in
   place of** the procedural builder - never beside it.
4. Record provenance, licence (CC0-1.0 for original project work), author and
   tool in `manifest.json`.
5. Run `bash tests/scene_models/run.sh` and `bash tests/scene_frame/run.sh`.

Nothing here is read by the audio callback, and nothing here is decoded on the
render thread.
