# Oversampler latency in a real host

The plugin reports the oversampling filters' delay to the host, and the host
removes it. This page records the measurement that checks both halves of that
claim: what each build reports, and what is left after the host compensates.

Host: REAPER 7.86 (x64), VST3, offline render, 44.1 kHz and 48 kHz.
Builds: the default HIIR chain and `-DJ37_OVERSAMPLER=JUCE` (the fallback).
Harness: `tests/host-latency/`.

## Method

1. A 0.6 s white-noise item (0.1 s of silence first) is rendered through the
   plugin with `Mix` at 100 % and `Oversampling` set to Off, 2x, 4x, 8x.
2. The render is cross-correlated against the source noise. The lag of the
   correlation peak, interpolated to sub-sample precision, is the delay that
   survived the host's compensation.
3. Off is the baseline: the tape engine's own colouring is the same in every
   factor, so the difference from Off is the oversampler's contribution.

A single-sample impulse is not usable here. It comes back bit-identical through
the plugin, so the tape engine ignores it; the noise burst is what makes the
engine engage.

## Reported latency

The plugin publishes `roundToInt` of the chain's own latency
(`Source/PluginProcessor.cpp`, `setOversamplingFactor`). The chain latency is
printed by `j37_process_block_profile`; the rounded value is what
`getLatencySamples()` hands the host.

| Factor | JUCE chain | JUCE reported | HIIR chain | HIIR reported |
| --- | --- | --- | --- | --- |
| 2x | 4 | 4 | 2.637 | 3 |
| 4x | 6 | 6 | 3.941 | 4 |
| 8x | 6 | 6 | 4.722 | 5 |

The two builds differ by one sample at 2x and 8x, and by two at 4x. The
difference is expected: JUCE is asked for integer latency, HIIR's design delay
is fractional and is rounded up to the next whole sample.

## Measured residual after host compensation

Delay left after REAPER's compensation, in samples. Zero means the host removed
exactly the delay the plugin added.

| Factor | JUCE 44.1 | JUCE 48 | HIIR 44.1 | HIIR 48 |
| --- | --- | --- | --- | --- |
| Off | +0.028 | +0.058 | +0.028 | +0.058 |
| 2x | +0.058 | +0.055 | +0.065 | +0.063 |
| 4x | +0.060 | +0.055 | +0.048 | +0.045 |
| 8x | +0.037 | +0.035 | +0.048 | +0.045 |

Every factor of both builds stays within 0.04 sample of its own Off baseline,
at both rates. Without compensation the numbers would read 4/6/6 for JUCE and
3/4/5 for HIIR; they do not.

So the host compensates the HIIR chain correctly, and the one-sample difference
at 8x never reaches the audio: each build is pulled back by its own reported
number, and both land on the session grid.

## Limits

- One host, one platform. REAPER's compensation is not proof for every DAW.
- The reported column is the plugin's own figure, rounded as the code rounds
  it; the residual column is measured. REAPER does not expose a per-FX PDC
  value through its scripting API, so the two are joined by the residual test
  rather than by reading the host's number directly.
- Nothing was listened to. The numbers come from rendered files.
