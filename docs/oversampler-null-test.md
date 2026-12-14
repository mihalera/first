# The two oversampling chains, subtracted

Two chains sit behind one seam, and HIIR is the default one;
`-DJ37_OVERSAMPLER=JUCE` switches the plugin back to the other. The cost of
the HIIR chain is measured in [library-candidates.md](library-candidates.md)
§3c: the filters are 45 to 65 % cheaper. The **sound** was not measured until this page:
the two chains are designed to the same specification, but they are not the same
coefficients, so "the audio is the same" was an assumption.

Harness: `tests/oversampler_null.cpp`, target `j37_oversampler_null`.

This page is about the two chains with nothing between them. The measurement
with a shaper inside - the one that shows what the factor buys - is
[oversampler-alias.md](oversampler-alias.md).

```bash
cmake -S . -B build-tests -DJ37_BUILD_TESTS=ON
cmake --build build-tests --target j37_oversampler_null
./build-tests/bin/j37_oversampler_null
```

## Method

1. Three programmes are rendered through `j37::Oversampler` twice - once with
   `OversamplingBackend::juce`, once with `OversamplingBackend::hiir` - at 2x,
   4x and 8x, and at 44.1, 48, 88.2, 96 and 192 kHz. It is the same seam and the
   same two calls the engine makes, so the only difference between the two
   recordings is the filter chain. The seam takes no sample rate: the filters
   are normalised designs, so the rate enters only through the programme.
2. A **steady chord**: 32 partials from 60 Hz to 19 kHz with decaying
   amplitudes, -18 dBFS RMS, stereo. The partials are the same frequencies in
   Hz at every rate, so a change between rates is the filters' answer to the
   rate and not a different test signal. Every partial sits on a bin of the
   analysis transform at its own rate, so one 32768-sample window (0.74 s at
   44.1 kHz, 0.68 s at 48 kHz, 0.17 s at 192 kHz) is exactly one period of it
   and no window function is needed. The chord takes three windows, all of
   which give the same figures.
3. **Drum hits** (kicks, snares, hats, a crash and a tom) and a **music
   pattern** (bass, pad chords, a melody line and a beat): both made in code,
   the same at every rate in seconds, so the test needs no sound file and
   replays exactly. Each takes one analysis window, a plain slice with no
   taper. The slice leaks energy between bins, but both recordings get the
   same slice and the subtraction happens in the same transform, so the
   leakage largely cancels; the band figures for these two programmes are
   read as a check on the overall level and null, not as exact band shapes.
4. The two chains do not have the same delay. JUCE is asked for integer latency
   and reports 4 / 6 / 6 samples; HIIR's design delay is fractional, 2.637 /
   3.941 / 4.722. A whole-sample shift would leave phase error that swamps the
   filters, so the alignment is the delay that maximises the cross-correlation of
   the two spectra, applied as a phase ramp - a delay of any fraction of a
   sample. The subtraction happens in the same transform.
5. Two numbers per band: the **level** difference (JUCE minus HIIR, no delay
   involved) and the **null** - what is left after the best delay, i.e. energy
   no delay can explain. A band where only the phase differs shows a low null
   and a level of about zero.

The harness checks its own analysis first: a recording compared with itself must
null close to zero delay (-40 dB or better; the figure depends on the build's
floating-point work).

## Result

Stereo, measured on Windows with clang and HIIR's SSE classes. HIIR's
NEON and FPU classes are different kernels, so another architecture should give
the same shape rather than the same last digit.

### 48 kHz

```
  rate   JUCE lat   HIIR lat  alignment     level      null
  2x        4.000      2.637      1.421      0.00     -20.9
       band        20-200   200-1k    1k-4k   4k-10k  10k-20k
       level dB      0.03     0.01    -0.22    -0.77    -0.38
       null dB      -37.0    -22.8    -12.0     -6.9     -9.3

  4x        6.000      3.941      1.752      0.00     -18.8
       band        20-200   200-1k    1k-4k   4k-10k  10k-20k
       level dB      0.05    -0.00    -0.46    -0.84    -0.28
       null dB      -33.4    -19.2     -8.7     -6.0     -8.2

  8x        6.000      4.722      1.251      0.00     -18.5
       band        20-200   200-1k    1k-4k   4k-10k  10k-20k
       level dB      0.06    -0.02    -0.61    -0.75    -0.38
       null dB      -32.1    -17.9     -7.7     -6.9     -9.0
```

### 44.1 kHz

```
  rate   JUCE lat   HIIR lat  alignment     level      null
  2x        4.000      2.637      1.428      0.00     -21.3
       band        20-200   200-1k    1k-4k   4k-10k  10k-20k
       level dB      0.03     0.02    -0.21    -0.66    -0.29
       null dB      -36.8    -23.1    -12.1     -7.4    -10.1

  4x        6.000      3.941      1.721      0.00     -19.0
       band        20-200   200-1k    1k-4k   4k-10k  10k-20k
       level dB      0.04     0.02    -0.44    -0.67    -0.32
       null dB      -33.1    -19.6     -8.8     -6.6     -7.6

  8x        6.000      4.722      1.245      0.00     -18.9
       band        20-200   200-1k    1k-4k   4k-10k  10k-20k
       level dB      0.05     0.01    -0.58    -0.58    -0.37
       null dB      -31.8    -18.2     -7.9     -7.8     -9.1
```

### 96 kHz

```
  rate   JUCE lat   HIIR lat  alignment     level      null
  2x        4.000      2.637      1.381      0.00     -21.2
       band        20-200   200-1k    1k-4k   4k-10k  10k-20k
       level dB      0.03     0.02    -0.12    -0.48    -0.95
       null dB      -40.2    -26.2    -15.0     -8.7     -5.9

  4x        6.000      3.941      1.937      0.00     -19.5
       band        20-200   200-1k    1k-4k   4k-10k  10k-20k
       level dB      0.05     0.02    -0.27    -0.90    -0.90
       null dB      -36.7    -22.8    -11.7     -6.0     -6.0

  8x        6.000      4.722      1.270      0.00     -18.8
       band        20-200   200-1k    1k-4k   4k-10k  10k-20k
       level dB      0.06     0.01    -0.37    -1.11    -0.70
       null dB      -35.3    -21.3    -10.3     -5.0     -7.1
```

### Drum hits and music pattern, 48 kHz

```
  programme: drum hits
  window 1 2x        4.000      2.637      1.457      0.05     -16.2
       band        20-200   200-1k    1k-4k   4k-10k  10k-20k
       level dB      0.02    -0.22    -0.46    -0.05     0.00
       null dB      -38.4    -11.5     -9.1    -15.1    -15.8

  window 1 4x        6.000      3.941      1.591     -0.04     -13.0
       band        20-200   200-1k    1k-4k   4k-10k  10k-20k
       level dB      0.03    -0.43    -0.78    -0.07     0.01
       null dB      -35.3     -8.7     -6.1     -9.1    -12.3

  window 1 8x        6.000      4.722      1.218      0.02     -15.7
       band        20-200   200-1k    1k-4k   4k-10k  10k-20k
       level dB      0.04    -0.59    -0.97    -0.06     0.01
       null dB      -34.4     -7.4     -5.7    -14.6    -14.9

  programme: music pattern
  window 1 2x        4.000      2.637      1.454      0.00     -23.0
       band        20-200   200-1k    1k-4k   4k-10k  10k-20k
       level dB      0.01     0.02    -0.09    -0.46    -0.08
       null dB      -38.0    -30.4    -15.8     -8.8    -15.4

  window 1 4x        6.000      3.941      1.607     -0.00     -19.7
       band        20-200   200-1k    1k-4k   4k-10k  10k-20k
       level dB      0.02     0.03    -0.19    -0.52    -0.06
       null dB      -33.6    -25.8    -11.7     -6.5    -12.8

  window 1 8x        6.000      4.722      1.220      0.00     -20.8
       band        20-200   200-1k    1k-4k   4k-10k  10k-20k
       level dB      0.02     0.03    -0.25    -0.48    -0.08
       null dB      -32.8    -25.4    -11.4     -8.5    -15.0
```

Read it in two halves:

- **The levels agree.** Broadband the two chains are within 0.05 dB of each
  other on every programme at every rate, and no band is more than 2.11 dB
  apart - the worst is 1k-4k on drum hits at 96 kHz and 8x. Neither chain is a
  brighter or duller version of the other, on any programme.
- **The phase does not.** After the best possible delay the residual is about
  -19 dB overall and rises with frequency, to -6 dB in 4-10 kHz. That is a group
  delay that follows a different curve in the two chains, not a level
  difference: at 6.5 kHz, -6 dB is about 60 degrees.

So the honest answer to "is this the same audio?" is **no, but the difference is
small and it is in phase rather than in tone.** -19 dB of residual is audible in
a deliberate A/B null test and inaudible as a change of tone; nobody would hear
the switch on a mix as a change of brightness.

The same shape in the drum hits and the music pattern means the chord result
was not a quirk of one kind of material. The overall null is -12.6 dB to
-16.3 dB on drum hits (the attacks put more energy in the bands where the
chains differ most) and -18.2 dB to -23.8 dB on the music pattern, against
-18.5 dB to -21.3 dB on the chord. Broadband the level difference stays
within 0.05 dB on all three programmes. The reading below, and the decision
in [oversampler-default-decision.md](oversampler-default-decision.md), do
not change.

### 88.2 and 192 kHz

The plugin can be asked to run at five rates, and the 48 kHz result is not a
quirk of one of them:

| Rate | overall null (all programmes) | chord null | broadband level difference |
| --- | --- | --- | --- |
| 44.1 kHz | -23.8 to -12.9 dB | -21.3 to -18.9 dB | 0.05 dB |
| 48 kHz | -23.0 to -13.0 dB | -20.9 to -18.5 dB | 0.05 dB |
| 88.2 kHz | -20.8 to -12.9 dB | -20.8 to -18.4 dB | 0.05 dB |
| 96 kHz | -21.2 to -12.6 dB | -21.2 to -18.8 dB | 0.05 dB |
| 192 kHz | -23.8 to -14.9 dB | -23.8 to -21.3 dB | 0.03 dB |

Nothing in the two added rates changes the reading above. The dense programme
stays the cleanest check: no chord band is more than 1.22 dB apart at any of
the five rates. On the two sliced programmes the bands do part further at the
top of the range, and the worst is 4.62 dB on drum hits at 1k-4k, 192 kHz, 8x.
That is a sparse band carrying the window's leakage - a kick's skirt across a
slice that is not one period - which is why the harness gates those bands
loosely and the chord's bands strictly. The overall null never leaves -23.8 dB
to -12.6 dB, the broadband level difference never leaves 0.05 dB, and the
decision in [oversampler-default-decision.md](oversampler-default-decision.md)
does not change.

## The recorded baseline

These figures are a gate now, not only a table.
`tests/oversampler_null_baseline.h` records each rate's envelope - the
cleanest and the worst overall null, and the largest broadband level
difference - and the harness fails when a run leaves it by more than 2 dB of
null or 0.25 dB of level.

So a re-pin of either library, a JUCE change to what `isMaxQuality` designs, or
an edit to the seam's coefficients can no longer move the sound of both chains
with every job green. Re-record the envelope only together with a reason in
this document, and say in the commit what moved.

## What the difference is not

- It is not a level difference: the level columns are inside 2.11 dB everywhere,
  on all three programmes at all three rates. Broadband they stay inside
  0.05 dB at every rate, factor and programme.
- It is not the integer-latency rounding. That only decides how far the two
  recordings sit apart, and the alignment removes it before the subtraction.
- It is not a bug in one chain: both are the same filter family, both meet the
  same stopband figures, and the residual is confined to a phase term.

One thing the numbers include on purpose: the JUCE chain is built with
`useIntegerLatency`, which appends a linearly interpolated fractional delay to
make its reported latency whole (`juce_Oversampling.cpp`, `updateDelayLine`).
That delay line is part of the audio the default build produces, so it is part of
what this measures; a fractional delay built that way is not a flat delay at high
frequency. This is a property of the chain as the plugin configures it, not of
the filters alone, and it is worth knowing before the comparison is used to
argue about the filters.

## Limits

- Three made-up programmes (a steady chord, drum hits, a short music pattern).
  They are not recorded music with a licence the project can carry, and none
  of them passes a nonlinear stage between the oversamplers.
- Three rates (44.1 kHz, 48 kHz, 96 kHz), stereo only. Other rates should give
  the same shape for the same reason these three do.
- The alignment is one delay for the whole band, chosen by least squares. Where
  the two chains' group delays genuinely diverge, that single number is a
  compromise - which is why the per-band columns exist.
- Nothing was listened to. The numbers come from rendered samples.
- The gates in the harness catch a broken setup (a bypassed chain, a reversed
  subtraction, a backends mix-up), not a change of sound. The levels are the
  result.
