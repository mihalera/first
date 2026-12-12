# What the oversampling factor buys: the shaper's fold, measured

`docs/oversampler-null-test.md` compares the two filter chains with nothing
between them. That answers "do the chains agree" and leaves the question the
factor is sold on open: **how much of the shaper's fold does 2x, 4x and 8x
remove, and does the chain matter once the shaper is in the loop?**

Harness: `tests/oversampler_alias.cpp`, target `j37_oversampler_alias`.

```bash
cmake -S . -B build-tests -DJ37_BUILD_TESTS=ON
cmake --build build-tests --target j37_oversampler_alias
./build-tests/bin/j37_oversampler_alias
```

## Method

1. Two tones at 0.4 each (peaks sum to 0.8) go into `j37::Oversampler` at 2x,
   4x and 8x, through both backends.
2. A memoryless `tanh (8 * x)` sits between the up and the down filter. That is
   a stand-in for the tape engine's magnetic shaper: same class of curve,
   bounded and odd, but with none of the engine's controls or memory. The drive
   is hard on purpose - a gentle curve leaves nothing above the engine's
   Nyquist to fold.
3. The reference is computed, not recorded. The two tones are periodic with
   exactly one analysis window (32768 samples), so the shaper's output with
   unlimited headroom has exact Fourier coefficients: sample the shaper 8 times
   per session sample, transform that longer window, and take session bin k from
   reference bin k, divided by 8 (the transform is unnormalised).
4. **Alias energy** is then a subtraction of magnitudes: for every bin from
   20 Hz to 20 kHz, `max (0, |recorded|^2 - |reference|^2)`, summed and given in
   dB against the reference's own energy in the band. Energy the ideal output
   does not have is the fold.
5. **The control** is the same shaper run at the session rate with no
   oversampling at all. It is what the analysis has to be able to see.

## Result

48 kHz, mono. The two columns are two machines, not two configurations: Windows
built with clang and HIIR's SSE classes, Linux in CI with g++.

```
                             Linux   Windows
  control, shaper at the session rate   -47.0    -47.0
  factor  chain  latency
  2x      JUCE     4.000          -78.6    -82.2
  2x      HIIR     2.637          -76.7    -71.6
  4x      JUCE     6.000          -76.3    -77.6
  4x      HIIR     3.941          -74.2    -75.8
  8x      JUCE     6.000         -102.8    -87.0
  8x      HIIR     4.722          -78.0    -81.2
```

Read it in three parts:

- **The factor does what it is for.** The shaper at the session rate leaves
  -47.0 dB. One 2x stage takes that to -78.6 dB with JUCE on Linux and -82.2 dB
  on Windows, so 31 to 35 dB of the fold is gone.
- **The margin shrinks after the first stage.** From 2x to 8x the figure moves by
  a few decibels at most on the HIIR chain, and JUCE reaches -102.8 dB on Linux
  but -87.0 dB on Windows. Every factor is far below the direct path; the first
  stage buys most of the improvement and the rest is close to the analysis floor.
- **The chain matters less than the factor.** With the shaper inside, JUCE and
  HIIR differ by about 2 to 10 dB on a quantity both keep below -70 dB. The
  null test's -19 dB residual between the two chains is a much larger
  difference, and it is in the phase, not here.

The 8x numbers are the least stable. At that factor the HIIR chain's residue on
Linux (-78.0 dB) sits within 1.3 dB of its own 2x figure, while the same build
reads 9.6 dB below it on Windows. That gap is where the reference's own floor
lies: the reference is the same shaper sampled only 8 times per session sample,
so it folds a little too, and at 8x a chain can be cleaner than the yardstick
used to judge it. The harness therefore asserts the direction (8x is not worse
than 2x) and that the factor built a longer chain (its latency grows), instead of
a fixed margin.

## Limits

- **Every figure is a floor.** Where a fold lands on a frequency that already
  carries a legitimate intermodulation product, the subtraction cannot tell the
  two apart and the alias is not counted. A dense two-tone grid makes that
  happen often. The rows of the table are comparable because they are measured
  the same way; the numbers are not a total alias budget.
- **One shaper, one drive.** `tanh (8 * x)` is not the shipping curve. The
  shipping shaper has its own voicing and six controls around it, and the
  engine's stages after it filter some of what the resampler leaves.
- **One rate, on purpose.** Both tones are on analysis bins, so the whole test
  is defined relative to the converter, and the filters are normalised designs
  that never see the rate. A second rate repeats the row to the last digit; 96
  kHz was run and read -82.5 / -71.5 / -77.6 / -75.8 / -87.0 / -81.3. The
  measured band edge is what the rate changes, and 48 kHz is the strict case:
  20 kHz is 83 % of its Nyquist against 42 % of 96 kHz's.
- **The floors move between builds.** The same source reads different figures on
  Windows and on Linux, by up to 24 dB at 8x, because the reference is computed
  in float and the two builds land in different places. Treat a difference of a
  few decibels between two platforms as noise; treat a factor that reads like
  another factor as a defect.
- **Nothing was listened to.** The numbers come from rendered samples.
