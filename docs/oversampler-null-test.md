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
   4x and 8x, and at 44.1 kHz, 48 kHz and 96 kHz. It is the same seam and the
   same two calls the engine makes, so the only difference between the two
   recordings is the filter chain. The seam takes no sample rate: the filters
   are normalised designs, so the rate enters only through the programme.
2. The programme is 32 partials from 60 Hz to 19 kHz with decaying amplitudes,
   -18 dBFS RMS, stereo. The partials are the same frequencies in Hz at every
   rate, so a change between rates is the filters' answer to the rate and not
   a different test signal. Every partial sits on a bin of the analysis
   transform at its own rate, so one 32768-sample window (0.74 s at 44.1 kHz,
   0.68 s at 48 kHz, 0.34 s at 96 kHz) is exactly one period of it and no window
   function is needed.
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

Read it in two halves:

- **The levels agree.** Broadband the two chains are within 0.00 dB of each
  other at every rate, and no band is more than 1.11 dB apart - the worst is
  4-10 kHz at 96 kHz and 8x. Neither chain is a brighter or duller version of
  the other, at any of the three rates.
- **The phase does not.** After the best possible delay the residual is about
  -19 dB overall and rises with frequency, to -6 dB in 4-10 kHz. That is a group
  delay that follows a different curve in the two chains, not a level
  difference: at 6.5 kHz, -6 dB is about 60 degrees.

So the honest answer to "is this the same audio?" is **no, but the difference is
small and it is in phase rather than in tone.** -19 dB of residual is audible in
a deliberate A/B null test and inaudible as a change of tone; nobody would hear
the switch on a mix as a change of brightness.

The same shape at 44.1 kHz and 96 kHz means the 48 kHz result was not a quirk
of one rate. At 96 kHz the top band is far from Nyquist and the worst null
moves to 4-10 kHz at 8x (-5.0 dB) with the low bands cleaner than at 48 kHz;
at 44.1 kHz the numbers sit within about 1 dB of the 48 kHz ones. The overall
null stays between -18.5 dB and -21.3 dB at every rate and factor, and the
broadband level difference stays at 0.00 dB. Nothing in the new rates changes
the reading above, and nothing changes the decision in
[oversampler-default-decision.md](oversampler-default-decision.md).

## What the difference is not

- It is not a level difference: the level columns are inside 1.11 dB everywhere,
  at all three rates. Broadband they are 0.00 dB at every rate and factor.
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
- Three rates (44.1 kHz, 48 kHz, 96 kHz), stereo only. Other rates should give
  the same shape for the same reason these three do.
- The alignment is one delay for the whole band, chosen by least squares. Where
  the two chains' group delays genuinely diverge, that single number is a
  compromise - which is why the per-band columns exist.
- Nothing was listened to. The numbers come from rendered samples.
- The gates in the harness catch a broken setup (a bypassed chain, a reversed
  subtraction, a backends mix-up), not a change of sound. The levels are the
  result.
