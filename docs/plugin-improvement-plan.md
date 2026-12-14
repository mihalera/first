# Plugin improvement plan

> **Code analysis - plan how to improve the code, plus new ideas.**
>
> This plan is not a wish list. Every item below comes from a finding in
> [plugin-analysis.md](plugin-analysis.md), says what it costs, what it pays for,
> and how you will know it worked. If an item has no evidence behind it, it is in
> [New ideas](#new-ideas) instead, where it belongs.

## How to read this

- **Priority 1** is what a *distributed binary* owes, and what makes every future
  change cheaper. It is not about the sound.
- **Priority 2** is the parts of the plugin nobody can currently see: the long
  function, the renderers, the block boundaries, the sound itself.
- **Priority 3** is product and prose.
- **[New ideas](#new-ideas)** are features that follow from what the engine
  already is, each with the reason it fits.
- **[What the last plan delivered](#what-the-last-plan-delivered)** closes the
  loop on the previous version of this document, so nothing is quietly dropped.

Each item carries: **what**, **why**, **cost**, **payoff**, **evidence**, and -
where it applies - **how to verify**.

## Priority 1 - what a distributed binary owes

### 1. Decide the licence question, then make the link line match the code

The analysis found that the plugin links **30 third-party libraries** and its own
code includes **13** of them, and that one of the thirteen is
**`chowdsp_dsp_utils`, which is GPLv3**. Two LGPL-2.1 libraries (`SoundTouch`,
`libsndfile`) are linked statically, and `rack_dsp` (VCVRack/Rack,
GPL-3.0-or-later with a free-of-charge plugin exception) is linked while being
included by nothing.

*What to do, in this order:*

1. **Decide the intended licence of a shipped binary.** The honest options are:
   ship under GPLv3/AGPL and stop worrying about `chowdsp_dsp_utils`, or buy the
   commercial licence for the modules used, or stop using `chowdsp_dsp_utils`
   and take only the BSD modules (`chowdsp_math`, `chowdsp_simd`) plus the
   handful of helpers that would have to be replaced. Option three is a real
   amount of work; option one costs nothing but the terms of the product.
2. **Delete the fifteen link-line entries nothing includes** - `dr_libs`,
   `dywapitchtrack`, `fftconvolver`, `imgui`, `kissfft`, `PFFFT`,
   `rack_dsp`, `sndfile`, `sokol_gfx`, `yasio`, `AudioFFT`, `audio_fft`,
   `dattorro_verb`, `pitch_detector`, `yin_pitch` - and the eight packages that
   are fetched but neither linked nor included (`aubio`, `iPlug2`, `ChowCentaur`,
   `VCV-Prototype`, `soundpipe`, `transdes`, `whetstone`,
   `multiband-transient-shaper`). `libsndfile` and `rack_dsp` are on both lists;
   deleting `sndfile` removes the last LGPL question that has nothing to do with
   the audio.

   **The link half of this is done.** Eighteen entries came off
   `target_link_libraries(first ...)` - the fifteen above, plus
   `signalsmith-stretch`, `SoundTouch`, `farbot` and `q_dsp`, with
   `pocketfft`/`xsimd` already having left by the other route. What is left on the
   line is what `Source/` includes, and the PGPL/LGPL picture improved with it:
   SoundTouch (LGPL-2.1) and libsndfile are no longer statically linked, because
   nothing called either, and `signalsmith-stretch` came off with them after the
   entry above was corrected - a library the code cannot call yet is not a use,
   and the vendored source plus the CPM fetch stayed for the corrector work,
   which then arrived (WP4 in [library-integration-plan.md](library-integration-plan.md)
   later removed SoundTouch's target, fetch and vendored tree as well: the
   corrector ships its own shifter and uses signalsmith as an opt-in engine, so
   a third stretcher never became the caller that item 1.2's fetch would have
   justified). The packages are still FETCHED; deleting those is the
   configure-time half of the item and is still open for the rest, because a
   fetch is also what makes adopting one of them a one-line change. `chowdsp_dsp_utils` **is off the line now**: the code
   calls only `chowdsp_math`'s approximators, so the GPLv3 module was dropped and
   with it the binary's GPL obligation - the third option in 1.1 above, taken
   under WP1 of [library-integration-plan.md](library-integration-plan.md). The
   package is still fetched for the BSD modules beside it.

   `tests/linkline/check_linkline.py` is the check item 3 asks for, and it is in
   the `dsp-tests` job: it fails on a linked target no include names, on an
   included library that is not linked, and on a `J37_HAS_*` probe nothing reads -
   the last of which is how xsimd's dead branch was found.

   **`pocketfft` has left this list since it was written, and by the other
   route.** `Source/DSP/SpectrumAnalyser.h` includes it, so it now has a caller to
   break before it can be deleted, and `tests/spectrum/run.sh` builds that stage
   both with the library and without it. That is the shape this item argues for -
   a linked library the code actually calls - reached by USING the library instead
   of by deleting it from the link line, and it is the cheaper of the two whenever
   the library is the right tool. The same audit found two entries whose prose
   claimed a use that did not exist: `OptionalLibraries.h` said
   `signalsmith-stretch` stretched time in the transport (it does not, and a tape
   slowing down is supposed to drop the pitch), and `J37_HAS_SIGNALSMITH` was
   never probed at all, so the macro read 0 in every build. Both libraries are
   still linked and still read by no code; the corrected entries say which stage
   should adopt `signalsmith-stretch` (the corrector, which shifts pitch at
   constant duration) and leave the deletion decision where it was.

   **`xsimd` has left the pile by the same route as `pocketfft`.** It appeared in
   the analysis's "actually included by Source/" list while no line of `Source/`
   included it: the only mention was behind a `J37_USE_SIMD_TANH` flag no build
   threw, guarding a function (`j37Tanh`) that nothing called, whose body called
   `xsimd::tanh` on a float - and xsimd's scalar entry point is `using std::tanh;`
   (`xsimd/arch/xsimd_scalar.hpp`), so the branch would have switched nothing even
   with the flag thrown. All three are fixed: the shaper's eleven tanh calls go
   through the seam, the flag is a real CMake option that is OFF by default
   because it changes the rendered audio by 1.19e-7, `tests/dsp/simd_tanh_test.cpp`
   builds the three shapes and compares their curves against each other, and
   `tests/dsp/run_bench.sh` measures what it buys - ~2.4 ns per call against
   `std::tanh`'s ~6.7 ns, and about 1.5x off the saturation core itself.

   **The two vendor libraries have left the "linked and inert" pile, by the same
   route.** `cmake/J37VendorLibraries.cmake` used to discover Intel IPP and Apple
   vDSP, link them, and define `J37_HAVE_IPP` / `J37_HAVE_VDSP` for a plugin that
   read neither. It now throws the IPP **linking-model** macro JUCE's own FFT
   engine is compiled under - there is no `JUCE_DSP_USE_INTEL_IPP` in JUCE 9.0.5,
   whatever the build guides say - and throws it only for the single-threaded
   static layout whose whole link line was measured against Intel's own wheel.
   That measurement also fixed two things the switch alone would not have
   survived: the include directory JUCE's engine needs is `include/ipp` rather
   than `include` (the wheels keep `ipp.h` alone at the top and the real headers
   one level down), and the engine's FFT init links through `ippvm`, which was
   not on the line. On a machine with that layout, `juce::dsp::FFT` - and so the
   Convolution behind the IR cabinet - is Intel's rather than JUCE's, and the
   licence consequence is real: that binary carries Intel's IPP object code, so
   the terms to read before distributing it are Intel's and not this
   repository's. On Apple nothing is thrown, because the vDSP that runs there is
   JUCE's own, from the Accelerate framework `juce_dsp` declares itself.

   This does not change the deletion decision above: the configure-time half below
   (deleting the fetched-but-unused packages) is still open on purpose, because a
   fetch is what makes adopting one a one-line change. The link half is closed: the
   fifteen entries above are off `target_link_libraries(first ...)`, and the check
   item 3.3 below asks for - the one that compares the link line to the includes -
   is in, as `tests/linkline/check_linkline.py`. `tests/definitions/check_definitions.py` is its
   sibling: it compares the *macros* the build hands the compiler against the
   preprocessor branches that read them, which is the same question one level
   down, and it is what caught this pair.
3. **Add a check that keeps it that way.** A five-line script comparing the
   names in `target_link_libraries(first` to the `include <...>` set under
   `Source/` would have caught this on the day it was written, and will catch it
   the next time somebody links a library "just in case". It belongs in the
   `dsp-tests` job beside the other text checks.

   **Done** - `tests/linkline/check_linkline.py`, wired into that job. It asks
   both directions of the link question (linked but not included, included but
   not linked) and a third the original sketch did not have: every `J37_HAS_*`
   macro in `OptionalLibraries.h` must be READ by something outside it, which is
   the defect that let xsimd's branch reach two builds without being compiled.
   The one exception the script used to carry - `chowdsp_dsp_utils`, the GPLv3
   module and the licence decision above - is gone, because the module is gone:
   the probe left `OptionalLibraries.h` with it, and the allowance dictionaries
   are empty on purpose.

*Cost:* an afternoon for the deletion and the check, plus whatever the licence
decision costs. *Payoff:* a shorter configure, a shorter build on five platforms,
and a binary whose terms are known rather than inherited. *Evidence*:
[analysis §5](plugin-analysis.md#5-the-link-line-is-larger-than-the-code).
*Verify:* CI green on all seven jobs, and the check fails when a dependency is
added to one list and not the other.

### 2. Make the common failure a two-minute failure

One missing include currently costs five platform builds, twelve minutes of wall
clock and a red run per platform (analysis §6: `build-windows` 12 m 25 s,
`build-linux` 10 m 59 s, `build-macos` 8 m 25 s).

- **A compile-only job** that builds the plugin's translation units with
  warnings as errors and no linking, before the platform jobs fan out. It is not
  a substitute for them: it is what makes the class of failure that has cost the
  most on this repository visible in the first two minutes instead of the
  fifteenth.
- **ccache** in the workflow. These builds are dominated by JUCE, glm, xsimd and
  the rendering backends, which never change between runs.
- **`J37_BUILD_JOBS`** already bounds the parallel compile on the Linux runners
  after the OOM kills; that bound should be in the compile-only job from the
  start rather than discovered again.

   **The compile-only job is in:** `compile-gate` in `.github/workflows/build.yml`
   is the first job in the workflow. It checks out JUCE and the two NAM Core trees,
   puts the ccache launcher in front of `$CXX`, and runs the two checks that already
   existed - `tests/dsp/check_headers_juce.sh` and
   `tests/editor/check_editor_juce.sh` - before any platform build starts. It links
   nothing and measures no audio: it answers "does the source still parse against
   real JUCE", which is the question the four slow jobs used to answer first. ccache
   is in the harness and CMake jobs through `./.github/actions/ccache`; the two
   Windows jobs still build uncached, because that action installs ccache with apt.

*Cost:* half a day. *Payoff:* the most common failure mode gets its own fast
lane. *Evidence:* [analysis §6](plugin-analysis.md#6-the-build-is-the-slowest-thing-in-the-project).
*Verify:* the new job's duration is under three minutes on a cold cache and
under one on a warm one.

### 3. Stop pulling `<JuceHeader.h>` into every translation unit - **done**

`CMakeLists.txt` already names this as the follow-up to the Projucer migration:
the sources include `<JuceHeader.h>`, which is how the old project exposed JUCE,
and the modern idiom is the individual `juce_*` module headers. A file that needs
one type currently parses every module.

**Done, measured 2026-12-14.** No file under `Source/` includes `<JuceHeader.h>`
any more (`grep -rn '#include <JuceHeader.h>' Source/` is empty). The fourteen
files that did - `PluginProcessor.h`, `PluginEditor.h`,
`ProcessorStateFormat.h`, `PanelAssets.h`, `PanelPaint.h`, `PanelText.h`,
`PanelTranslations.h`, `NativeRenderer.h`, `NativeRenderer_Bgfx.cpp`,
`NativeRenderer_Sokol.cpp`, `RenderBackend.h`, `TapeScene.h`,
`DwellTooltipWindow.h`, `EditorPreferences.h` - now include the exact
JUCE module headers they use (`juce_core`, `juce_data_structures`, `juce_events`,
`juce_graphics`, `juce_gui_basics`, `juce_gui_extra`, `juce_audio_processors`,
`juce_audio_utils`, `juce_audio_formats`, `juce_dsp`, `juce_opengl`).
`BinaryData.h` stays named in the two files that read it directly (`PanelAssets.h`
for the art slots, `PluginEditor.cpp` for the presets and translation tables);
the processor and editor headers do not read it, so they do not include it.
`ProjectInfo` is read by nothing under `Source/`, so its namespace block - which
the generated header used to carry into every translation unit - is gone.

Two names the wide include used to smuggle in had to be named at the site that
uses them, and both are real dependencies rather than leftovers:
`NativeRenderer_Sokol.cpp` derives from `juce::OpenGLContext`, so it takes
`juce_opengl`; `PluginEditor.h` holds a `std::unique_ptr<melatonin::Inspector>`
in `JUCE_DEBUG`, so it takes `<melatonin_inspector/melatonin_inspector.h>` under
the same guard - a third-party module the generated header carried because
`juce_generate_juce_header` writes the linked targets into it. Every file that uses unqualified JUCE names also gained the
`using namespace juce` the generated header used to provide, so those names
below it are unchanged. Two files needed no such line and did not get one:
`RenderBackend.h` and `ProcessorStateFormat.h` write every JUCE name qualified
(`juce::String`, `juce::ValueTree`), so a using-declaration there would only
have opened the whole `juce::` namespace to a header that asks for one type.

`juce_generate_juce_header(first)` stays in `CMakeLists.txt`: it still produces
`BinaryData.h`, which the two files above read, and it keeps the linked
module list in one place. What left is only the `#include <JuceHeader.h>` lines.
The checks that guard it did not need to move: `tests/dsp/check_headers_juce.sh`
compiles its own module list, and `tests/editor/check_editor_juce.sh` still
writes its `JuceHeader.h` stub - the header-alone pass compiles each panel
header behind that stub by design (a panel header may rely on `juce::` names
already declared, and the stub is that declaration), so the stub now guards
the check's own compilations rather than any `Source/` file. The main build
(`cmake --build build --target first`) and both JUCE-compiling checks pass on the
narrowed includes, 0 warnings from `Source/`. The wide include is gone because
each translation unit now parses the modules it names rather than all of them.

*Cost:* mechanical, file by file, and the two JUCE-compiling harnesses
(`tests/editor/check_editor_juce.sh`, `tests/dsp/check_headers_juce.sh`) are
exactly the checks that make it safe. *Payoff:* the largest single build-time
lever in the repository, paid on every platform and every run. *Evidence*:
[analysis §6](plugin-analysis.md#6-the-build-is-the-slowest-thing-in-the-project).
*Verify:* the compile-only job's time before and after, on the same runner.

## Priority 2 - the parts nobody can see

### 4. Keep taking `processTapeEngine` apart at its own seams - **done**

It was **1,654 lines in one function** when this plan was written (analysis §2).
`BlockRateCoefficients.h` proved the recipe: name the state, move the coefficients
beside it, let the per-sample loop call one thing. Four stages were named, in the
order they pay off - the ones that were still inline in the loop and easiest to
reason about separately - and all four are out of the function now:

- the **AUTO GAIN compensator** - `Source/DSP/AutoGainCompensator.h`, pinned by
  `tests/gain`: it only restores, stops at 12 dB, holds through silence and does
  not chase a transient;
- the **safety limiter** - `Source/DSP/SafetyLimiter.h`, pinned by `tests/limiter`:
  bit-for-bit transparency below the ceiling, a catch measured in milliseconds, a
  release slow enough not to pump between notes, and the same shape at every
  engine rate;
- the **anti-phase guard** - `Source/DSP/MultibandPhaseGuard.h` (three bands rather
  than one), pinned by `tests/phase`: the crossover flat, the per-band rotation and
  the unwind after the fault ends;
- the **MIX crossfade** - `Source/DSP/MixCrossfader.h`, pinned by
  `tests/mix_crossfader`: 0 % is the dry input bit for bit, 100 % is the tape path,
  the law is equal power with its +3 dB correlated midpoint measured rather than
  hidden, and BOTH legs carry the transport gate - which is the claim the transport
  check can only see as text and a harness can now drive.

What is left of the signal path's own length (see SPLITTING-BIG-FILES.md, step F)
is the ~1,570 lines of per-block derivations, which is a move rather than a rewrite.

*Cost:* one stage per sitting, each one a move plus a harness section.
*Payoff:* the function is shorter, and four audible behaviours are measurable
rather than described. *Evidence:* [analysis §2](plugin-analysis.md#2-the-processor-is-one-file-and-one-very-long-function).
*Verify:* each extracted stage has a harness section that renders it and asserts
on the property its comment claims - all four do today.

### 5. Drive `processBlock` with the buffer shapes hosts actually hand over - **covered**

Zero frames, one frame, a prime block size, a rate change between blocks, a
plugin that is prepared and never played, a stop followed by a start at a
different rate. A harness in the shape of `tests/state` that drives the whole
chain unconditionally and asserts "no NaN, no denormal, no output above the
ceiling, DELTA silent at MIX 0" covers the class of bug that costs a user their
session and that neither the sanitizers nor the per-stage harnesses can see.
*Evidence:* [analysis §4](plugin-analysis.md#4-what-is-measured-and-what-is-not).

**Covered, measured 2026-12-14.** No new harness was needed: the two
processor-level harnesses already drive the whole chain this way.
`tests/parameter_audio.cpp` renders all 153 registered parameters through the
real `processBlock` at PLAY and prints 153/153 passed. `tests/processor_boundaries.cpp`
is the buffer-shape harness itself: empty blocks, 1/257/509-frame blocks, a
48->96 kHz rate change between blocks, prepare/release without playback,
restored state across the lifecycle, and an oversampling switch under an
engaged autotune - all passing. The one assertion this pass did not add is a
denormal counter: `processBlock` runs under `juce::ScopedNoDenormals`, which
is the mechanism, and the boundary harness's silence checks are what would
catch a denormal that escaped it.

### 6. Give the rendering backends a compile check - **done**

`Source/GUI/NativeRenderer_{D3D11,D3D12,Vulkan,Metal}.cpp` and
`TapeSceneShaders.h` are compiled only by the platform jobs, one OS each. A job
that includes each translation unit in an offscreen build - no window, no
swapchain, just the type checks - catches the failure that has already cost this
repository a fifty-line cascade of glm errors, in seconds, on Linux, for all four.
*Evidence:* [analysis §7](plugin-analysis.md#7-the-renderers-have-no-coverage).

**Done, measured 2026-12-14.** `tests/editor/check_editor_juce.sh native`
compiles each backend with its macro on: D3D11 and D3D12 pass on this machine
(Windows SDK 10.0.26100), Vulkan is skipped with a printed reason when
`vulkan/vulkan.h` is absent, and Metal is named as a macOS-job check because
Objective-C++ cannot be type-checked on Windows at all. The pass found real
faults the staged bodies had never been compiled with their macros on:
`NativeRenderer_D3D11.cpp` called an `ensureMeshes()` nobody had written, read
`frame.clearColour` (a member `SceneFrame` does not have; the colour is
`backgroundColour`, as the Sokol backend reads it), and declared
`const auto levels[]` / `const auto values[]` arrays that do not deduce;
`NativeRenderer_D3D12.cpp` carried the same missing `ensureMeshes()`, an
`ID3D12InputLayout` type the API does not have, a wrong topology enum, a
constant buffer read through a `GetResource()` D3D12 does not offer, and a
mesh without the `baseVertexIndex` its draw call used. All fixed; the native
pass is green and the full editor check ends with 0 warnings from `Source/`.

### 7. Lock the tone - **done, as a tolerance gate**

Nothing in the suite compares a rendered buffer to a reference: every claim is a
local property (a level, a ratio, a monotonicity). For a saturation plugin the
cheapest useful addition is a **reference render**: a short signal through the
whole chain at a fixed set of parameters, with a checksum or an RMS/peak
tolerance pinned in the harness. It will not catch a deliberate voicing change -
it is not meant to - it catches the refactor that moved the sound by 0.2 dB.
*Evidence:* [analysis §4](plugin-analysis.md#4-what-is-measured-and-what-is-not).

**Done, measured 2026-12-14.** `tests/reference_render.cpp`
(`j37_reference_render`, registered with `add_test`) renders three fixed
scenarios through the real `processBlock` at 48 kHz - tape, tape at 2x, and
the three EQ bands with the impulsive vinyl stage off - and `--check` gates
RMS within 1.5e-2 relative and peak within 5e-2 relative of the measured
expectation (tape 0.117970 / 0.254795, tape2x 0.118350 / 0.225231,
eq 0.097337 / 0.243356). A bitwise checksum pin was measured and rejected:
the same binary gives a different checksum on every run, and the HEAD
monolith (MSVC) and this tree (clang++) agreed on RMS and peak to six
digits while differing on every checksum, so a bit pin gates the compiler,
not the sound.

The stray peaks that once kept peak ungated (0.735038 on tape, once in
twenty runs, RMS normal) were the harness reading its own programme past
the end: 48,000 frames in 512-sample blocks left a partial last block
whose tail was heap garbage, at the very end of the render. The programme
is now a whole number of blocks (94 x 512) and only full blocks render;
thirty consecutive runs then agreed on RMS and peak to all six printed
digits, so peak is gated. The determinism note in the harness states all
of this with its numbers, and the engine was never the source: every
noise stage is seeded in `prepareToPlay`.

### 8. Close the parameter-versus-badge gap - **done, by the count**

Of the 109 parameters, 12 are deliberately outside every preset, 101 are set by
the presets, and **104** are watched by the dirty badge - so five parameters can
change without the panel offering to save them (analysis §3). Either those five
mark the preset dirty, or they are named as session-level like the twelve.

**Closed by measurement, 2026-12-14:** the parameter table has grown to 153
registered parameters and the dirty badge watches all 153 of them
(`tests/presets/check_presets.py`: "153 registered, 153 watched by the dirty
badge, 14 excluded"). There is no unwatched remainder to name or to wire in.

### 9. Make translation coverage a number

`uk.txt` is 420 live entries against 1,744 distinct source strings in 140 source
files (current `tests/translations/check_translations.py` output: `2 table(s) [en.txt,
uk.txt], 420 entries, 1744 distinct strings in 140 source file(s)`). The tooltip
sentences are now fully translated into Ukrainian (PR #390: PENTODE/TRIODE/
TRANSISTOR type selectors and the 26 effects-rack stages); printing the
untranslated count per language on every run is done below. Filling the missing
translations themselves is translator work, not a code item: English stays the
fallback by design, and the check says so rather than gating on it.

   **That half is in.** `tests/translations/check_translations.py` now prints one
   coverage line per table: the sentence-shaped literals under `Source/` are the
   denominator, each table's sentence keys the numerator, and the untranslated
   remainder is stated in words. It is a report and never a gate, which is why a
   half-translated panel still passes - the design says English is the fallback. The
   source language is named as such instead of being reported as 0 %, because its
   value IS the key it would look up. On this tree: `coverage uk.txt: 256 of 533
   sentence(s) translated (48 %), 277 still English`.

### 10. Write down the two decisions a reader will otherwise re-litigate - **done**

The first decision is in `Source/DSP/LoudnessMeter.h`'s doc comment now: a mono
instance feeds the meter the same sample twice (`updateSampleLoudnessMeters` passes
`channelData[0]` as both channels), so the two mean squares add and mono reads the
same number as dual-mono - and "fixing" the duplicate would move every mono mix by
3 LU. The second half of this item was already true of the tree: `cmake/` carries no
`kiss_fft` copy and no Opus header workaround, so there is nothing left to remove.

- **A mono instance feeds the loudness meter the same sample twice**, so it reads
  the stereo sum. That is self-consistent and it is nowhere stated; the next
  reader will "fix" it and move every mono mix by 3 LU. Put it in the meter's doc
  comment (`Source/DSP/LoudnessMeter.h`).
- **The JUCE Opus compile issue is resolved in 9.0.5.** Upstream now includes
  `kiss_fft.h` from `mdct.h` before using its scalar types, so this repository's
  local header workaround and CMake copy are no longer needed. *Evidence*:
  [analysis §8](plugin-analysis.md#8-the-juce-opus-issue-fixed-upstream-in-905),
  [§9](plugin-analysis.md#9-details-that-will-bite-the-next-reader).

### 11. Put the numbers where they can be re-measured

Twice now this document has quoted a line count that was true when written and
false a month later (analysis §9). The fix is a rule rather than a rewrite:
**a number in `docs/` is either printed by a check or given with its command.**
Appendix A of the analysis is the pattern - every figure there has the command
that produces it next to it.

**The rule stands, stated plainly (2026-12-14):** it is a writing rule for the
next number, not a cleanup of the old ones. Retroactively re-measuring every
figure in `docs/` is out of scope here; what this pass did was re-measure the
figures its own items quote (the parameter count, the TU and header counts the
checks print, the render pins) and leave the rest dated as written. A number
without a command is a dated observation, and the date is the honest part.

## Priority 3 - product and prose

### 12. A panel that says what it is doing - **done**

The SETTINGS control already reports the active renderer fallback and explains
it. The same treatment is missing for the two states a user actually asks about:
**why is the output quieter** (AUTO GAIN is restoring, the limiter is working,
the machine is stopped) and **why is nothing happening** (the transport is armed
waiting for the host, a model failed to load, the IR file is missing). Those are
three numbers the engine already publishes and three sentences the panel does not
yet say.

**Done.** `Source/PluginProcessor.h` publishes `getAutoGainDb()` and
`getLimiterGain()` (relaxed stores on the signal path, beside the gains they
publish) and `quietOrIdleReason()`, which returns a KEY - bypassed, waiting
for host, machine stopped, limiter working, auto gain restoring - not a
sentence. `Source/GUI/EditorTimer.cpp` maps each key to its own `xlat()`
words, so the translation checker sees every key it must find, and the
status line also names LOAD FAILED with the engine's own reason and
NO IR LOADED. A dynamic `xlat(reason)` was written first and rejected: it
passes the checker while translating nothing.

### 13. Keep the documentation honest about `J37` - **done, as the second option**

`J37` survives as a build-flag prefix and a header name after the product rename,
which is deliberate for the tape formula and accidental for the rest. Either the
flags get renamed in one mechanical commit, or the README's renaming note gets
one line naming them as build configuration - whichever, on purpose.

The README's renaming note (`### Renaming note`) now carries that sentence: `J37`
survives where it is a tape formula and in the internal build-flag names
(`J37_BUILD_TESTS`, `J37_BUILD_COMMIT`, `J37_FAST_WINDOWS_BUILD`), which are build
configuration rather than user-facing product identity. No flag was renamed, so no
build script, workflow or release command changed.

## New ideas

Features that follow from what the engine already is. None of them is scheduled;
each one says what it would be built out of.

| Idea | What it is | Why it fits this engine |
| --- | --- | --- |
| **LUFS-target AUTO GAIN** | let the compensator aim at a loudness target instead of unity, once the meter and the compensator read the same signal | the meter is already the panel's ground truth and the compensator is the one unmeasured gain stage (item 4) - doing them together is one piece of work |
| **Glue sidechain input** | let the two glue compressors be driven by an external bus | they are already signal-driven and their timing already follows the tape type and speed; a sidechain makes the "compressor-coupled saturation" claim user-controllable |
| **Mid/side drive and glue** | process the side channel with its own DRIVE and glue amount | the engine already has a stereo width stage and a stereo tape offset; M/S is the natural next stereo control and it is what the bus use case asks for |
| **Print / commit to the DAW** | render the machine's output into the host's audio in one action | every parameter is automatable and every stage is deterministic; a commit function is mostly bookkeeping, and it is what mastering users actually reach for |
| **Loudness-matched A/B** | match the level between the A and B slots before comparing | the plugin has A/B slots and a real loudness meter; unmatched A/B is the oldest mistake in audio |
| **Preset browser** | tag, search and preview the 35 factory presets and the user's own | the preset table is JSON and already consistent with the parameter table, so this is UI over data that exists |
| **Per-band drive** | three-band saturation on the existing three-band EQ split | `ThreeBandEq.h` already splits the signal; the shaper is per-sample and stateless |
| **Spectrum / harmonic view** | draw the harmonic analyser as a curve instead of a number | `HarmonicAnalyser.h` measures the shaper's own input and output today |
| **Tape-stop as automation** | make the transport keys automatable parameters | `TransportRig` is deterministic and driven frame by frame; the host-facing half is exposing the keys |
| **Session-aware wow/flutter** | offer a flutter rate that locks to the host's tempo | the modulation is already a set of shaping curves on the machine's rate |
| **Import / export a preset as a file** | a `.miboxpreset` the user can send someone | the format already exists as the user-preset file; this is a menu item and a dialog |
| **Accessibility pass** | real names and values on every control for screen readers | 109 widgets with panel-drawn text are the exact case where a screen reader needs help, and the widget table is centralised in `PanelText.h` |
| **Coverage in the panel** | a build/health line that prints which optional libraries this build has | `OptionalLibraries.h` already knows, and it is the first question a bug report raises |

## If you do three things

1. **Settle the licence question and trim the link line to what the code
   includes.** Every other plan in this document is cheaper once the dependency
   graph means something (Priority 1.1).
2. **Add the compile-only gate and ccache.** It converts the most expensive
   failure class on this repository into the cheapest (Priority 1.2).
3. **Take the compensator out of `processTapeEngine` and measure it.** It is the
   only gain stage in the chain that nothing measures, and it is the first step
   towards a function a reviewer can read (Priority 2.4).

## New ideas: how to choose one

If a feature has to be picked tomorrow: **loudness-matched A/B**, then
**LUFS-target AUTO GAIN**. Both are small, both use machinery that already
exists and is already tested, and both are the kind of thing a mastering user
notices immediately. The expensive ones on the list - mid/side drive, per-band
drive, print-to-DAW - are only worth starting after the link line and the
compile gate, because they are the changes that will be built, rebuilt and
reviewed the most.

## What the last plan delivered

The previous revision of this document was a working list written from the CI
logs of the day. Its items, and where they stand:

| Item | Status |
| --- | --- |
| Split the three long files (`PluginProcessor.h` 7,605 / `.cpp` 7,220 / `PluginEditor.cpp` 9,441 lines) | **done** - 1,904 / 1,325 / 2,615 today, with the DSP in 26 headers, the editor in 26 files and the signal path in a file of its own |
| Let the harnesses `#include` the moved stages instead of cutting text | **done** - the DSP extractor's header list is empty; only the inline shapers are still cut |
| Add the check that makes a split safe | **done** - `tests/editor/check_editor_juce.sh` compiles every translation unit and every `Source/GUI/*.h` against real JUCE, and caught three faults on its first run |
| Decide what the loudness meter is for, and write it down | **partly** - the meter's contracts are pinned by `tests/dsp/loudness_test.cpp`; the mono-instance question is still open (item 10) |
| Extract the AUTO GAIN compensator and measure it on signal | **done** - `Source/DSP/AutoGainCompensator.h`, pinned by `tests/gain` |
| Keep taking `processTapeEngine` apart at its own seams (the four stages of item 4) | **done** - the guard, the compensator, the limiter and the MIX crossfade are headers of their own, each with a harness that renders it |
| Give the rendering backends a compile check | **done** - item 6: the `native` pass of `tests/editor/check_editor_juce.sh`; it caught and the tree now fixes the never-compiled D3D11/D3D12 bodies |
| Drive `processBlock` with real buffer shapes | **done** - item 5: `tests/processor_boundaries.cpp` is that harness, and `tests/parameter_audio.cpp` covers all 153 parameters through the real chain |
| Say what a mono instance reads, or change it | **done** - item 10, first half: the duplicate-feed rule and its +3 LU consequence are in `Source/DSP/LoudnessMeter.h`'s doc comment |
| Make translation coverage a number | **done** - `tests/translations/check_translations.py` gates dead keys, missing lookups and empty entries AND prints one coverage line per language (item 9): the sentence-shaped literals in `Source/` are the denominator, each table's sentence keys the numerator, and the source language is named as such rather than reported as 0 %. Current run: `coverage uk.txt: 256 of 533 sentence(s) translated (48 %), 277 still English` |
| An index of what the suite guarantees | **done** - [tests/README.md](../tests/README.md) |
| A fast compile gate, and ccache | **done** - item 2: the `compile-gate` job runs first, ccache is in the harness and CMake jobs |

## Limits of this plan

- The plugin cannot be built or run in the environment this was written in (one
  CPU, 2 GB, no CMake, no ALSA headers), so every claim about runtime behaviour
  comes from a harness that renders the shipping code or from the CI logs.
  Items 5, 6 and 7 are proposals, not measurements.
- The licence section states what the components' own repositories publish and
  what the build currently links. It is not legal advice, and the `chowdsp_utils`
  commercial option is a conversation with that library's author, not a
  checkbox.
- The new ideas are reasoned from what the engine already contains; none has been
  prototyped, and the ones that touch the audio path (mid/side, per-band drive)
  would each need their own harness section before they could be trusted.
- This plan is derived from [plugin-analysis.md](plugin-analysis.md), which dates
  from the same day. Re-measure before re-planning: Appendix A of that document
  has the commands.
