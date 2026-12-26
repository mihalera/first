# The test suite

An index over `tests/`, not a replacement for the prose inside it: every harness
header explains *why* it exists and what it was written for, and the tables below
answer the question you actually arrive with - **if I change X, what will catch
me?** - in one screen.

Everything here runs on a machine with nothing but a C++17 compiler, Python 3 and
bash. No JUCE build, no audio device, no plugin host, no CMake configure. The
whole suite is seconds of work, which is why it runs on every pull request and
not only where the plugin is built. The two rows that need something *fetched*
first say so where they appear: Catch2 for the unit suite, nanobench for the
benchmarks.

## Run it

```bash
tests/dsp/run.sh          # subharmonics (SUBFUND), the loudness meter, the shaper's tanh seam, and the noise decoder
tests/fx/run.sh           # the creative effects rack: 25 stages, the multiband compressor, and every rack CONTROL swept one at a time
tests/layout/run.sh       # knob geometry on every page at four panel sizes, the page chips'
                          # captions, and the deck's dust and state badge run frame by frame
tests/layout/render.sh    # the state badge on the PIXELS: the real editor painted into a
                          # juce::Image at three window widths (needs -DJ37_BUILD_TESTS=ON)
tests/tooltip/run.sh      # the tooltip dwell, at exact millisecond boundaries
tests/state/run.sh        # session state round trip, format-14 versioning, and canonical miboxChain normalization (pre-release < 14 migrations retired in Stage 7)
tests/eq/run.sh           # ParametricEq 5-12 band DSP response, flat bypass, high-Q stability, and ChainModel/MixNode checks
tests/parameters/run.sh   # every parameter ID, type, range, default, choice, and legal value, plus one unique pinned test per parameter (507 total)
tests/transport/run.sh    # the transport rig, frame by frame
tests/pitch/run.sh        # the pitch tracker, the corrector stage, and BOTH of its engines
tests/phase/run.sh        # the three-band output anti-phase guard, band by band
tests/gain/run.sh         # the AUTO GAIN compensator, on generated signal
tests/limiter/run.sh      # the output safety limiter, catch and release
tests/stereo_offset/run.ps1 # stereo tape offset, LO-FI hold sync, and ping-pong delay routing
tests/mix_crossfader/run.sh  # the MIX crossfade, its law and its two gated legs
tests/neural/run.sh       # the rate bridge, the stage with RTNeural stubbed, and the .nam fixtures through BOTH engines
tests/spectrum/run.sh     # the spectrum analyser: pocketfft in, out, and the ArmPL branch through a stand-in FFTW
tests/reverb/run.sh       # the room reverb: T60 in seconds, at 44.1, 48 and 96 kHz
tests/scene_frame/run.sh  # the frame a native backend receives: validity, shared meshes, the deck's layout
tests/osc/run.sh          # the staged OSC codec (bytes, padding, bundles), its address surface, the ring's ball and the modal voice
tests/scale/run.sh        # scale degree membership, all tonic/mode ring notes and note-sector round trips
tests/diagnostics/run.sh  # the diagnostic switch, the trace sink and the shutdown watchdog (real thread stacks on Windows)
tests/fuzz/run.sh         # the WAV decoder fed mutated bytes, under ASan/UBSan and (where clang is) libFuzzer
tests/unit/run.sh         # Catch2 DSP unit suites (273 test cases, including stage2a/eq_svf/stage2c/stage3/stage4/stage5/stage5a/stage5b_6/anti_resonant/gate_processor; baseline: docs/dsp-baseline-stage0.md)
cmake -S . -B build-tests -DJ37_BUILD_TESTS=ON
cmake --build build-tests --target j37_parameter_audio_tests
ctest --test-dir build-tests -V -R parameter_audio

Those three lines are the exception to "no CMake configure": the two harnesses
link the shipping plugin, so they are configured and built into a build of
their own - `build-tests/`, described by `tests/CMakeLists.txt` - and a normal
plugin build (`build/`) neither describes nor builds them.

tests/dsp/check_headers_juce.sh     # every Source/DSP/*.h against real JUCE
tests/editor/check_editor_juce.sh   # every translation unit and Source/GUI/*.h against real JUCE

tests/dsp/run_bench.sh    # measurement: the DSP hot paths, with and without the xsimd tanh
tests/neural/run_bench.sh # measurement: .nam inference cost on NAM Core and RTNeural
cmake --build build-tests --target j37_process_block_profile
./build-tests/bin/j37_process_block_profile   # measurement: processBlock at OFF/2x/4x/8x, plus the bare oversampler
cmake --build build-tests --target j37_oversampler_null
./build-tests/bin/j37_oversampler_null        # measurement: the two oversampling chains, subtracted, at 2x/4x/8x
cmake --build build-tests --target j37_oversampler_alias
./build-tests/bin/j37_oversampler_alias       # measurement: the alias energy a tanh shaper leaves, per factor and chain

python3 tests/presets/check_presets.py           # the factory preset table
bash tests/presets/check_ranges.sh               # every preset value against its parameter's range
python3 tests/theme/check_theme_wiring.py        # theme re-inking coverage
python3 tests/translations/check_translations.py # the shipped translation tables
python3 tests/parameters/check_parameters.py     # the table and the code that reads it
python3 tests/parameters/check_containers.py     # the 48-container partition of all 176 controlSpecs knobs
python3 tests/parameters/check_mix_wiring.py     # SATURATION CORE 9 SOURCE knobs and 7 voice/speed selectors against APVTS and SaturationCore
python3 tests/shaders/check_shaders.py           # the GLSL and the uniforms it is fed
python3 tests/definitions/check_definitions.py   # the macros the build defines, and who reads them
python3 tests/linkline/check_linkline.py         # the link line, against the includes under Source/
python3 tests/dependencies/check_unused_rack_fetch.py  # no unused Rack fetch with its unreliable GitLab submodule
python3 tests/dependencies/check_submodules.py           # every ThirdParty tree is a submodule, pins agree
python3 tests/dependencies/check_harness_preamble.py     # every harness uses tests/lib/harness.sh, by name
python3 tests/dependencies/check_markdown_links.py       # every relative link in the repository's markdown resolves
python3 tests/render_backend/check_render_backend.py  # renderer selection and adapter contracts
                                                   # Sokol GL/GLES surfaces, resize/threading
bash tests/render_backend/run.sh                 # backend choice IDs and AUTO, OPENGL, SOKOL routing
```

Two environment switches, both used by the workflows:

| Variable | Effect |
| --- | --- |
| `J37_SANITIZE=address,undefined` | builds every harness above, and the unit suite, with ASan + UBSan and turns them loose on the same assertions |
| `CXX` | the compiler to use; `g++` by default |
| `J37_NO_WARNING_GATE=1` | lets a harness run finish even when its compile warned (see below) |

`tests/processor_profile.cpp` is the third measurement, and the only one that times the
whole plugin rather than a stage: the real `processBlock` at every oversampling factor,
512 stereo samples at 48 kHz, the median of 1 500 blocks, with the bare
`juce::dsp::Oversampling` engine timed beside it so the filters' share is measured rather
than subtracted from unlike blocks. When HIIR is on the include path it also times that
chain through the same seam - `j37::Oversampler` with `OversamplingBackend::hiir` - in the
SAME run, and prints the chain's reported latency beside the delay it measures from a
30 Hz sine. Its numbers are in
[docs/library-candidates.md](../docs/library-candidates.md) §4. It gates nothing for the
same reason as the benchmarks: wall-clock time is a property of the runner.

The micro-benchmarks are separate and **informational**: `tests/dsp/run_bench.sh`
(nanobench, needs `-DJ37_BUILD_TESTS=ON` to have fetched it), `tests/neural/run_bench.sh`
(the .nam inference engines - see its row below), and the hot-path probe step in
`.github/workflows/build.yml`. Nothing fails a build because a benchmark got slower. It builds `tests/dsp/bench.cpp` TWICE - once as the engine
ships, once with `-DJ37_USE_SIMD_TANH=1` - so the rows the two logs share
(`SaturationCore::process` above all) are the measurement of what that switch
buys, on the same signal through the same file, rather than two benchmarks
being compared from memory.

`tests/neural/run_bench.sh` is the other measurement, and it is informational in
the same way. It compiles NAM Core from its own sources, generates the models the
`.nam` format actually ships from `tests/neural/nam_shapes.h` (a 16-channel,
ten-dilation WaveNet and a 20-cell LSTM, not the tiny fixtures), and prints
nanoseconds per sample and the share of one 48 kHz core for each engine - through
the shipping stage and through the backend alone, with the fixtures beside them
for scale. It fails only when a model does not load or renders a non-finite
sample; those numbers are why `J37_NAMCORE` is ON.

The unit suite needs a framework rather than a measurement, from the same
`-DJ37_BUILD_TESTS=ON` configure: `tests/unit/run.sh` compiles Catch2's own
amalgamated sources, looks for the checkout in the CPM cache and takes
`CATCH2_DIR` as an override. Unlike the benchmarks it IS a gate, because every
number in it is a property of a function rather than of the machine - there is
nothing in it that a busier runner could make flaky.

## The warnings gate

A warning from `Source/**` or `tests/**` fails the build it appeared in. The
scanner is [`tests/lib/check_compiler_warnings.py`](lib/check_compiler_warnings.py):
it reads a build log, keeps every compiler warning whose path is under `Source/`
or `tests/`, and ignores `JUCE/`, `ThirdParty/` and fetched `deps/` trees with a
count so a silent break in the filter is visible. CI runs it on every job that
compiles the project - the six platform builds, both CMake harnesses in
`dsp-unit` and the C++23 and C++26 builds - and `tests/lib/harness.sh` runs
it at the end of every harness, with the compiler wrapped so its output is what
gets read.

    python3 tests/lib/check_compiler_warnings.py build.log
    python3 tests/lib/check_compiler_warnings.py --self-test

`J37_NO_WARNING_GATE=1` keeps a harness run from gating, for a run whose warnings
are the point (a bisect, or a compiler probe).

## The shared preamble

Every harness sources [`tests/lib/harness.sh`](lib/harness.sh) - never runs it -
and that file owns the five facts the scripts used to repeat by hand: the
repository root, the compiler defaults, the sanitizer flags, a scratch build
directory, and where each dependency's headers live.

Includes are asked for by name:

    -I "$(j37_path pocketfft)" -I "$(j37_path source)"

rather than spelled out, because spelling them out is how a one-line dependency
change became three edits in three syntaxes, one of which failed silently: a
comment inside a backslash-continued argument list ended the compiler command
and the harness died with "no input files".

The preamble is deliberately *additive*. It will not put `dr_libs` or `xsimd` on
the include path for you, because several harnesses compile the same source
twice - once with the library and once without - to pin both branches of a
`J37_HAS_*` decision. A fixed include list would collapse those pairs.

It also owns the C++ standard (`J37_CXX_STD`, default `-std=c++20` - the same
standard the plugin builds with) and the warning set (`J37_WARNINGS`), so a
header that needs a C++20 facility fails here in seconds instead of in the plugin
build. Both can be overridden for one run:
`J37_CXX_STD=-std=c++17 tests/fx/run.sh`.

`tests/dependencies/check_harness_preamble.py` keeps the seam honest: every
harness sources the preamble, none defaults the compiler itself, none builds its
own sanitizer array, no include flag names `Source/`, `ThirdParty/` or `JUCE/` by path, and
none picks its own `-std=` or `-Wall`.

`tests/dependencies/check_markdown_links.py` covers the other half of the same
question for documentation: a relative link is resolved against the file that
wrote it, so a document that moves into a subdirectory cannot keep five paths
written from the repository root. Both spellings count - the target of an inline
`[text](path)` and the destination of a reference definition `[label]: path`,
where the path of a `[text][label]` link actually lives, which is exactly the
form a broken one hides in. It skips the submodules, the build trees and the
generated graph, strips fenced and inline code so examples are not links, and
leaves anchors alone - a link to a file that does not exist is the subject.

## What each harness compiles

This is the part that decides how much a green run is worth. A harness that cuts
a span of text out of a big file tests that span; a harness that *includes the
shipping header* tests the code the plugin compiles.

| Harness | What it compiles | How it gets it |
| --- | --- | --- |
| `fx` | `FxRack` and the five family headers under `Source/DSP/Fx/`: the 25 stages and `MultibandCompressor` | `#include`s the shipping headers with no extractor, no replica and no shim - none of them names JUCE - and renders signal through the same per-sample entry point the engine calls. Each stage's claim is measured on the audio: harmonics for the drives, a quantised grid for the bitcrusher, a held sample for the rate crusher, threshold behaviour for the gate, a removed spike for the anti-spike, band energy for the de-esser and the spectral gate, level movement for the tremolo, an octave down and up for the pitch stages, the tape loop for SPEED, and the upward lift for the compressor. A SECOND binary, `per_parameter_test.cpp`, asks the panel's own question and asks it once per control: neutral is bit-exact, a control that is moved changes the signal, every amount in the sweep stays finite and under a ceiling, and none of them drops the signal into inaudibility - it is what found the vocoder's fixed 14x makeup and the formant filter's Q-gain. A THIRD binary, `character_test.cpp`, locks the three defects reported after that sweep: a fuzz at half travel and above must keep BOTH halves of the waveform (it was a half-wave rectifier) at roughly its input's level and with no DC, a bitcrusher must not mute material below -12 dBFS while its grid stays coarse inside one block (a grid that chases the signal quantises nothing), and a vocoder's brightness must follow its input's - 2 kHz against 200 Hz - without lifting the level |
| `dsp` | the subharmonic generator, the loudness meter, a reduced replica of the signal path, the noise decoder behind the vinyl print - plus `j37Tanh`, `SaturationCore` and the seven curves, built THREE ways | extracts spans through `tests/dsp/extract.py`, **and** `#include`s every stage that has moved to `Source/DSP/`; the tanh seam's three binaries are one file compiled with and without `J37_USE_SIMD_TANH` and with and without xsimd on the include path, and the noise decoder is one file compiled with and without `ThirdParty/dr_libs` |
| `layout` | Mix Box V4 shell geometry across all 5 `UiFormFactor` modes, 10-container control coverage, touch-target tokens, spectrum level mapping, and animation timing | `tests/layout/v4_layout_test.cpp` `#include`s `V4ShellLayout.h`, `FormFactor.h`, `PanelContainers.h`, `SpectrumMetrics.h`, and `AnimationTiming.h` directly with no JUCE and no extractor |
| `oversampler_null` | both oversampling chains through the shipping seam: three programmes (a steady chord, drum hits, a music pattern) through `j37::Oversampler` with `OversamplingBackend::juce` and with `::hiir`, at 2x, 4x and 8x and at 44.1, 48, 88.2, 96 and 192 kHz, with every figure compared against a recorded baseline | links `first` like the harnesses above, renders three made-up programmes in code (the chord's partials are the same in Hz at every rate), aligns the two recordings on their spectra (HIIR's delay is fractional) and prints the level difference and the subtraction residual per band, in dB. It gates the setup AND the sound: `oversampler_null_baseline.h` records each rate's envelope (cleanest and worst null, largest broadband level difference) and the run fails when it leaves that envelope by 2 dB or 0.25 dB - see [docs/oversampler-null-test.md](../docs/oversampler-null-test.md) |
| `oversampler_alias` | the same seam with a `tanh` shaper between the two filters: two bin-centred tones in, the energy that folds back into the audio band measured per factor (2x, 4x, 8x) and per chain | links `first` like the harness above, and compares each recording against the shaper's own alias-free output, computed by sampling the curve 8 times per session sample - so the figure is energy the ideal output does not have, not a classification of bins. A control row runs the shaper with no oversampling; the run fails when the analysis cannot separate that from 2x, or when 8x is not 3 dB cleaner. See [docs/oversampler-alias.md](../docs/oversampler-alias.md) |
| `processor_profile` | the shipping processor's `processBlock`, every oversampling slot, `juce::dsp::Oversampling` on its own, and - when HIIR is available - the HIIR chain through `j37::Oversampler` beside it | links `first` like the boundary harnesses and drives the real host entry point at 48 kHz (plus one 96 kHz 8x row), reading the factor back through `getOversamplingFactor()` so a parameter that routes nowhere fails instead of timing the same block four times |
| `layout` (render) | the WHOLE editor, as the plugin builds it: this is the one harness that links the shipping target and paints it | `tests/layout/render.sh` builds the `j37_header_render_test` target of the `-DJ37_BUILD_TESTS=ON` tree, which links `first` and drives `createEditor()` exactly as a host does. The editor is painted into a `juce::Image` through a plain `Graphics` - no window, no desktop, no display - so the check runs on a headless CI runner and in a terminal |
| `tooltip` | `j37panel::TipDwell` - the rule that decides when a hint may be shown | `#include`s `Source/GUI/TipDwell.h` as it ships: no extractor, no shim, because the header includes nothing (the JUCE half is `Source/GUI/DwellTooltipWindow.h`) |
| `state` | the parameter table and the state functions | `tests/state/extract.py`, compiled against `tests/state/juce_stub.*` |
| `parameters` | every registered parameter's ID, version, name, type, default, range, grid, and every selectable choice - plus, in a second binary, each parameter's OWN pinned answer: the exact default, range, step, knob-taper centre, unit label and choice names unique to it, one unique test per parameter, with the table's order pinned row-for-row and both directions of the completeness rule (a parameter without a unique test, and a unique test without a parameter, both fail) | the shipping table and model lists extracted by `tests/state/extract.py`, compiled against `tests/state/juce_stub.*` |
| `transport` | `TransportRig` and `RepitchStage` | `#include`s the shipping headers from `Source/DSP/` |
| `pitch` | `PitchTracker`, `RealtimePitchShifter` and `CorrectorStage` | `#include`s the shipping headers from `Source/DSP/`, and builds `pitch_test.cpp` TWICE: once as the plugin ships it, and once with `-DJ37_CORRECTOR_USE_STRETCH=1` and `ThirdParty/signalsmith-stretch` on the include path, which is exactly the pair of switches CMake's option throws. The two binaries assert different promises, and the second one prints the numbers behind that option being OFF |
| `phase` | `MultibandPhaseGuard` - the crossovers, the six band envelopes and the rotation | `#include`s the shipping header from `Source/DSP/`: no extractor, no replica, because the guard is arithmetic on the two samples it is handed |
| `gain` | `AutoGainCompensator` - the programme-level correction, its pole and its ceiling | `#include`s the shipping header from `Source/DSP/`, with no shim at all: the stage names nothing of JUCE, which is what lets this compile with `-I Source` and nothing else |
| `limiter` | `SafetyLimiter` - the peak detector, the required gain, the catch/release pair and the ceiling | `#include`s the shipping header AND `Source/DSP/BlockRateCoefficients.h`, against the DSP harness's `shim.h`: the four coefficients come from the file the engine gets them from, so the harness measures the poles the plugin actually runs |
| `mix_crossfader` | `MixCrossfader` - the equal-power gain pair, the two gated legs and the clamp | `#include`s the shipping header from `Source/DSP/` and renders signal through the legs to measure the level across the travel: no extractor, no replica and no shim, because the stage names nothing of JUCE |
| `neural` | `RateBridge`, `NeuralStage` with `J37_HAS_RTNEURAL=1`, and the `.nam` fixtures in `tests/neural/fixtures/` through both engines | `#include`s the shipping headers. Five binaries: `rate_test.cpp` drives the bridge alone; `stage_test.cpp` stands RTNeural's two-method API in for (so the guarded half compiles with no library at all); `fixture_test.cpp` uses the REAL vendored `ThirdParty/RTNeural` AND `ThirdParty/namcore` off the probes in `OptionalLibraries.h` - which is why nothing there defines `J37_HAS_RTNEURAL` by hand - so a model FILE is loaded, driven through both engines and compared; the same file again WITHOUT `J37_NAMCORE`, which is the `-DJ37_NAMCORE=OFF` build and keeps the WaveNet-refusal branch compiled; and `nam_only_test.cpp`, NAM Core with `J37_HAS_RTNEURAL=0`, where the dispatch has to send the LSTM to NAM too. The NAM Core sources are compiled from their own tree and put on the link line as objects, not an archive: their architectures register themselves in file-scope statics that an archive would prune |
| `spectrum` | `SpectrumAnalyser` | `#include`s the shipping header from `Source/DSP/`, compiled THREE times: with `ThirdParty/pocketfft` on the include path; without it (the absent-library branch); and with `-DJ37_HAS_ARMPL=1` plus `tests/spectrum/fftw_stub` in place of ArmPL's `fftw3.h`, which compiles and RUNS the branch the ARM builds take, on an x86 machine that cannot link the real library |
| `fuzz` | `Source/DSP/NoiseDecoder.h`, compiled with the vendored `ThirdParty/dr_libs` | feeds the shipping decoder bytes no one wrote - truncations, bit flips across the header, zeroed and maximal channel/rate/size fields, appended garbage, random buffers - and asserts the header's own contract on every outcome. TWO builds of one source: the file's `main` is a fixed sweep that runs on any C++17 compiler, and the same file with `-fsanitize=fuzzer` is a coverage-guided run for `J37_FUZZ_SECONDS` (default 20) on a clang that has libFuzzer. Two mutators, one decoder: a machine without clang loses the search, not the gate |
| `osc` | `Source/Net/Osc.h`, `Source/Net/OscSurface.h`, `Source/OscBall.h` and `Source/DSP/ModalVoice.h`, as they ship | `#include`s the four headers with no JUCE on the include path at all - they name nothing of the toolkit, on purpose, so the codec, the ball and the voice can be checked without a plugin, a window or a host |
| `scale` | `Source/ScaleDegrees.h`, as it ships | exhaustively checks degree membership over positive and negative octaves, every note in all twelve keys and six modes, register clamping, and note/sector round trips |
| `scene_frame` | `Source/GUI/SceneFrame.h` and `Source/GUI/SceneLayout.h`, as they ship | `#include`s both headers with no JUCE, no GPU and no host: a frame is plain data and `isValid()` is arithmetic on it, so the boundary a native adapter receives is measured on every pull request rather than only where one is built |
| `scene_models` | `Source/GUI/SceneModelFormat.h` and `Source/GUI/SceneModelSlots.h`, as they ship | `#include`s both headers with no JUCE, no GPU and no host: a model file is bytes and `decodeSceneModel()` is arithmetic on them, and `encodeSceneModel()` is the other half of the same header, so the round trip is measured rather than described. The slot table is compiled beside it, because the triangle budget and the one slot with no procedural fallback are the part of the plan a table drifts away from silently |
| `uniforms` | `Source/GUI/SceneUniforms.h` - the draw-to-block mapping and the per-renderer upload cache, as they ship | `#include`s the shipping header with no JUCE, no sokol and no device: a draw becomes plain floats, and the cache is asked to take the same block twice, a changed one, one that follows a scene mark and one that follows a new program. The stage granularity, the byte comparison and the re-upload after `reset()` are checked here, because the sokol adapter that uses them cannot show any of it without a GPU |
| `reverb` | `DattorroRoom`, linked against the vendored `ThirdParty/dattorro-verb/verb.c` | `#include`s the shipping header against the DSP harness's `shim.h`, and compiles the library's own C source beside it: `verb.c` as C, the header as C++, which is also the only place the stage's `extern "C"` wrapping is measured |
| `unit` | Direct Catch2 tests for DSP building blocks, including `ThreeBandEq`, `StandardCompressor`, `TransientShaper`, `DelayTime`, `PitchCorrectionRule`, `AntiPhaseDetector`, `StereoWidth`, `TrackBleed`, `TapeCouplings`, `GlueOperatingPoints`, `MixCrossfader`, `TapeTransportFrame`, `TapeModulationDepth`, `TapeModulationFrame`, `TapeVoicing`, `StereoDelayFeedback`, `AmpVoicing`, `TapeSaturationDrive`, `HotPathMath`, `J37Math`, `TapeModulation`, `ModelTypeList`, `AutoGainCompensator`, `BlockRateCoefficients`, `NoisePrint`, `AutoTuneInputDelay`, `SampleSmoother`, `RateBridge`, `HarmonicAnalyser`, `TapeSmootherTargets`, `EngineSwitches`, `TapeTypeSwitch`, `TapeHeadPoles`, `VinylSetup`, `TapeOutputStage`, `EqSetup`, `FxTargets` and the `Oversampler` seam | `tests/unit/run.sh` compiles every `*_test.cpp` in the directory against shipping headers and links Catch2's amalgamated sources; JUCE math shims are included before headers that expect them. `oversampler_backend_test.cpp` reads the build switch, so the default run asserts the HIIR chain (the build default) and `J37_OVERSAMPLER=JUCE` runs it against the JUCE one |
| `linkline` | no C++ at all: `target_link_libraries(first ...)` in `CMakeLists.txt`, every `#include` under `Source/`, and the `J37_HAS_*` probes in `OptionalLibraries.h` | reads all three as text. A spelling table says how each target is named when the code uses it (`nlohmann_json` is `nlohmann/json.hpp`, `pocketfft` is `pocketfft_hdronly.h`, `chowdsp_simd` is included by chowdsp_math rather than by `Source/`), because a name match would call `rack_dsp` used on the strength of `PitchTracker.h` |
| `dsp/check_headers_juce.sh` | every header in `Source/DSP/`, against real JUCE | compiles each header's public surface; catches a header that only works under a harness shim |
| `editor/check_editor_juce.sh` | every translation unit the plugin builds, and every `Source/GUI/*.h` | compiles them against real JUCE; catches a moved block with a missing include |
| the seven Python checks | no C++ at all | read `Source/` and the build files as text and compare tables to the code |

## What each harness guarantees

| Harness | The claims it pins | Written for |
| --- | --- | --- |
| `dsp` (subfund) | the undertone series is generated at the octave below, does not run away, stays silent below its threshold, and the anti-phase guard engages | the subharmonic generator shipping silent and then shipping louder than the programme |
| `dsp` (tanh seam) | that the shaper's tanh is `std::tanh` bit for bit unless `J37_USE_SIMD_TANH` is thrown, that the flag WITHOUT xsimd on the include path renders the default curves byte for byte, and that the flag WITH xsimd really moves the rendered audio - by 1.19e-7 at worst, which is the accuracy the header quotes, and not by zero, which is what it used to do | a flag that switched a function nothing called, whose branch called `xsimd::tanh` on a float - and xsimd's scalar entry point is `using std::tanh;`, so the switch was a no-op that no build, test or CI job could notice. The three binaries are compared against each other because "the flag reaches the audio" is a claim about two builds rather than about one |
| `dsp` (noise print) | that 16-bit, 24-bit and 32-bit-float WAVs decode to the samples that were written; that a mono print is the same surface on both sides; that a float print outside [-1, 1) is left alone; that a 44.1 kHz print is converted to the engine's rate with the loop's seam wrapped; that an empty buffer, a truncated file, a NaN sample and a print over a minute are each REFUSED with a reason; and that a loaded print replaces the synthesised hiss rather than doubling it, while CLICKS keeps firing over it | a loop padded with zeros after a short read (a dropout once per repeat), a print silently clipped or normalised so two surfaces at different levels sound identical, and a rate conversion that clamps at the seam instead of wrapping - a click on every repeat. Built twice, because "this build has no decoder" is a branch a pruned `ThirdParty/` compiles and nothing else would read |
| `dsp` (loudness oracle) | the shipping `LoudnessMeter` and libebur128 - the reference implementation of BS.1770 - agree to within 0.25 LU on the SAME buffer, at twelve points: 1 kHz at -20, -3, -40 and -60 dBFS, 50 Hz, 100 Hz, 10 kHz and 15 kHz at -20, white noise at -20, and 1 kHz at 44.1, 96 and 192 kHz. The worst deviation is printed (%0.3f) so a drift toward the gate is visible before it fails | the only claim in this repository that no self-consistent implementation can make: that the K-weighting curve is BS.1770's rather than a plausible approximation of it. The two implementations differ by DESIGN on a signal that starts or stops - a one-pole decays where the reference's window ends - which is why every case is a three-second steady signal read at its last frame, and why the tolerance is a band rather than an equality |
| `dsp` (loudness) | calibration, linearity, rate independence, the 3.01 LU channel sum, the floor, that `prepare()` then `reset()` leaves the curve in place, and EBU Tech 3341's own three signals - 1 kHz stereo sine at -23, -33 and -36 dBFS reading -23.0, -33.0 and -36.0 LUFS within the standard's 0.1 LU. The curve behind those is cross-checked against libebur128 IN the tree, by `loudness_oracle_test.cpp` beside it: twelve steady signals from 50 Hz to 15 kHz, -3 to -60 dBFS and 44.1 to 192 kHz, requiring 0.25 LU and measuring 0.054 at worst (the meter sits 0.005 LU from the exact digital response where the reference sits 0.044 above it). That comparison used to be a sentence about a measurement made outside the repository; it is a binary in CI now | the K-weighting filter running on one pair of state variables for two channels, `reset()` zeroing the coefficients, and a meter that is self-consistent with a curve that is not BS.1770's - the standard's signals are the only numbers in the harness that were not derived from the code they check |
| `tooltip` | a hint is withheld for the full 350 ms after the pointer lands on a control, the clock restarts when it moves to the NEXT control (so the second hint waits exactly as long as the first), a repeated reading of the same control restarts nothing, and hovering off the panel counts as a change | a hint that appeared instantly when the pointer moved between two switches, because `juce::TooltipWindow` applies its delay only to the first tip and shows every later one as soon as the hovered component changes |
| `layout` | every knob's tile stands inside its page and above the member band; no two tiles overlap; the strip is centred; the disc is drawable at the 780 x 664 floor; the value text clears its field's wall; the painted disc is the solved disc; and the spectrum curve's level axis runs the right way up, is CLAMPED at both ends rather than rescaled, and keeps every point inside its cell at any box size | a layout drifting away from the paint routine, and a constructor phase that quietly never ran - plus a curve that draws smoothly, plausibly and upside down, which no screenshot review catches |
| `processor_profile` | that `oversampling` selects the factor the harness asked for, that the 8x block is measurable at all, and the timings themselves: 376 us (OFF) to 3 066 us (8x) per 512-sample block at 48 kHz, the filters 2.5 % of the 8x block, and 8x at 96 kHz at 57 % of one core. With HIIR present it also pins that the chain reports a finite, factor-following latency whose formula agrees with the measured phase delay to three decimals | the HIIR decision, which had been resting on the sentence "adopt it if the profile says the filters are the bottleneck" with no profile behind it - and then on a comparison that needed both chains in one binary rather than two runs |
| `layout` (render) | the header's state badge, measured on the pixels at 780 x 664, 1060 x 916 and 1440 x 1000, then at the 780 x 664 floor in EVERY palette of `ThemeChoice` (ivory, charcoal, metal, darkMetal, whiteMonster, user) and BOTH translations (en, uk - the longest caption, `СТЕРЕО / РЕАЛЬНИЙ ЧАС` at 132 px in an 84 px row), on the main page and on SETTINGS. The `user` palette is a TEST-OWNED one and the machine's theme, palette and window size are put back before the editor is destroyed: the palette a developer saved is their taste rather than the panel's geometry, and `~FirstAudioProcessorEditor` writes all three to the machine-wide preferences: the row around the caption contains the lamp and the glyphs and NOTHING else - every pixel that changes between two paints of the same frame, one with the caption collapsed, is inside the lamp or the glyphs, at zero tolerance, so no plate and no pill can hide in it - no glyph is clipped by its box, the lamp's bloom does not reach the first letter, the badge starts after LEVELS ON/OFF and ends inside the header, BYPASSED / DRY and STEREO / REAL TIME put the lamp on the same pixel and are measured from their own words, switching back restores the first box to the pixel, and SETTINGS keeps the badge - its row holds the badge and not the language selector, which now sits in the page's member band below it | the three reports the geometric harness could not have caught: a plate behind the words (a `raised.darker(0.16f)` rounded rectangle - 3057 stray pixels when this harness paints it back), a pill a third of the header wide (4177), and a caption squeezed into a box too narrow. Each is a NEGATIVE CONTROL that must fail its own claim, so a claim that stops being able to fail is itself a failure. The tightest row has its own control: a caption longer than the row can hold is refused there, because JUCE shrinks an over-long caption into the room it has instead of clipping it - so the measurement claim compares the box with the SAME width the panel derives from its own font, which is what makes it hold on Windows and on Linux |
| `state` | a written state reads back identical, an older state loads, an unknown key is ignored, and a missing parameter keeps its default | a bad pointer or an out-of-bounds read in the state path, which only ever shows up in someone's session |
| `processor_boundaries` (state/lifecycle) | non-default MIX and BYPASS survive a real processor state save/load and prepare/release/re-prepare at 48 and 96 kHz; restored BYPASS remains an exact pass-through | state restoration that looks right immediately after load but is lost, misapplied, or no longer effective after host lifecycle callbacks |
| `transport` | START starts, STOP arrives at rest, the power cut spins down, and `platter()` moves the way the engine's level and modulation assume | START doing nothing on a running machine, and STOP approaching rest without reaching it |
| `pitch` | the tracker finds notes, notes with harmonics, and notes in noise; silence yields no note; the shifter holds its ratios; and the corrector leaves a reading within ±10 cents exactly alone (ratio 1, bit for bit), pulls one outside it by the interval it is off, scales the pull with TUNE AMOUNT and never grips past a semitone | an out-of-range lag or a read past the delay line, and a corrector that "corrects" a performance that was already in tune - which is what removes the human character the control is meant to keep |
| `mix_crossfader` | MIX 0 % is exactly (dry 1, wet 0) and returns the dry input bit for bit; 100 % is the tape path (wet exactly 1, dry is cos(pi/2) in float, under 1e-7); dry^2 + wet^2 stays 1 across a 1000-step travel, one leg rising and the other falling with no step over 0.0016; an uncorrelated pair is held within 0.5 dB across the travel while a correlated one is +3 dB at the midpoint, which is measured rather than hidden; a gate at 0.5 halves BOTH legs and a closed one empties them, so STOP at MIX 0 % is silence and not the input; and a position outside 0 .. 1 - NaN included - clamps exactly as `juce::jlimit` answered | a crossfade whose ends are not the two signals, one that dips in the middle (the linear law this shape replaced), a stopped machine that still passes the dry leg - the reported STOP fault - and a NaN position reaching cos/sin instead of clamping |
| `limiter` | a programme below the ceiling - and one sitting exactly on it - is multiplied by exactly 1.0f for two seconds, bit for bit; a step 6 dB over the ceiling is caught within 6 ms and held there, with the settled gain equal to ceiling / peak; both sides of a frame get the one gain, so a loud left channel does not shift the image; 10 ms of quiet after a burst moves the gain by well under a percent, under a quarter of the correction is paid back after 60 ms, just under half after 120 ms and most of it after 240 ms; and the catch takes the same number of milliseconds at 44.1, 48, 96 and 192 kHz | a limiter that colours a signal that was already safe, one that catches too late and lets the clipper distort what it should have protected, one that pumps between notes, and a coefficient pair that quietly stops following the rate - none of them audible as anything but "the plugin sounds worse" |
| `gain` | a programme that lost nothing is multiplied by exactly 1.0f for two seconds; a -6 dB programme returns to its input level within 0.05 dB and the correction never overshoots it; a programme 6 dB above the reference is left exactly alone; a -30 dB loss is restored by 12 dB and not a decimal more; 450 ms is one time constant at both 48 kHz and 96 kHz, to within 0.01 dB of each other; a silent frame returns unity and holds the correction rather than driving it; and a 10 ms dip moves it by a seventh of what a 450 ms window would take | a compensator that is a boost stage when the programme is already loud, one that slowly rides to its +12 dB limit while STOP makes the output silent, and one that chases transients - three failures that are inaudible until the level has already drifted |
| `phase` | the three Linkwitz-Riley bands sum back to a flat magnitude (within 0.1 dB across 30 Hz to 15 kHz) and each path is -6 dB at its own crossover; a correlated frame at full engagement comes back bit for bit; an inverted LOW band loses its side by 40 dB while the high band, which was healthy but wide, keeps its own within 0.03 dB; the recovered low band is folded into MID rather than faded away; and when the fault ends the rotation unwinds until the pair is whole again | a single-band guard rotating the whole frame by the low band's reading, which flattens the bands that were fine to fix the one that was not - and the two things a guard must never do: change a mix with no problem, or leave a rotation latched after the fault is gone |
| `neural` (rate) | the bridge carries signal between the engine's rate and a model's, at the rate pairs the engine can produce | the stage running a model at the engine's rate while the model carries its trained rate |
| `neural` (stage) | the guarded half of `NeuralStage` - everything inside `#if J37_HAS_RTNEURAL` - compiles and runs | a branch no harness had ever compiled |
| `neural` (fixtures) | that `lstm_small.nam` and `wavenet_small.nam` parse as the architecture they declare, that their flat weights array matches the LENGTH the config's layout implies (computed, not remembered), that the trailing WaveNet weight IS the config's `head_scale`; that the shipping stage BUILDS the LSTM fixture and reproduces NAM Core's own output for a fixed 64-frame input to 1.19e-7 at frames [32, 48); that NAM Core's own LSTM, driven directly, agrees with the RTNeural converter to 5.96e-8 on the same fixture; that the WaveNet fixture renders the same window to 9.31e-10 through a reference evaluator validated against NAM Core AND to 2.79e-8 through the shipping stage, which is NAM Core behind the rate bridge; that every rendered sample is finite and bounded; that clearing either model returns the stage to the bit-exact pass-through; and that a build WITHOUT NAM Core still refuses WaveNet and says so | the NAM backend gate: a hand-authored fixture whose weights array is the wrong length, an LSTM whose converter drifts from the reference player's arithmetic, two engines that disagree, and a WaveNet file nobody has ever rendered - each of which fails quietly inside a model that loads. The pair of binaries is what keeps both the with-backend and without-backend branches compiled |
| `pitch` (corrector) | the stage the two halves above drive, in whichever engine the build selected: with the granular shifter the corrector reports no lookahead of its own (the autotune control's 32 ms alignment delay is reported separately) and a tone is moved to within a couple of cents at every ratio; with the vocoder, the pitch moves within its own few percent (printed per ratio) and NEVER by the resampling the other engine implies - 100 ms of note comes back 103 ms at ratio 1.0293, where a resampler answers 97 - the level is kept, and an impulse arrives exactly `latencyFrames()` later, which is the number the plugin adds to its reported latency. That last one is what keeps a corrected session's other tracks in place. Through the real processBlock, a +-30 cent 5.5 Hz vibrato goes from 61.7 cents peak to peak at 44.1 kHz (no correction at all) and 45.4 at 48 kHz to 35.6, 18.7 and 19.3 at 44.1, 48 and 88.2 kHz (and 17.0 and 23.1 at 96 and 192 kHz), once the tracker's window and refresh became SECONDS rather than the 512 and 256 frames that are 42.7 and 21.3 ms only at the 12 kHz target; the two rates whose analysis rate is not 12 kHz were the two that read worst, and 44.1 kHz is still the worst of the five for a pure sine, which is not yet attributed. The same control chain is driven on a +-30 cent vibrato: with `AutoTuneInputDelay` in front of the shifter it comes out 50 cents peak to peak at 5.5 Hz against 94 without it, a harmonic-rich vibrato improves by the same 20%-plus at 48 and 96 kHz, and the delay is pinned to the tracker's window in analysis frames at every engine rate and oversampling factor from 44.1 kHz to 192 kHz x8 (470 at 44.1 kHz, 512 at 12 kHz, 538 at 88.2 kHz; 2048 engine frames at 48 kHz, 3584 at 44.1 kHz x2, 16384 at 768 kHz, 65536 at 1.536 MHz), and to the lag the detector actually has - measured on a 5.5 Hz vibrato, 41.5 ms at 44.1 kHz and 41.0 at 48/88.2/96/192 against the 42.7 ms the window gives and a 0.5 * (window + refresh) formula's 34.8 and 32.0, which is the defect the short alignment delay was, on a harmonic-rich vibrato too, while a static note and a glissando are unchanged. The same harness carries an alignment ring across a factor change - the primed history must be the tone delayed by the new length, not the window of zeros that muted the stage - and drives the granular shifter at every engine rate with a 440 Hz grain past the old 1024-frame cap (3491 frames at 1.536 MHz) | a corrector whose engine is swapped without anyone knowing what it costs: the two engines differ by 25 ms of lookahead and by up to 32 cents of pitch accuracy on a stationary tone (8 at the top of the range), and both numbers are printed by the run rather than described; a corrector that MAGNIFIES the vibrato it is meant to correct - a 60-cent input coming out 94 cents peak to peak at 5.5 Hz, and 101 at 8 Hz - which the alignment delay brings back to 50 and 64 |
| `unit` (`ThreeBandEq`) | at neutral settings the stage is an identity to within a float step and both filters are real bypasses at their off ends; the pole count is the slope divided by six, clamped to the eight-pole array; Q is held between 0.5 and 1.5; the high-pass removes DC while the low-pass keeps it; LOW and HIGH each move their own end of the spectrum and leave the other, and MID moves its own band without dragging the ends with it (measured and bounded: about 1.09x at 50 Hz and 1.15x at 10 kHz alongside 1.9x on the bell, for MID at +6 dB) | a "neutral" EQ that is actually a very gentle filter, an order control that quietly picks a different slope, and the wrong band taking a shelf's gain. It also records where the header's wording is stronger than the arithmetic: the three bands are a SUM of one-pole splits, so transparency is exact for a fresh instance on most values and one float step off on others (0.1 comes back 0.099999994) - a float step, never a filter, and the test says which is which |
| `unit` (`StandardCompressor`) | unity under the threshold; the ratio's slope above the knee, as 10 dB more in and 10/ratio dB more out; a knee that blends rather than steps, checked as three 4 dB steps up the curve; MAKEUP exactly on the label; a ratio below 1:1 behaving as 1:1 rather than as a gate; RELEASE recovering to unity instead of parking; and finite output at the parameter extremes, including a sample rate of zero. The slope is measured as a DIFFERENCE because the detector reads a sine about 1.6 dB high - a property of asymmetric ballistics that the suite pins rather than assumes | the two places this stage's maths divides by something - the ratio guard and the knee - and a gain that stays where a loud passage left it instead of recovering |
| `unit` (`TransientShaper`) | 0/0 returns the input bit for bit; ATTACK moves the leading edge and leaves the tail where it was; SUSTAIN lifts the tail at +1 and shortens it at -1 - the sign the header spends its longest paragraph justifying - and leaves the edge alone; the applied gain stays inside a quarter and four; and a signal arriving into an envelope that has only ever seen silence produces no NaN. The signal is a PLUCKED note rather than a step, because a step's tail is exactly zero and cannot show what SUSTAIN does | the inverted SUSTAIN sign, which sounds like a working control until it is measured, and a normalisation that divides by an empty envelope |
| `spectrum` | the transform is calibrated (a full-scale tone on a bin centre reads 0 dBFS), linear, low between bins only as far as a Hann window's own 1.42 dB scalloping loss allows, band-ordered, and floored on silence; and that a build WITHOUT pocketfft still compiles, stays unready and reports the floor | a curve that reads high or draws the wrong band, which looks entirely plausible on a panel - and the absent-library half of a header, which nothing else here compiles |
| `scene_frame` | a valid frame - shared mesh array, identity matrices, finite colours - is accepted; a zero-sized frame, a null mesh array, an index past the mesh, a triangle with two indices, a NaN vertex normal, an infinite model entry, a NaN base colour or an infinite per-draw highlight is refused; and the layout constants the builder reads are internally consistent (`controlBankCount` matches the placements, the pack fractions increase) | the boundary is the one place a frame can be structurally wrong without any backend noticing: a null share segfaults inside an adapter, an index past the mesh reads whatever follows it, and a NaN reaches a shader uniform as undefined behaviour - none of them visible in a screenshot |
| `scene_models` | a mesh written by `encodeSceneModel()` reads back identical - vertices, normals, indices, counts, bounds, material; and every way a model can be wrong is refused by name and leaves the caller's mesh EMPTY: shorter than the header, a foreign magic, an unknown version, no vertices, a vertex or index count outside the budget, an index count that is not whole triangles, a length that does not match the header (short and with trailing slack), a NaN position or normal, bounds in the wrong units or the wrong way round, an index past the vertex list, a triangle that repeats a vertex. The writer refuses what the reader would refuse, and the six slots hold: unique `model_` symbols, positive budgets summing to 6 500 triangles, and exactly one slot still marked `planned` | the boundary between a file and a vertex buffer, where a count taken from a header is an allocation and an index is a read: nothing there is visible in a screenshot, and a refusal that leaves half a model behind draws the other half |
| `reverb` | at MIX 0 the frame comes back bit for bit, at the tank's own rate and at a converted one; SIZE lengthens the tail, and the same SIZE decays for the same number of SECONDS at 44.1, 48 and 96 kHz (1.21 / 1.18 / 1.20 s at 0.5); at 48 kHz the stage is the library's own path with one sample of latency, and off that rate it costs only the conversion's read-ahead; the two sides of the tail are decorrelated (correlation -0.01, side-to-mid energy 1.02) and a mono bus is fed the pair summed rather than one side; MIX 1 puts the wet pair within 6 dB of the dry programme; and the tail decays away (to -340 dB after 12 s) without a NaN or an infinity anywhere | a reverb is the one stage whose delay lengths are SAMPLE COUNTS, so run at 96 kHz its tail is half as long as at 48 - the property no listening test catches by ear and no source reading catches at all. Also the two things a room must never do: leave a trace at MIX 0, and ring on after its tank has lost its energy |
| `fuzz` | that every input the sweep can reach leaves the decoder inside its contract: a REFUSAL names its reason (an empty string is a panel printing `INVALID PRINT ()`), reports no frames and leaves the caller's print untouched, so a failed load cannot half-replace the loop that is playing; an ACCEPTANCE is playable - a non-zero length, both channels at least that long, a positive rate, and every sample finite; and the same bytes decode to the same print twice. 1541 inputs on the sweep: 867 decoded, 674 refused across 6 refusal branches, none of them a violation | a decoder that returns "ok" and then a NaN, a refusal that half-fills the print so the previous loop is destroyed by a file that did not load, an out-of-bounds read on a truncated header (ASan), an uninitialised or overflowing field (UBSan) - and the class of input nobody writes by hand, which is what a fuzzer is for |
| `osc` | the wire format itself, in both directions: an eight-byte message with no arguments is the bytes OSC fixes; the address, the `,f` type tag string and IEEE-754 big-endian `0.25f` land where a client puts them; a five-character string occupies eight padded bytes; a hand-built client packet (not one this encoder produced) decodes to `/gain` and 0.5f; int32, float and string survive a round trip including negatives and multi-word text; a bundle of three decodes in the sender's order; and the refusals - a packet that is not a whole number of four-byte words, an unterminated string, a type tag promising an argument the packet does not hold, a missing type tag, an unsupported tag, a bundle handed to `decode()`, a bundle element longer than the packet it sits in, an address with a reserved character. On the surface: an exact address routes to its slot, values above 1 and below 0 CLAMP rather than refuse, NaN and a second argument and an int32 and a string are refused rather than guessed, a pattern address is refused rather than expanded, feedback round-trips through the codec, and the engineering value maps the parameter's own range. The ring's ball shares the harness because it is the other JUCE-free piece: two minutes of 60 Hz steps stay finite and inside the unit circle, the impacts visit most of a 21-sector ring at different speeds, the gain curve is bounded and monotonic, the contact mapping is pinned at top/right/bottom/left for even and odd counts, the same state and elapsed time produce the same ball, a NaN position or rotation is reset, and a clamped high-speed ball stays inside the ring. The modal voice is driven for a second at 48 kHz and a high note at 32 kHz: its output is finite, the strike is audible, the modes decay, a quarter-gain strike is quieter than a full one, and reset leaves no tail | a codec that only agrees with its own encoder - which round-trips perfectly and talks to nobody - and a decoder that trusts a length out of a packet. The codec and surface halves are STAGED: the plugin compiles the headers and constructs neither, so this harness is the only thing standing between the staged code and the day a socket is opened on it. The ball half guards the other invisible property: the same fixed step has to be what the editor and the engine both run, or the note changes character when the window closes. The voice half guards the audio thread's path: a resonator bank that rings forever, aliases at a low rate or forgets to reset would be heard, not caught by a compile |
| `presets` | the preset names match the table, every sound-bearing parameter has a column, every preset sets the same columns, and the counts agree with `ParameterTable.cpp` | the preset box listing 20 names for a 26-row table, 15 sound-bearing parameters silently keeping the session's value, and one preset omitting a key the other 34 set - which loads the same way, as a key that keeps the session's value |
| `check_ranges` | every value in every preset sits inside its parameter's own range and on its step, with the ranges read out of the shipping `createParameterLayout()` rather than restated: a choice is an index the list holds and a switch is 0 or 1. 4865 values across 35 presets | a value the parameter clamps - a blend weight stored to four places against a 0.001 step, or a `0 Hz` echo low-cut where the row starts at 20 - each of which loads as a different sound than the file describes, silently, because a clamp is not an error. It found three on its first run, all in MINIMUM |
| `theme` | every widget the panel owns is re-inked when the theme changes | a control keeping the ivory panel's ink on charcoal, or falling back to the Look and Feel's own dark scheme |
| `translations` | no dead keys, every lookup present in every language, no ambiguous or empty entry | 17 Ukrainian entries keyed to sentences the plugin no longer said |
| `linkline` | every library on the plugin's link line is named by an include under `Source/` (or is a transitive dependency named as one), every library the code includes is on the link line, and every `J37_HAS_*` probe is read outside the header that decides it - with no exceptions left, since the GPLv3 module that owned the last one came off the link line | eighteen linked libraries the code never named: four alternative FFTs against the one pocketfft the analyser calls, a second decoder stack, a GUI toolkit, a socket library, two rival pitch detectors, a reverb and an LGPL time stretcher - plus xsimd's probe, read only by a branch no build compiled |
| `check_render_backend` | that the two whole-library graphics layers (`SOKOL`, `BGFX`) are values `J37_RENDER_BACKEND` accepts AND adapters `createNativeRenderer` reaches, that the sokol implementation stays in a JUCE-free translation unit, that bgfx presents into a child surface rather than the host's window, that the platform adapters keep their resource and lifecycle rules, and that no native selection is advertised as drawing the scene | a backend a build can select but nothing implements, a sokol implementation that includes JuceHeader.h and loses the GL names to `namespace juce::gl`, and a bgfx surface created on the host's own peer - which paints over the host's UI |
| `check_headers_juce` | each `Source/DSP/*.h` compiles against real JUCE, alone | a header that compiles under the harness shim and not in the plugin |
| `check_editor_juce` | each translation unit and each `Source/GUI/*.h` compiles against real JUCE | a moved block whose new file forgot an include; it caught three faults on its first run |
| `check_parameters` | that the table and the code that reads it agree, both ways: every registered id is fetched with `getRawParameterValue` or looked up with `getParameter`, every name read is registered, and every handle fetched is read again somewhere | a knob that changes nothing - a mistyped id reaches nothing silently (`getRawParameterValue` returns nullptr and every call site is `if (x != nullptr)`), and a registered parameter nothing reads is a row in the host's list that consumes nothing |
| `check_shaders` | that both GLSL sources are still runs of one literal per line, that `TAPE_SCENE_HIGHP` is still defined, and that the uniforms the shaders declare are exactly the ones `TapeScene.cpp` sets | the `"the lit arc"` line of `TapeSceneShaders.h`, where a paste left a bare quote behind - the literal closed early and the rest of the line became a C++ comment, which compiles; and a `setUniform` name the linked program does not declare, which is a silent no-op that leaves the visual that depends on it at zero |
| `check_definitions` | that every `J37_*` macro the build hands the compiler is read by a preprocessor branch under `Source/`; and that the IPP switch is the one JUCE's own FFT engine is gated on, is still thrown, and that the `JUCE_DSP_USE_INTEL_IPP` spelling which does not exist in JUCE 9.0.5 stays out of the build | `J37_HAVE_IPP` and `J37_HAVE_VDSP`, defined for the plugin by `cmake/J37VendorLibraries.cmake` and read by no file under `Source/` - two claims about the build that nothing checked, beside an IPP install that was discovered, linked and accelerated nothing. The JUCE half of the check needs the submodule and says so when it is not there |

## What the suite does **not** cover

Listed here rather than left to be discovered:

- **`processBlock`'s boundaries and state across lifecycle changes.** `j37_processor_boundary_tests` calls the real
  processor with zero-, one-, and prime-sized blocks, checks finite output and
  guard samples around the buffers, changes the sample rate between blocks, and
  prepares then releases an instance that never processes audio. It also saves
  non-default MIX and BYPASS values, restores them into a fresh processor, and
  verifies the parameters survive prepare/release/re-prepare and that restored
  BYPASS still passes samples through unchanged at both sample rates.
- **The rendering backends.** `Source/GUI/NativeRenderer_{D3D11,D3D12,Vulkan,Metal}`
  are compiled by the platform builds and checked by nothing else. The Metal
  adapter's display-scale handling is the one part of it a Linux machine cannot
  even read: it is Objective-C against AppKit.
- **The GLSL as GLSL.** `check_shaders` proves the sources are intact and that the
  renderer and the shader agree on every uniform's NAME; it does not compile them.
  A dialect mistake - a construct a driver rejects - is still found by a driver and
  by nothing here. `glslangValidator` (glslang-tools) would close that, and it is
  the one addition worth making to this suite that needs a tool outside it.
- **What the plugin will load on.** The macOS workflow reads the built binaries'
  `minos` and checks each bundle's signature - but those run on GitHub's runner,
  not here, and none of them is a DAW. Nothing in CI loads the macOS plug-in in a
  host: Apple's `auval` validates an AU component, and that format is no longer
  built.
- **Anything that needs a host.** Whether a VST3 loads, whether the editor opens,
  whether a real session recalls - that is what the platform build jobs and a
  human are for.
- **The sound.** No harness compares a rendered buffer to a reference: the claims
  are all local properties (a level, a ratio, a monotonicity), never "this is the
  tone we shipped in 1.2".
- **Translation coverage.** The check proves every existing key is live; it says
  nothing about how much of the panel is translated.

## How the extraction works

Three harnesses cannot include the plugin's own translation units, because those
need JUCE. They read `Source/` as **text** at build time instead:

| Extractor | Cuts | Its guard rails |
| --- | --- | --- |
| `tests/dsp/extract.py` | the inline shapers and the reduced signal path replica | reads `Source/` as one text across every file the processor is split into, so a fact that moves is found where it went, and a fact that lands in two files stops the harness |
| `tests/state/extract.py` | the parameter table and the state format | looks each model list up in a short list of headers rather than assuming it lives in `PluginProcessor.h` |
| `tests/transport/extract.py` | the two flags the rig is driven by | names the file it searched in every failure message |

The rule they all follow: **a check that reads code as text must say which file
it read**, so that a move produces a failure that points at the move instead of a
mystery. When a stage moves into `Source/DSP/`, the extractor's entry for it is
deleted and the harness `#include`s the header - the direction of travel the
whole suite is built on, and the reason `Source/DSP/` is 26 headers today.
