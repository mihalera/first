# Vinyl parameter studies

The twelve Blender scenes illustrate settings from `Source/ParameterTable.cpp`,
`Source/DSP/VinylTypes.h`, and `Source/DSP/VinylSetup.h`. Each scene stores its
exact plain values in the `mibox_vinyl_parameters` scene property. The same
values are listed in `parameters.json`. Choice values are zero-based indices.
Float values use the 0–1 parameter range, displayed as percentages in the sheet.
Host-normalized automation values may differ because the controls use a skew.

The images are visual interpretations of audio settings. Electrical hum,
cartridge voicing, drive stability, and cutting generation are primarily audible
properties and do not necessarily change the device's appearance. Surface
marks, color, and warp are illustrative cues. The renders do not simulate DSP.

Rebuild scenes and renders from the parent folder with Blender
`-b -t 8 --python-exit-code 1 -P create_parameter_variations.py`.
This overwrites the generated studies. Add `-- --no-render` to skip rendering.
Then run `python create_parameter_comparison.py` from the parent folder to
update the comparison sheet. Pillow and the Segoe UI font are required.
