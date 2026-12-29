# MiBoX reel-to-reel tape studies

`tape.blend` is the editable base deck. `Variations/` contains 21 Blender scenes,
matching PNG renders, a comparison sheet and `parameters.json`. The studies
cover the twelve tape stocks, Off, and example transport, recording, wear,
mechanics, track and parallel-mix settings.

Parameter IDs and choice order follow `Source/ParameterTable.cpp` and
`Source/PluginProcessor.h`. Values are plain parameter values, not normalized
host automation values. Choice values are zero-based indices. Percentage
controls use 0–1 except `mix`, which uses 0–100. Each scene stores the same
record in its `mibox_tape_parameters` custom property.

The renders are visual interpretations. Stock color and knob positions are
illustrative. Bias, flux, speed instability, track geometry and oversampling
describe audio processing and do not directly determine the appearance of
physical tape. These scenes do not simulate the DSP.

Rebuild the base with Blender in background mode using
`-b -t 8 --python-exit-code 1 -P create_tape.py`. Rebuild studies with
`-b -t 8 --python-exit-code 1 -P create_tape_variations.py`. Add
`-- --no-render` to the latter to save scenes without rendering.
These commands overwrite generated files. Run `python create_comparison.py`
to rebuild the sheet from the PNGs. It requires Pillow and Segoe UI.
