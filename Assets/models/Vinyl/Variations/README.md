# MiBoX turntable finishes

Five editable Blender scenes and matching Cycles renders share the turntable
geometry. Each finish has its own material palette, lighting, vinyl texture
strength and camera angle.

| Scene | Finish |
| --- | --- |
| 01_Studio_Graphite | Dark graphite, cool studio lighting |
| 02_Walnut_Classic | Wood-grain chassis, warm lighting, brass accents |
| 03_Silver_Reference | Bright aluminium, cool blue vinyl |
| 04_Ivory_Modern | Ivory chassis, muted green vinyl |
| 05_Obsidian_Night | Dark purple finish, violet accent lighting |

Edit the `PRESETS` dictionary in `../create_variations.py` to change colors,
roughness, metallic response, groove bump strength, camera position, lighting
and exposure. Rebuild from the parent folder's `turntable.blend` using Blender
in background mode with `-b -P create_variations.py`. Add `-- --no-render`
to save only the scenes. Existing variation files are overwritten.

`comparison.png` is a contact sheet of the rendered previews. Regenerate it
after changing the renders with `python create_comparison.py` (requires Pillow).
