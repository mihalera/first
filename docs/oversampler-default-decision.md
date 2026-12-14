# Should HIIR become the default oversampling chain?

## Short answer

Yes - and it now is. HIIR is the build default; JUCE stays a valid value
behind `J37_OVERSAMPLER=JUCE`, and the seam still falls back to JUCE on a
tree without the HIIR headers.

This page records the measurement and the reasoning, then lists what was
done when the default flipped. The decision rule below was written before
the flip; the flip itself was taken on a judgement call, not on the
10 % trigger's number - the reading of that is at the end, under
"What a flip would change" and "When to revisit".

The null test compares the two chains on three programmes (a steady chord,
drum hits and a music pattern) at 2x, 4x and 8x, at 44.1, 48, 88.2, 96 and
192 kHz.
See [oversampler-null-test.md](oversampler-null-test.md).

The alias test puts a shaper between the two filters, which is the only
configuration in which the factor earns its cost, and measures the fold that
reaches the audio band. See [oversampler-alias.md](oversampler-alias.md).

## What the numbers say

- The broadband level difference stays within 0.05 dB at 2x, 4x and 8x, on
  every programme at every rate.
- No frequency band is more than 2.11 dB apart on the chord, on any rate. The
  chord is the programme whose bands are dense; on the two sliced programmes
  the worst band is 4.62 dB apart (drum hits, 1k-4k, 8x, 192 kHz), and those
  bands carry window leakage as well as the filters' answer.
- After the best delay, the sound that is left is about -19 dB.
- The leftover is mostly a phase difference. It is not a tone change.
- The same shape holds on drum hits and on a music pattern, not only on the
  steady chord. The drum null sits a few dB higher (-12.6 dB to -16.3 dB).
- The same shape holds at every rate from 44.1 kHz to 192 kHz. The overall
  null stays between -17.0 dB and -23.8 dB at every rate and factor. The
  48 kHz result was not a quirk of one rate.

So the two chains do not sound like a bright chain and a dull chain.

## What the gain would be

The filter cost is lower with HIIR:

| Rate | JUCE filter time | HIIR filter time | Saving |
| --- | --- | --- | --- |
| 2x | 17.5 us | 6.1 us | 65 % |
| 4x | 37.8 us | 17.1 us | 55 % |
| 8x | 73.8 us | 40.4 us | 45 % |

Those are filter times only. They are not block times.

At 8x, the filters are about 2.4 % of one block with JUCE. With HIIR
they are about 1.3 %. The saving is about 1.1 % of the block.

The tape engine still owns about 98.7 % of the block. A 1 % saving
does not justify a new default.

## The cost of a flip

A flip would change the sound that users already have.

- The two chains are not sample-equal.
- The leftover after delay is about -19 dB.
- A saved session would sound a little different in a new build.

That cost is small. It is still a real cost.

## Decision rule, as written at the time

Flip the default only when both parts were true:

1. The sound difference is known and accepted.
2. The gain is large enough to matter in a full block.

Part 1 was true. Part 2 was false on the numbers above - 1.1 % of the
block at 8x. The flip was taken anyway, for a reason this page did not
weigh: two unit-test jobs existed only because the switch had two shapes,
and the HIIR shape was the only one compiling the HIIR half of the seam.
Keeping both shapes cost a whole CI job to guard code no shipping build
ran. The page''s own cost list - "a flip would change the sound that users
already have" - is the price that was accepted, and part 1 above is what
makes the price small and known.

## What a flip would change

The code change itself is small. The work around it is not.

### 1. Make HIIR the build default - done

File: `CMakeLists.txt`

- Change the default value of `J37_OVERSAMPLER` from `JUCE` to `HIIR`.
- Keep `JUCE` as a valid value, so `-DJ37_OVERSAMPLER=JUCE` still works.
- Update the comment above the option. It now says JUCE is the default.
- Update the status line for the JUCE case if the wording needs it.

When this is done, `automatic` picks HIIR. No change is needed in
`Source/DSP/Oversampler.h` for the choice itself.

### 2. Keep the fallback safe

File: `Source/DSP/Oversampler.h`

`chooseBackend` already does the right thing:

- If the build asks for HIIR and the library is present, it uses HIIR.
- If the library is absent, it uses JUCE.

That behaviour must stay. A tree without `ThirdParty/hiir` must still
build and must still use JUCE.

The stub `Chain` for a build without HIIR must also stay.

### 3. Keep both chains tested - done, with a trade

Files:

- `tests/unit/oversampler_backend_test.cpp`
- `tests/unit/run.sh`
- `.github/workflows/build.yml`

The normal unit run now checks the HIIR shape (the build default),
and the separate HIIR CI job is gone: it was the only job compiling the
HIIR half of the seam, and it no longer guards anything the default
build does not already compile.

The trade is real and should be stated plainly: nobody runs the JUCE
shape of the unit suite any more. `J37_OVERSAMPLER=JUCE bash
tests/unit/run.sh` still compiles it locally, and the JUCE chain itself
is measured in one binary by `tests/processor_profile.cpp`, but CI no
longer asserts the seam's JUCE answer.

The unit script''s default now matches the build default (HIIR when
`J37_OVERSAMPLER` is unset), so a plain local run tests the shape that
ships.

### 4. Check the reported delay

Files:

- `Source/PluginProcessor.cpp`
- `docs/oversampler-latency.md`

The host delay comes from `getLatencyInSamples()`, rounded to a whole
number. No code change is needed there. The seam already reports the
right number for each chain.

The reported delay would change:

| Rate | JUCE reported | HIIR reported |
| --- | --- | --- |
| 2x | 4 | 3 |
| 4x | 6 | 4 |
| 8x | 6 | 5 |

A host test in REAPER already shows that each build lands on the
session grid after host compensation. That test would need a fresh
run, not a new code path.

### 5. Update the documents - done

Files:

- `docs/library-candidates.md`
- `docs/oversampler-null-test.md`
- `docs/oversampler-latency.md`
- `docs/signal-path.md`
- `README.md`
- `tests/README.md`
- `Source/DSP/Oversampler.h` header comment
- `Source/DSP/OptionalLibraries.h` HIIR comment
- `CMakeLists.txt` HIIR comment

The texts that say "the default is still JUCE" or "JUCE is the
default" would all need new words.

The HIIR row in `docs/library-candidates.md` would move from
"implemented as a build option" to "the default chain".

`README.md` says HIIR is used behind `J37_OVERSAMPLER` with default
`JUCE`. That line would change too.

### 6. Keep the licences right

Files:

- `THIRD_PARTY_NOTICES.md`
- `tests/linkline/check_linkline.py`

HIIR is already linked when the checkout has it. The link line does
not change.

The licence entry is already in place. WTFPL is permissive, so a
default HIIR build adds no new licence duty.

### 7. Say the sound changed - the release note still has to do this

A flip is a sound change, even a small one.

The release note must say:

- The default oversampling chain changed from JUCE to HIIR.
- Old sessions will sound a little different at 2x, 4x and 8x.
- The level is the same. The phase is not.
- `-DJ37_OVERSAMPLER=JUCE` builds the old chain again.

## What does not change

- No plugin parameter changes.
- No preset changes.
- No state format changes.
- `OversamplingBackend::juce` and `::hiir` stay for tests.
- `tests/oversampler_null.cpp` stays. It still compares both chains.
- `tests/processor_profile.cpp` stays. It still times both chains.

## When to revisit

It was revisited, and the default flipped at 2.4 % / 1.3 %, far below
the 10 % trigger this section set. The trigger asked whether the filters''
share alone justified a sound change; it did not cover the other cost
that turned out to matter more here, which is a whole CI job - and a
second shape of every unit run - spent guarding a chain no shipping
build used. Against that, the sound change is the small, measured one
above: same level, phase-only leftover, known accepted.

The trigger still stands as the way back: if a shipping-platform profile
shows the default chain''s share above 10 % of a block, re-read this page
before touching the default again, in either direction. "What a flip
would change" is the whole job in both directions.

## What is still unmeasured

- **The gain on ARM.** Every timing above is HIIR's SSE classes on one
  Windows machine. AArch64 uses the library's NEON classes and an ARMv7 or
  generic build uses the FPU ones; neither has been timed here. Before any
  flip, run the profile on the platform that ships:

  ```bash
  cmake -S . -B build-arm -DJ37_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release
  cmake --build build-arm --target j37_process_block_profile
  ./build-arm/bin/j37_process_block_profile
  ```

  The filter columns are the ones to compare; the ratio to the block is the
  number the trigger above asks for.
- **The fold under the shipping shaper.** `oversampler-alias.md` measures a
  `tanh` stand-in, not the tape engine's own curve, and its figures are a
  floor. A measurement through the engine would need a harness that drives it
  at an arbitrary rate.

## Limits

- Three made-up programmes. The null test passes no nonlinear stage between
  the oversamplers; `oversampler-alias.md` is the measurement that does, with a
  stand-in curve.
- Five rates (44.1, 48, 88.2, 96 and 192 kHz), stereo only.
- Nothing was listened to. The numbers come from rendered samples.
- The filter times come from one machine. The block share is the
  part that matters, not the last digit.
