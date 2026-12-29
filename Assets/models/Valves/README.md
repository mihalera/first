# MiBoX vacuum tube studies

The 20 editable Blender scenes in `Variations/` cover six Valve, four Pentode,
four Triode models and six Drive, Bias and Tone examples. Each scene contains a
`mibox_valve_parameters` custom property matching `parameters.json`.

Model names and controls follow `Source/DSP/SaturationCore.h` and
`Source/ParameterTable.cpp`. Envelope dimensions, electrode geometry and glow
are illustrative interpretations. Drive changes the heater brightness, Bias
shifts its position, and Tone changes its color. These are visual cues for audio
controls and do not simulate tube circuitry or imply physical heater changes.

Rebuild with Blender `-b -t 8 --python-exit-code 1 -P create_valves.py`.
Use `-- --no-render` to save scenes without rendering. This overwrites the
generated studies. Run `python create_comparison.py` to rebuild the contact
sheet. It requires Pillow and Segoe UI.
