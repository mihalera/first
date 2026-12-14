# Host latency check

Measures the delay that survives a real host's latency compensation, for the
JUCE and HIIR oversampling builds. The numbers are in
`docs/oversampler-latency.md`.

## What is here

- `make_noise.py` - writes the 0.6 s noise item for 44.1 and 48 kHz.
- `host_test.lua` - REAPER ReaScript: one project, the plugin, one factor, one
  render. Reads `MIBOX_SRATE`, `MIBOX_FACTOR` (0 Off, 1 2x, 2 4x, 3 8x) and
  `MIBOX_OUTDIR`.
- `run_all.sh` - installs each build into the VST3 folder, runs the eight cases
  per build, and names the renders `<backend>_<rate>_<factor>.wav`.
- `xcorr.py` - cross-correlates a render against the source noise and prints the
  interpolated lag in samples.

## Running it

Needs REAPER 7 on Windows, a writable `C:\Program Files\Common Files\VST3`, and
numpy. `run_all.sh` replaces the installed `MiBoX.vst3`, so back it up first and
put it back afterwards.

```
py -3 make_noise.py
./run_all.sh
py -3 xcorr.py out/juce_48000_3.wav noise48000.npy 48000
```

`run_all.sh` expects the two build trees at `build-tests` (the default
HIIR chain) and `build-juce` (`-DJ37_OVERSAMPLER=JUCE`).

## What it does not do

It does not run in CI: it needs a DAW and a plugin install. It is a measurement
tool, not a gate.
