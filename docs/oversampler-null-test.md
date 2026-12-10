# The two oversampling chains, subtracted

`-DJ37_OVERSAMPLER=HIIR` switches the plugin's filter chain. The cost of that
switch is measured in [library-candidates.md](library-candidates.md) §3c: the
filters are 45 to 65 % cheaper. The **sound** was not measured until this page:
the two chains are designed to the same specification, but they are not the same
coefficients, so "the audio is the same" was an assumption.

Harness: `tests/oversampler_null.cpp`, target `j37_oversampler_null`.

```bash
cmake -S . -B build-tests -DJ37_BUILD_TESTS=ON
cmake --build build-tests --target j37_oversampler_null
./build-tests/bin/j37_oversampler_null
```

## Method

1. One programme is rendered through `j37::Oversampler` twice - once with
   `OversamplingBackend::juce`, once with `OversamplingBackend::hiir` - at 2x,
   4x and 8x. It is the same seam and the same two calls the engine makes, so the
   only difference between the two recordings is the filter chain.
2. The programme is 32 partials from 60 Hz to 19 kHz with decaying amplitudes,
   -18 dBFS RMS, stereo. Every partial sits on a bin of the analysis transform,
   so one 32768-sample window (0.68 s at 48 kHz) is exactly one period of it and
   no window function is needed.
3. The two chains do not have the same delay. JUCE is asked for integer latency
   and reports 4 / 6 / 6 samples; HIIR's design delay is fractional, 2.637 /
   3.941 / 4.722. A whole-sample shift would leave phase error that swamps the
   filters, so the alignment is the delay that maximises the cross-correlation of
   the two spectra, applied as a phase ramp - a delay of any fraction of a
   sample. The subtraction happens in the same transform.
4. Two numbers per band: the **level** difference (JUCE minus HIIR, no delay
   involved) and the **null** - what is left after the best delay, i.e. energy
   no delay can explain. A band where only the phase differs shows a low null
   and a level of about zero.

The harness checks its own analysis first: a recording compared with itself must
null below -80 dB at zero delay.

## Result

48 kHz, stereo, measured on Windows with clang and HIIR's SSE classes. HIIR's
NEON and FPU classes are different kernels, so another architecture should give
the same shape rather than the same last digit.

```
  rate   JUCE lat   HIIR lat  alignment     level      null
  2x        4.000      2.637      1.421      0.00     -20.9
       band        20-200   200-1k    1k-4k   4k-10k  10k-20k
       level dB      0.03     0.01    -0.22    -0.77    -0.38
       null dB      -37.0    -22.8    -12.0     -6.9     -9.3

  4x        6.000      3.941      1.752      0.00     -18.8
       level dB      0.05    -0.00    -0.46    -0.84    -0.28
       null dB      -33.4    -19.2     -8.7     -6.0     -8.2

  8x        6.000      4.722      1.251      0.00     -18.5
       level dB      0.06    -0.02    -0.61    -0.75    -0.38
       null dB      -32.1    -17.9     -7.7     -6.9     -9.0
```

Read it in two halves:

- **The levels agree.** Broadband the two chains are within 0.00 dB of each
  other, and no band is more than 0.9 dB apart. Neither chain is a brighter or
  duller version of the other.
- **The phase does not.** After the best possible delay the residual is about
  -19 dB overall and rises with frequency, to -6 dB in 4-10 kHz. That is a group
  delay that follows a different curve in the two chains, not a level
  difference: at 6.5 kHz, -6 dB is about 60 degrees.

So the honest answer to "is this the same audio?" is **no, but the difference is
small and it is in phase rather than in tone.** -19 dB of residual is audible in
a deliberate A/B null test and inaudible as a change of tone; nobody would hear
the switch on a mix as a change of brightness.

## What the difference is not

- It is not a level difference: the level columns are inside 0.9 dB everywhere.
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

- One programme. A broadband chord is the right instrument for a filter
  difference; it is not every programme.
- 48 kHz only, stereo only.
- The alignment is one delay for the whole band, chosen by least squares. Where
  the two chains' group delays genuinely diverge, that single number is a
  compromise - which is why the per-band columns exist.
- Nothing was listened to. The numbers come from rendered samples.
- The gates in the harness catch a broken setup (a bypassed chain, a reversed
  subtraction, a backends mix-up), not a change of sound. The levels are the
  result.
