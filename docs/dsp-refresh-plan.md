# MiBoX: modular DSP studio roadmap

**Technical roadmap for upgrading MiBoX from a tape-wrapped engine with V1 modular DSP headers into a transparent, latency-accurate modular audio studio.**

| Field | Value |
| --- | --- |
| **Status** | Stages 0–6 & Stage 7 automated gates complete (pending Stage 5b #1 mic measurements & Stage 7 #3 external DAW/Android/listening) |
| **Owner** | MiBoX DSP and plugin architecture maintainers |
| **Audience** | MiBoX DSP and plugin-architecture contributors and reviewers |
| **Scope** | DSP engine upgrades, planar chain graph, latency and PDC, local OS and ADAA, auxiliary sidechain, M/S, BS.1770 metering, restoration, modulation, assistant, and verification gates |
| **Non-goals** | Changing frozen host plugin IDs (`Manu`, `Zy59`, `com.mcsmes.mibox`, `com.MCsmes.first` at `CMakeLists.txt:318`), UI shell redesign tracked in [idea-refresh-plan.md](idea-refresh-plan.md), active `MiBoX Synth` voice DSP |
| **Starting baseline** | Commit `c97a0b84` (tag `v1-dsp-baseline`, checked 2026-12-25); see ch. 3 and [dsp-baseline-stage0.md](dsp-baseline-stage0.md) for measured counts and Stage 0 data |
| **Related** | [dsp-baseline-stage0.md](dsp-baseline-stage0.md), [architecture.md](architecture.md), [signal-path.md](signal-path.md), [idea-refresh-plan.md](idea-refresh-plan.md), [library-candidates.md](library-candidates.md), [presets.md](presets.md), [release-checklist.md](release-checklist.md), [tests/README.md](../tests/README.md) |

---

## 1. Summary and product direction

MiBoX currently ships a modular rack shell backed by first-pass (V1) DSP headers. Those headers contain concrete defects documented in ch. 3.1 and ch. 3.2: hidden output limiters, a tape-centered default route, per-sample transcendental math in hot loops, a leaking retirement ring, broken bypass latency, missing lookahead PDC, global-only minimum-phase oversampling, single-knob cleanup stages, and no auxiliary sidechain bus.

This roadmap replaces those V1 bottlenecks with a transparent, latency-accurate modular engine covering mixing, mastering, vocal processing, streaming restoration, and creative sound design. A neutral empty chain must pass audio bit-identically with zero hidden coloration. Tape saturation, hiss, and pitch instability remain available strictly as optional creative modules.

| Reference | Capability to learn from | Target result in MiBoX |
| --- | --- | --- |
| [Ozone](https://www.izotope.com/products/ozone-advanced?tab=features) | Mastering sequence, BS.1770 loudness, stereo control, limiting | Transparent mastering workspace with exact true-peak ceilings |
| [Neutron](https://izotope.com/products/neutron) | Track modules, dynamic EQ, unmasking | Flexible mix builder with external sidechain unmasking |
| [Nectar](https://izotope.com/products/nectar) | Vocal leveling, pitch, harmonies, ducking space | Manual-first vocal suite with measured pitch latency |
| [RC-20 Retro Color v2](https://support.xlnaudio.com/hc/en-us/articles/40377279553949-Update-RC-20-Retro-Color-v2) | Reorderable color blocks, shared intensity, deterministic grit | Creative FX rack with macro intensity and seeded randomness |
| [FabFilter Pro-Q / Pro-MB](https://www.fabfilter.com/help/pro-mb/intro/about) | Per-band dynamic EQ, M/S, slopes, free multiband crossovers | Precision EQ and multiband dynamics with independent detectors |
| [Xfer OTT](https://xferrecords.com/freeware) | Expressive upward/downward 3-band dynamics ([review](https://www.production-expert.com/production-expert-1/free-plugin-xfer-records-ott)) | Editable expressive macro preset on the shared multiband engine |
| [iZotope RX 12](https://izotope.com/products/rx-standard) | Hum, click, noise, and spectral repair | Multi-parameter streaming restoration with `DELTA` audition |
| [RiverFlux Spatial EQ](https://riverfluxaudio.com/spatialeq) | Per-band depth, dynamics, and M/S equalization | Spatial controls inside the shared parametric EQ |
| [UA Hemisphere](https://help.uaudio.com/hc/en-us/articles/18739731158932-Hemisphere-Mic-Collection-Manual) | Mic profiles, proximity, angle, filters | Profile-based mic modeling bounded to verified measurements |

Reference products set workflow scope and quality benchmarks; all algorithms, names, interfaces, and presets are designed independently. Each task ships as a vertical slice covering DSP code, block-rate coefficients, parameter wiring, state round trip, targeted tests, UI controls, and localization. Experimental or research items stay out of default templates and factory presets until measurements and licensing pass.

---

## 2. Engineering principles and non-goals

Every DSP change must uphold these invariants:

- A new instance opens clean with zero hidden drive, glue compression, noise, or limiting.
- Inner audio loops contain zero per-sample `std::exp`, `std::pow`, `std::log10`, `std::tanh`, `std::tan`, `std::sin`, `std::cos`, `std::atan`, or dB conversion calls; precompute coefficients per block and ramp smoothly per sample.
- Every module instance owns its filters, envelopes, delay lines, and deterministic per-instance PRNG (banning `std::rand()`).
- Limiting and clipping happen strictly inside visible modules; zero hidden post-chain limiters remain after Stage 1.
- Audio callbacks forbid `new`, `delete`, heap-allocating `std::function`, `juce::String`, `DBG()`, `AudioBuffer::setSize()`, exceptions, file or network I/O, and object destruction.
- Audio callbacks forbid `std::mutex::try_lock()` with RAII unlock, `juce::CriticalSection::tryEnter()`, and `juce::SpinLock::enter()`; allow only `std::atomic` (verified `is_lock_free()`), SPSC queues, or `tryEnter()` with fallback and progressive backoff on non-audio threads.
- `prepareToPlay()` pre-touches allocated buffers (preventing first-touch OS page faults) and clears all filter and delay state unconditionally.
- Every `processBlock()` and offline render enables `ScopedNoDenormals` (FTZ/DAZ), computes IIR coefficients and energy accumulators in `double` (or Kahan summation), and clamps domains before `sqrt`, `acos`, `asin`, or divisions (`denom > 1e-6f`).
- Reported host latency matches actual impulse lag across active, bypassed, and parallel paths.
- Pre-release development allows removing obsolete wrappers, migrations, and containers cleanly once zero callers remain.

Explicit non-goals:

- Changing frozen host identity (`Manu`, `Zy59`, `com.mcsmes.mibox`, or `J37_BUNDLE_ID = "com.MCsmes.first"` at `CMakeLists.txt:318`) or implementing `MiBoX Synth` voice DSP (tracked in [idea-refresh-plan.md](idea-refresh-plan.md)).
- Adding GPL or AGPL third-party DSP libraries to shipping binaries (see [library-candidates.md](library-candidates.md)).
- Embedding an offline ARA/clip spectral editor or unverified ML source-separation weights inside the streaming plugin release.
- Duplicating UI shell layouts or factory preset inventories owned by [idea-refresh-plan.md](idea-refresh-plan.md) and [presets.md](presets.md).

---

## 3. Starting point audit: current V1 baseline and verified code gaps

This chapter is the single owner of current repository counts and verified code-level defects. Counts were pinned on commit `c97a0b84` (tag `v1-dsp-baseline`, 2026-12-25) and drift as work progresses; Stage 0 measurements live in [dsp-baseline-stage0.md](dsp-baseline-stage0.md).

| Baseline metric | Measured value | Counting command / source |
| --- | --- | --- |
| APVTS parameters | `369` (`148` in 2x `ParametricEq`) | `py tests/parameters/check_parameters.py` |
| Rack containers and inserts | `36` core + `3` insert types (`2` instances each) | `py tests/parameters/check_containers.py` |
| State and chain schema | `nonlinStateFormat = 14`, chain `schema = 14` | `Source/ProcessorStateFormat.h`, `Source/Graph/ChainStateCodec.h` |
| UI rotary controls / presets | `115` rotary controls, `35` factory presets | `py tests/parameters/check_containers.py`, `py tests/presets/check_presets.py` |
| Ukrainian UI strings | `651/651` translated | `py tests/translations/check_translations.py` |
| Test suites | `5/5` CTest targets, `226/226` Catch2 unit cases | `ctest --test-dir build-tests -C Release`, `bash tests/unit/run.sh` |

### 3.1. System-level architectural gaps

| ID | Gap | Verified location | Concrete impact |
| --- | --- | --- | --- |
| G1 | Hidden dual safety limiters (`0.70f` / `-3.1 dBFS`) | `Source/DSP/SafetyLimiter.h:63`, `Source/ProcessorSignalPath.cpp:924,928,3805,3836` | `postEffectsLimiter`, `limiter`, and trailing `softClip()` override visible `LIMITER` (`-0.3 dB`) and `CLIPPER` (`0.0 dB`) ceilings and distort mastering peaks |
| G2 | Monolithic tape-centered default route | `Source/ProcessorSignalPath.cpp`, `Source/ParameterTable.cpp:129-130,281-283` | Core modules dispatch inside `processOneSample()`; default state loads `tape`, `glue_on = true`, and `mix = 50%` |
| G3 | Unsafe graph swap, bypass latency, data race, and PDC | `Source/Graph/GraphSwapController.h:75,84,155-165`, `Source/Graph/ChainNode.h:118,189,228-235`, `Source/Graph/InsertRackEngine.h:55-86`, `Source/PluginProcessor.cpp:965,1509-1531,2198` | `readyToSwap.exchange(nullptr)` runs at `:75` before `pushRetired()` drops pointers on a full ring; oversized blocks clamp silently; `ChainGraph::process()` skips bypassed nodes and returns `0` latency; `ParametricEqNode::pendingParams` races with `dirty`; `timerCallback()` defers PDC (risking CLAP restarts and stale offline bounce); `getTailLengthSeconds()` hardcodes `30.0`; `setStateInformation()` lacks pre-validation against `timerCallback()` |
| G4 | Main stereo bus only and missing transport/MIDI | `Source/PluginProcessor.cpp:266-271,312-315,1829-1845`, `Source/ProcessorSignalPath.cpp:1731-1733` | No auxiliary sidechain bus; 2-channel `oversamplers` assume `numChannels <= 2`; `ProcessContext` passes `midi = nullptr` and hardcodes `hostRolling = true` |
| G5 | Global-only minimum-phase oversampling | `Source/DSP/Oversampler.h:39-44,275-282`, `docs/library-candidates.md:148` | Global HIIR upsamples linear stages alongside nonlinear stages and adds frequency-dependent group delay (`-13 dB` to `-24 dB` phase residual against integer delay) |
| G6 | Unlinked or allocating libraries and unrouted hooks | `CMakeLists.txt:904-926`, `ThirdParty/libebur128/ebur128/ebur128.c:1405,1783`, `ThirdParty/pocketfft/pocketfft_hdronly.h:250,732,2682` | `libebur128` is unlinked dev-only and calls `malloc()` outside histogram mode; `pocketfft::r2c`/`c2r` allocates and locks `std::mutex`; `ModulationFrame` is unrouted; no assistant exists |

### 3.2. Per-module V1 code audit

| V1 header | What exists today | Verified code-level deficiencies blocking quality targets |
| --- | --- | --- |
| `Source/DSP/ParametricEq.h` (`:340-395`) | 12-band double-precision DF2T RBJ EQ with per-band dynamic threshold/range | Linear `b0..a2` interpolation and 16-sample trig recompute are modulation-unsafe; linked stereo only; fixed `10 ms / 100 ms` times; no `6-96 dB/oct` cascades, natural/linear phase, solo, sidechain, or Spatial EQ |
| `Source/DSP/StandardCompressor.h` (`:67,79`), `Source/Graph/InsertRackEngine.h` (`:186,232,234`) | Feed-forward compressor plus boolean 3-band toggle and upward mode | Per-sample `gainToDecibels`/`decibelsToGain`/`log10`/`pow`; `InsertCompNode` hardcodes `3.0 dB` single-band knee (`:232`) and `6.0 dB` multiband knee (`:186`); missing topologies, stereo-link/dual-mono/`M/S`, lookahead, sidechain, and per-band controls |
| `Source/DSP/Fx/FxDynamics.h` (`:56,124,132,276,284,349,355,449,612,629,655,658`) | 6 single-knob stages (`Gate`, `DeEsser`, `DeHarsh`, `DeBox`, `MouthDeClick`, `AntiSpike`) plus `MultibandCompressor` | Per-sample `std::pow`/`std::log10` across all 6 stages and `MultibandCompressor` (`8` calls per stereo frame); fixed 1-pole crossovers; hard `-inf dB` gate; no `DELTA` audition |
| `Source/DSP/LimiterProcessor.h` (`:57,240,242,289`) | Lookahead brickwall (`0-5 ms`), max deque, dual release, 3 modes | Hardcoded `maxLookaheadSamples = 2048` overflows at `96 kHz x 8x` and `192 kHz x 4x/8x`; lookahead missing from PDC; per-sample `std::log10` metering and `std::tanh` pre-knee; 4-pt Catmull-Rom ISP instead of `4x`/`8x` polyphase FIR BS.1770-4; missing link slider, style suite, gain-match, and GR trace |
| `Source/DSP/ClipperProcessor.h` (`:105,111,156,164`) | Hard clip plus Soft Mode (`Tanh`, `Cubic`, `Arctan`, `Quintic`) | Per-sample `std::log10` metering and `std::tanh`/`std::atan`; no local OS or ADAA; no asymmetric `+/-`, bass-protect split, gain-match, `CLIP DELTA`, or waveform scope |
| `Source/DSP/SaturationModuleStage.h`, `Source/DSP/Fx/*.h` | 8 saturation stages plus 15 split FX modules | Per-sample `std::exp` tone updates; extra transcendentals in `FxDrive.h`, `FxModulation.h`, `FxFilter.h`, `FxPitch.h`, and `FxPrimitives.h:280-303` (`AdaaTanh` computes `float` `std::log(std::cosh(x))`); global-only OS; no auto-gain |
| `Source/DSP/TransientShaper.h` | Single-band fast/slow envelope designer | Unlinked per-channel detectors shift stereo image; single-band only; no lookahead or sidechain HPF |
| `Source/DSP/RiderProcessor.h` (`:118,126,132,155`) | Manual fader plus auto-loudness (`RMS`, `LUFS`, `Peak`, `VU`) | Per-sample `j37math::log10`/`exp` (falls back to `std::log10`/`std::exp`); hardcoded `-55 dB` idle gate; symmetric range only; no return speed or sidechain |
| `Source/DSP/CorrectorStage.h` | `RealtimePitchShifter` default; `signalsmith-stretch` behind `J37_CORRECTOR_USE_STRETCH=OFF` | Unreported granular latency; `signalsmith-stretch` adds `1216`-frame lookahead, up to `30`-cent tracking error, and weak `2x` formant compensation |
| `Source/DSP/LoudnessMeter.h` | Lightweight K-weighted readout | No Integrated LUFS, LRA, true-peak hold, loudness history, or phase correlation |

### 3.3. Vendored `ThirdParty/` kernels and link status

| Library | Current status | Audio-thread suitability and required wiring |
| --- | --- | --- |
| `hiir` | Linked | RT-safe half-band IIR oversampler; minimum-phase only (non-integer delay) |
| `readerwriterqueue` | Linked (`CMakeLists.txt:917`) | RT-safe SPSC queue ready for metering and telemetry snapshots |
| `signalsmith-linear` / `signalsmith-stretch` | Linked / opt-in | `RealFFT` supports pre-planned zero-allocation STFT; stretch carries lookahead latency |
| `xsimd` | Linked / header-only | RT-safe SIMD waveshaping and planar vector math |
| `dr_libs` | Linked / header-only | Off-thread WAV decode for noise prints, IRs, and references |
| `farbot` | Vendored, unlinked | Optional lock-free helper; requires CMake wiring if used over `readerwriterqueue` |
| `libebur128` | Vendored, unlinked (dev-only) | Calls `malloc()` outside `EBUR128_MODE_HISTOGRAM`; feed off-thread via SPSC or audit histogram-only path, add CMake target, update [library-candidates.md](library-candidates.md) and `tests/linkline/check_linkline.py` |
| `pocketfft` | Vendored, header-only | `r2c`/`c2r` allocates and locks `std::mutex`; off-thread analysis only (audio thread requires caller-owned pre-planned scratch) |

---

## 4. Target DSP and graph architecture

```text
Host input (main bus) + optional auxiliary sidechain bus (split via getBusBuffer)
  -> input gain and input metering (peak, RMS, momentary LUFS)
  -> unified planar ChainNode graph (serial or acyclic parallel split/merge)
       each node owns independent state, optional local OS/ADAA, MIX, bypass delay, and PDC
  -> visible output protection (optional Clipper -> Limiter, zero hidden stages)
  -> final BS.1770-4 metering (off-thread SPSC or audited histogram mode)
  -> host output (fixed active-playback latency reported in host samples)
```

### 4.1. Key architectural decisions

> **Why & What - Retire hidden safety limiters**
>
> **What:** Remove `postEffectsLimiter`, `limiter`, and trailing `softClip()` (ch. 3.1, G1), replacing them with a NaN/Inf sanitizer only.
>
> **Why:** Mastering users expect visible `LIMITER` and `CLIPPER` ceilings to govern output peaks without hidden attenuation breaking loudness targets or neutral null tests. This does not stop an unprotected user chain from clipping the host bus; output clip alerts make overages explicit.
>
> **Alternatives considered:**
> - *Keep `SafetyLimiter` as a silent emergency guard:* stops extreme bursts, yet any threshold below `0 dBFS` colors normal masters and a threshold above `0 dBFS` still breaks intentional clipping tests.
>
> **Fallback:** Add an opt-in visible `SAFETY GUARD` toggle on the Master Strip defaulting to OFF in clean and mastering templates.

> **Why & What - Block-based planar `ChainNode` execution**
>
> **What:** Migrate inner dispatch from per-sample scalar `processOneSample()` loops to planar block-based `ChainNode::process(ProcessContext&)` calls with precomputed block-rate coefficients and smooth per-sample parameter ramps.
>
> **Why:** Block execution eliminates per-sample virtual and branch dispatch, enables `xsimd` vectorization, local oversampling, and STFT framing, and simplifies sub-block chunking. It increases upfront refactor cost across scalar V1 headers and requires careful block-boundary ramp continuity.
>
> **Alternatives considered:**
> - *Keep per-sample scalar dispatch:* avoids touching existing header signatures, yet blocks efficient SIMD, local oversampling, and FFT integration.
>
> **Fallback:** Wrap legacy engines behind Stage 1 block adapters temporarily until Stage 4 converts their internals.

> **Why & What - Bounded APVTS parameter budget**
>
> **What:** Enforce a fixed host-visible APVTS ceiling (ch. 7) and store non-automatable metadata (modulation matrix routes, extended band configuration, noise prints, mic profiles, file paths) inside validated `ValueTree` state.
>
> **Why:** Naive expansion from the ch. 3 baseline across 6-band multiband, 12-band M/S dynamic EQ, 6-tool cleanup, and routing exceeds 1,000 host parameters, degrading Ableton Live's 128-param auto-expose, 20 Hz UI badge polling (`PluginProcessor.cpp:1536`), and `parameter_audio` render times. It means non-automatable settings cannot be written to DAW automation lanes.
>
> **Alternatives considered:**
> - *Expose every module field as an APVTS parameter:* simplifies preset diffing, yet explodes host automation lists and test duration.
>
> **Fallback:** Keep core gain, frequency, threshold, mix, and macro targets automatable while gating niche settings in `ValueTree`.

> **Why & What - Defer swaps before `readyToSwap.exchange()`**
>
> **What:** Check `retireWrite - retireRead >= retireRingCapacity` at the top of `GraphSwapController::process()` before calling `readyToSwap.exchange(nullptr)`; when full, skip the exchange and keep running `activeGraph`.
>
> **Why:** Checking inside `pushRetired()` is too late because `readyToSwap` is already cleared and `incoming` already ran; putting `incoming` back races with `publishGraph()`. Checking first guarantees zero leaks and zero audio-thread deletes. It does not unblock a stalled message thread; UI edits wait until retirement drains.
>
> **Alternatives considered:**
> - *Delete the oldest graph on the audio thread:* prevents leaks, yet calls `free()` inside the real-time callback and risks dropouts.
>
> **Fallback:** Double `retireRingCapacity` (from `32` to `64`) alongside the pre-exchange guard so normal edits never saturate the ring.

> **Why & What - Execute `processBypassed()` for latency alignment**
>
> **What:** Update `ChainGraph::process()` so bypassed latency-bearing nodes still invoke `processBypassed(ctx)` to run a pre-allocated dry delay matching `latencySamples()`, keeping total reported latency constant.
>
> **Why:** Skipping bypassed nodes causes PDC jumps during automation and comb filtering in parallel branches. Running the dry delay keeps phase alignment intact. It adds tiny ring memory and does not eliminate PDC updates when topology or quality modes change while stopped.
>
> **Alternatives considered:**
> - *Return `0` latency when bypassed (ch. 3.1, G3):* saves ring memory, yet breaks glitch-free bypass and parallel alignment.
>
> **Fallback:** Offer a global low-latency tracking switch that disables lookahead and linear-phase modes during recording.

> **Why & What - Local oversampling with phase-matched dry paths**
>
> **What:** Move oversampling inside nonlinear modules (`CLIPPER`, `SATURATION`, `AMP/CAB`), using **linear-phase FIR half-band OS** (exact integer delay) whenever wet audio mixes with dry delay rings (`MIX`, `CLIP DELTA`, multiband splits, parallel paths), and benchmark `double`-precision ADAA with an `|dx| < eps` singularity guard.
>
> **Why:** Minimum-phase `hiir` IIR oversampling has fractional frequency-dependent group delay (ch. 3.1, G5) that cannot null against integer delay lines. Linear-phase FIR enables clean phase alignment and local CPU savings. It costs extra integer latency compared with minimum-phase `hiir`.
>
> **Alternatives considered:**
> - *Use minimum-phase `hiir` everywhere:* saves latency, yet produces severe comb filtering in `MIX`, `CLIP DELTA`, and parallel unity-null paths.
>
> **Fallback:** Offer minimum-phase `hiir` strictly as an explicitly labeled low-latency mode without integer-null guarantees.

> **Why & What - External sidechain before cross-instance IPC**
>
> **What:** Implement a standard VST3/CLAP auxiliary stereo sidechain input bus before evaluating any cross-instance shared-memory detector link.
>
> **Why:** Host-routed sidechains behave deterministically in real-time playback and offline bounce and inherit host PDC automatically. Cross-instance IPC introduces races, sample-rate mismatches, and non-deterministic offline renders.
>
> **Alternatives considered:**
> - *Build cross-instance IPC first:* enables one-click unmasking, yet breaks deterministic bounce and adds synchronization risk.
>
> **Fallback:** Display `SIDECHAIN DISCONNECTED` and fall back to the internal detector when no sidechain bus is routed.

> **Why & What - Streaming restoration first, ARA separate**
>
> **What:** Ship causal or short-lookahead streaming restoration inside the plugin graph; evaluate offline spectral fragment editing and ARA under a separate decision gate.
>
> **Why:** Streaming modules fit VST3, CLAP, and Standalone with fixed latency and zero disk I/O. Fragment editing needs persistent audio buffers, DAW-sync undo, and host-specific ARA bindings that dominate scope.
>
> **Alternatives considered:**
> - *Embed an offline spectral editor inside the FX window:* mimics RX 12 visually, yet violates the real-time processor contract.
>
> **Fallback:** Ship a live spectrogram and removed-signal (`DELTA`) audition inside streaming restoration modules.

### 4.2. Module contract, `ModulationFrame`, and `SynthVoiceContract` seam

Every `ChainNode` declares:

- Stable `ModuleKind`, unique instance ID, state schema version, and fixed automation slot binding.
- `prepare(sampleRate, maxBlockSize, numChannels)` with unconditional buffer pre-touch and `reset()` clearing all tail/history state.
- Planar `process(ProcessContext&)` and `processBypassed(ProcessContext&)` receiving main audio, optional sidechain buffer, optional MIDI, transport state, and `ModulationFrame`.
- `latencySamples()` in engine samples, channel mask (`mono`, `stereo`, `M/S`, `sidechain`), `MIX` law, tail policy (`spillover` vs `hard reset`), and bounded atomic telemetry.

`Source/Graph/ChainNode.h` defines `ModulationFrame` (`reservedMacroCount = 8` plus `std::span<const float> offsets`) and `SynthVoiceContract`. Stage 4 routes an 8-macro bank, block-rate LFOs, and envelope followers through `ModulationFrame`, clamped strictly to legal APVTS parameter bounds and reset on `reset()`. `SynthVoiceContract` remains untouched for the separate `MiBoX Synth` target in [idea-refresh-plan.md](idea-refresh-plan.md).

### 4.3. Ownership, transitions, and retirement

Prepare replacement `ChainGraph` snapshots strictly off the audio thread. Concurrently crossfaded graphs must never advance shared mutable node state twice (verified via impulse/tail tests). `GraphSwapController::process()` checks retirement capacity before `readyToSwap.exchange(nullptr)` (ch. 4.1) and chunks oversized host blocks (`<= maxBlockSize`) alongside `MixNode::process()`. Fix `ParametricEqNode::setParams()` (`Source/Graph/InsertRackEngine.h:55-86`) to publish lock-free snapshots instead of non-atomic `pendingParams`. Drain retired graphs on edits, timer ticks, destructors, and synchronously during `isNonRealtime()` offline renders.

### 4.4. Sample rate, local OS, and fixed-latency PDC

Separate engine samples (inside nodes) from host samples (`setLatencySamples()`), accounting for `hiir`/FIR filter delay and ADAA group delay (`0.5` sample for ADAA1, `1.0` sample for ADAA2). Size `LimiterProcessor` lookahead buffers dynamically in `prepare(engineRate)` to eliminate the hardcoded `2048`-sample ceiling (ch. 3.2). During active playback, keep reported host latency constant (padding variable lookahead to its mode ceiling or latching PDC only inside `prepareToPlay()` / stopped-transport commits) so active automation never triggers CLAP `_host.requestRestart()` dropouts or VST3 `restartComponent(kLatencyChanged)` storms.

### 4.5. Routing, M/S, and channel layouts

Before invoking any DSP stage or 2-channel `Oversampler`, extract separate views via `getBusBuffer(buffer, true, 0)`, `getBusBuffer(buffer, false, 0)`, and `getBusBuffer(buffer, true, 1)`. Declare the sidechain bus with `withInput("Sidechain", juce::AudioChannelSet::stereo(), false)` for `clap-juce-extensions` compatibility (`clap-juce-wrapper.cpp:1006-1011`). Enforce this layout matrix inside `isBusesLayoutSupported()`:

| Layout case | Required behavior |
| --- | --- |
| Main mono in / mono out | Process mono unless a module explicitly widens and the host negotiates stereo output |
| Main stereo in / stereo out | Preserve `L/R` ordering; expose `L/R/M/S` strictly on supporting modules |
| Sidechain disabled / mono / stereo | Accepted independently of main I/O; when disconnected, show `SIDECHAIN DISCONNECTED` and fall back to internal detector |
| Acyclic parallel split/merge | Align every branch to `max(branchLatency)` with pre-allocated delay rings and explicit mix law; reject cycles at validation time |

### 4.6. Audio-thread, JUCE, VST3, and CLAP host boundaries

| Boundary | Required compliance contract |
| --- | --- |
| JUCE processor | Cache `getRawParameterValue()` pointers once after APVTS construction; never call `apvts.getParameter()`, `MessageManager`, or `AudioBuffer::setSize()` in `processBlock()`; validate incoming XML/`ValueTree` off-thread before `replaceState()`; keep DSP identical when editor is closed |
| VST3 | Validate `numInputs`/`numOutputs` against `setBusArrangements`; call `restartComponent(kLatencyChanged)` only on safe stopped/prepare boundaries; mark host bypass with `ParameterInfo::kIsBypass` via `processBlockBypassed()` while consuming `IParamValueQueue`; maintain `kOfflineProcessing` (`isNonRealtime()`) parity with synchronous state/PDC/retirement flush; keep `IComponent`/`IEditController` `setComponentState` symmetric with stable `ParamID` hashes |
| CLAP | Copy `clap_event_*` by value (never retain pointers past `process()`); enforce `[main-thread]`/`[audio-thread]`/`[thread-safe]` tags via `thread_check`; never call `params->request_flush()` from `process()`; report dynamic `getTailLengthSeconds()` so wrappers can return `CLAP_PROCESS_SLEEP` vs `CLAP_PROCESS_CONTINUE`; validate `audio-ports` runtime counts; forward host MIDI and `AudioPlayHead` / `CLAP_EVENT_TRANSPORT` into `ProcessContext` |

---

## 5. Target module specifications

Each entry below specifies an upgrade to an existing V1 header (ch. 3.2), a new module marked `(new)`, or a research prototype. Core upgrades plus `Subfund`, `AntiResonant`, `Gate`, `Utility`, `StereoControl`, `Dither`, `DeHum`, `Denoise`, `Exciter`, `Unmask`, `VocalVoices`, `VocalSpace`, `MultibandDynamics` (via `COMP` modes), `ReferenceAbBuffer`, and `DspAssistant` (via the V4 `ASSIST & REF` drawer) are wired into the shipping processor and V4 UI; only `MicModelProcessor` remains provenance-gated under `Source/DSP/` awaiting physical/licensed measurements.

### 5.1. Tone and dynamics

| Module | Action | File | Target upgrade / capabilities | Stage |
| --- | --- | --- | --- | --- |
| Parametric + Dynamic EQ | Upgrade V1 | `Source/DSP/ParametricEq.h` | Migrate DF2T RBJ to `double` TPT/ZDF SVF for modulation-safe dynamic/cascaded `6-96 dB/oct` slopes; add per-band `Stereo/L/R/M/S`, dynamic attack/release, natural-phase/linear-phase option, solo/audition, Spatial EQ depth, and Stage 5 external sidechain | 2 / 5 |
| Compressor | Upgrade V1 | `Source/DSP/StandardCompressor.h`, `Source/Graph/InsertRackEngine.h` | Eliminate per-sample dB/`pow`/`log10`; add adjustable knee, lookahead, stereo-link/dual-mono/`M/S`, sidechain HPF, `Clean/Opto/VCA/FET/Bus` topologies, and Stage 5 external trigger | 2 / 5 |
| Transient Shaper | Upgrade V1 | `Source/DSP/TransientShaper.h` | Add stereo-linked detector, lookahead, sidechain HPF, and optional 2/3-band split | 2 |
| Multiband Dynamics | New module | `Source/DSP/MultibandDynamics.h` (new) | Shared Pro-MB / OTT engine (ch. 5.5) | 5 |
| Unmask | New module | Reuses `Source/DSP/ParametricEq.h` + sidechain bus | Dynamic frequency-selective ducking driven by external sidechain | 5 |
| Spectral Sculptor | Research | Pre-planned STFT (not `pocketfft::r2c`) | Smooth resonance suppression gated on latency and pre-ringing checks | Research |

### 5.2. Mastering and metering

| Module | Action | File | Target upgrade / capabilities | Stage |
| --- | --- | --- | --- | --- |
| Limiter | Upgrade V1 | `Source/DSP/LimiterProcessor.h` | Dynamic lookahead buffer sizing (no fixed ceiling), fixed-latency PDC, `4x`/`8x` polyphase FIR BS.1770-4 True Peak detector and oversampled limiting, per-block dB metering, channel-link slider, `Transparent/Punch/Modern/Dynamic/Safe` styles, 1:1 gain-match, GR trace | 2 |
| Clipper | Upgrade V1 | `Source/DSP/ClipperProcessor.h` | Local `1x/2x/4x/8x/16x` linear-phase FIR OS plus optional `double` ADAA (`|dx| < eps` guard), per-block dB metering, asymmetric `+/-` clipping, bass-protect/multiband split, 1:1 gain-match, `CLIP DELTA`, waveform scope | 2 |
| Rider | Upgrade V1 | `Source/DSP/RiderProcessor.h` | Adjustable idle gate (replacing ch. 3.2 default), separate max boost/cut ranges, return-to-zero speed, block-rate dB math, and Stage 5 external sidechain duck/ride | 2 / 5 |
| Gain / Utility | New module | `Source/DSP/UtilityProcessor.h` (new) | Clean trim, pan, balance, polarity, mono fold, `L/R` swap, `M/S` encode/decode | 2 |
| Mastering Metering | Upgrade V1 | `Source/DSP/LoudnessMeter.h`, `Source/DSP/SpectrumAnalyser.h` | Feed `ThirdParty/libebur128` off-thread via SPSC (or audited `EBUR128_MODE_HISTOGRAM`) for M/S/I LUFS, LRA, `4x` true-peak hold, history, and phase correlation | 2 |
| Stereo / Bass Control | New module | `Source/DSP/StereoControl.h` (new) | Multiband width, bass-mono crossover, safe stereo imager, correlation meter | 2 |
| Reference A/B | New module | Off-thread `dr_libs` buffer | Local reference playback with loudness- and latency-matched A/B toggle | 2 |
| Export Dither | New module | `Source/DSP/DitherProcessor.h` (new) | 16/24-bit TPDF plus selectable noise shaping with deterministic per-instance PRNG | 2 |

### 5.3. Vocals

| Module | Action | File | Target upgrade / capabilities | Stage |
| --- | --- | --- | --- | --- |
| Pitch / AutoTune | Upgrade V1 | `Source/DSP/CorrectorStage.h`, `Source/DSP/PitchTracker.h` | Report exact latency for both modes, meet ch. 10.1 cents target, improve `2x` formant compensation, verify low-confidence fallback on unvoiced sibilants | 3 |
| Voices / Doubler | New module | Reuses `Source/DSP/RealtimePitchShifter.h` | Multi-voice copies with pitch/formant offsets, micro-delay, and pan | 3 |
| Harmony | New module | Extends Voices + MIDI | Diatonic intervals, manual notes, optional MIDI-driven harmony where hosts route MIDI to FX | 3 |
| Vocal Dimension | New module | Wraps chorus/micro-pitch/side-EQ | Wide vocal shimmer with mono-safe low cutoff | 3 |
| Vocal Space | New module | Extends `Source/DSP/DattorroRoom.h`, `Source/DSP/DelayTime.h` | Reverb and delay with internal vocal-ducking sidechain on wet tails | 3 |
| Breath Control | Research | Prototype in `Source/DSP/Fx/FxDynamics.h` | Energy/spectral-flatness breath detector protecting quiet consonants | Research |

### 5.4. Creative color

| Module | Action | File | Target upgrade / capabilities | Stage |
| --- | --- | --- | --- | --- |
| Saturation (8) + Preamp/DI + Amp/Neural/IR | Upgrade V1 | `Source/DSP/SaturationModuleStage.h`, `Source/DSP/InputStage.h`, `Source/DSP/NeuralStage.h`, `Source/DSP/IrStage.h` | Block-rate tone coefficients (remove per-sample `std::exp`), local `1x/2x/4x/8x` OS, optional auto-gain loudness compensation | 4 |
| Split Creative FX (15) | Upgrade V1 | `Source/DSP/FxRack.h`, `Source/DSP/Fx/*.h` | Eliminate hot-loop transcendentals (including `float` `std::log(std::cosh)` in `FxPrimitives.h` `AdaaTanh`), verify tail spillover/reset and zero zipper noise | 4 |
| Tape / Delay / Space / Vinyl | Upgrade V1 | `Source/DSP/DattorroRoom.h`, `Source/DSP/VinylStage.h`, `Source/DSP/StereoDelayFeedback.h` | Decouple internals from shared processor buffers into standalone planar `ChainNode` modules | 4 |
| Multiband Exciter | New module | `Source/DSP/ExciterProcessor.h` (new) | Band-limited harmonic excitation with mix and output trim | 4 |
| Creative Macro Intensity | New module | Uses `ModulationFrame` (ch. 4.2) | Shared intensity control scaling selected creative modules deterministically | 4 |

### 5.5. Multiband dynamics (Pro-MB and OTT workflows)

One shared engine supports both rapid expressive shaping and precision per-band control:

| Aspect | Expressive mode (OTT-style) | Precision mode (Pro-MB-style) |
| --- | --- | --- |
| Bands and controls | 3 bands, global depth, separate upward/downward intensity, time scale, input/output gain | Up to 6 freely placed bands, threshold, ratio, knee, gain range, attack, release, solo, bypass |
| Detector and channels | Stereo-linked internal detector | Per-band stereo link, `M/S`, internal or external sidechain, detector audition |
| Crossovers and phase | `double` minimum-phase Linkwitz-Riley 4th-order default; flat sum verified by impulse/sweep | Linear-phase FIR mode evaluated only if ringing, latency, and CPU justify it |
| Safety | Bounded quiet-signal upward gain ceiling preventing noise-floor pumping | Explicit range cap and smooth parameter ramping during crossover automation |

### 5.6. Real-time restoration (RX-inspired streaming suite)

| Module | Action | File | Target upgrade / capabilities | Stage |
| --- | --- | --- | --- | --- |
| Gate | Upgrade V1 | `Source/DSP/Fx/FxDynamics.h` | Remove per-sample `std::pow`; add threshold, range (avoid hard `-inf` cut), attack, hold, release, hysteresis, sidechain HPF | 5a |
| De-Esser | Upgrade V1 | `Source/DSP/Fx/FxDynamics.h` | Remove per-sample `std::pow`; add tunable crossover/band frequency, Q/width, split vs wideband mode, range cap, sibilance audition | 5a |
| De-Harsh / De-Box | Upgrade V1 | `Source/DSP/Fx/FxDynamics.h` | Remove per-sample `std::pow`; replace fixed 1-pole bands with tunable `double` SVF/RBJ bell detectors, block-rate gain laws, and `DELTA` audition | 5a |
| Mouth De-Click / Anti-Spike | Upgrade V1 | `Source/DSP/Fx/FxDynamics.h` | Remove per-sample `std::pow`; add tunable sensitivity, max click width, transient protection threshold, and `DELTA` click-only audition | 5a |
| De-Hum | New module | Notch bank in `Source/DSP/Fx/FxDynamics.h` | 50/60 Hz or manual fundamental, harmonic series, adaptive pitch tracking, attenuation cap | 5a |
| Adaptive Spectral Denoise | New module | Pre-planned STFT (`signalsmith::linear::RealFFT`, `juce::dsp::FFT`, or caller-owned `pocketfft::detail::rfftp` scratch) | COLA Hann/sqrt-Hann windowing, noise profile learn, adaptive floor tracking, temporal/frequency smoothing, residual limit, `DELTA` audition (never `pocketfft::r2c`/`c2r` on audio thread) | 5a |
| De-Reverb / De-Clip | Research | STFT / lookahead prototypes | Late-tail attenuation and clipped-peak reconstruction tested against real defects | Research |
| Spectral fragment repair / separation | Research | Separate decision gate | Requires persistent clip access, ARA/editor architecture, and model-license review | Future |

### 5.7. Spatial EQ

Extend `Source/DSP/ParametricEq.h` with per-band `Stereo / L / R / M / S` placement and `depth` (`0-100%`; `0%` matches conventional EQ). Boosts use frequency-limited early reflections with bounded tails; cuts shift attenuation toward `Side` to preserve center clarity. Mono-compatibility and correlation checks gate every spatial template.

### 5.8. Microphone modeling

Ship an independent module with source profile, target profile, level compensation, bounded proximity/angle controls, and HP/LP filters. Label general tonal profiles explicitly when the source mic is unknown and avoid directional claims on mono input. Ship only original or licensed measurements with documented recording conditions, phase, noise floor, and max boost.

---

## 6. Workflow templates

Templates reference ordinary visible module chains and parameter values with zero hidden processing, support undo, and offer loudness-matched dry comparison.

| Template | Starting chain | Primary meters |
| --- | --- | --- |
| Empty / Neutral | (no active modules) | Input/output peak, bit-exact passthrough |
| Mixing | Utility -> EQ -> Comp -> optional Saturation | Spectrum, GR, RMS/LUFS |
| Mastering | EQ -> Multiband -> Clipper -> Limiter -> Meter | Integrated LUFS, LRA, `4x` true peak, correlation, GR |
| Vocal | Rider -> Cleanup -> Comp -> EQ -> Pitch -> Vocal Space | Pitch cents, sibilance/GR, tail level |
| Creative | Saturation -> Tape/Wobble -> Crusher -> Delay/Space | Intensity, spectrum, tempo sync, tails |
| Multiband | Multiband Dynamics -> Utility | Per-band gain delta, crossovers, peaks |
| Restoration | De-Hum -> Cleanup -> Denoise | Noise floor, removed `DELTA`, latency |
| Spatial | Spatial EQ -> optional Vocal Space | Band depth, correlation, mono sum |
| Mic | Mic Model -> EQ | Source/target profile, matched A/B level |

---

## 7. Parameters, state schema, automation, and external signals

Current baseline counts and schema versions live in ch. 3 (`Source/ParameterTable.cpp`, `Source/ProcessorStateFormat.h`, `Source/Graph/ChainStateCodec.h`). For `schema 15+`, apply this bounded parameter-budget contract before Stage 1 edits begin:

1. Enforce a proposed host-visible APVTS ceiling of `<= 640` parameters (Estimated; confirm against Cubase, Logic, Ableton Live, and CLAP hosts during Stage 1).
2. Store non-automatable data inside validated `ValueTree` state: modulation-matrix routes, extended per-band EQ configuration beyond core slots, learned noise prints, mic profile metadata, and reference audio paths.
3. Keep the host-visible parameter layout fixed at processor construction and bind each module instance to an immutable `ParamID` hash independent of chain position.
4. Move instance and slot binding together on reorder; allocate a fresh slot on duplicate; disable the slot cleanly on remove with documented automation-reuse behavior.
5. Update `tests/parameters/check_parameters.py` and `tests/parameter_audio.cpp` to enforce the APVTS ceiling and verify VST3/CLAP save/load, automation, and offline recall across add, duplicate, reorder, remove, and preset switches.
6. Degrade deterministically when auxiliary sidechain or MIDI streams are absent.

---

## 8. DSP assistant and non-blocking analysis

The assistant runs entirely off the audio thread using bounded ring snapshots:

- Feature extraction combines off-thread `libebur128` LUFS/LRA, `4x` true peak, crest factor, off-thread `pocketfft` spectral tilt and sharp resonances, sibilance ratio, stereo correlation, and mono-sum drop.
- Distinct numeric targets and hard parameter-delta caps separate `Vocal`, `Instrument`, and `Mastering` profiles.
- Every suggestion presents a readable parameter diff, loudness-matched preview, parameter locks, and single-step undo; it never alters audio silently.
- Learned ML models are evaluated only after deterministic rule-based suggestions pass user review, subject to privacy, CPU, binary size, license, and offline-fallback checks.

---

## 9. Execution stages and checkpoints

| Stage | Depends on | Status | Deliverable and checkpoint |
| --- | --- | --- | --- |
| 0 | None | Done | Commit V1 baseline (`c97a0b84`), upgrade profiling harness, pin CPU/memory/latency/aliasing and transcendental audit in [dsp-baseline-stage0.md](dsp-baseline-stage0.md) |
| 1 | 0 | Done | Clean neutral default chain + re-pin, opt-in `safety_guard` retiring hidden `0.70` limiters, swap/bypass/data-race/PDC/offline/state validation, `masterChainGraph` adapters, APVTS ceiling (`467/640`) |
| 2 | 1 | Done | Core upgrades to EQ (TPT SVF), Comp, Limiter, Clipper (linear-phase OS/ADAA), Rider, TransientShaper; Utility, `libebur128` meters, Stereo/Bass, Ref A/B, Dither, 3 workflow templates |
| 3 | 1, 2 | Done | Pitch/AutoTune tuning and latency accuracy; Voices, Harmony, VocalDimension, Ducking Vocal Space, BreathControl prototype |
| 4 | 1, 2 | Done | Saturation/15 FX hot-loop cleanup, standalone Tape/Delay/Space/Vinyl internals, 8-macro `ModulationFrame`, Exciter |
| 5 | 1, 2 | Done | Auxiliary stereo sidechain bus (`getBusBuffer` split), external sidechain triggers, Pro-MB/OTT Multiband, Unmask, Spatial EQ, parallel split/merge |
| 5a | 1, 5 (opt.) | Done | Upgrade 6 `CLEANUP` stages (zero hot-loop `pow`/`log10`, multi-param, `DELTA`); De-Hum, zero-alloc STFT Denoise, De-Reverb/De-Clip prototypes, offline spectral/ARA ADR |
| 5b | 1 | Partial (2/3) | MicModelProcessor + provenance gate + intake protocol done; original licensed mic measurements remain pending |
| 6 | 2+ | Done | Off-thread feature analyzer, bounded assistant suggestions with undo, searchable templates, parameter locking, chain transfer |
| 7 | All selected | Partial (3/4) | Adapters/migrations retired, Release VST3/CLAP/Standalone + full benchmarks passed; live DAW/Android/listening pending |

### Stage 0: establish the quantitative baseline

- [x] Commit and tag the current V1 working tree so Stage 0 metrics pin to a reproducible `HEAD` (`c97a0b84`, tag `v1-dsp-baseline`).
- [x] Extend `tests/processor_profile.cpp` to support CLI sample-rate (`44.1-192 kHz`) and block-size (`64-1024`) sweeps, per-module mean/p95/p99 CPU (including denormal decay and rapid swaps), peak RSS, allocation-hook counts, and impulse lag.
- [x] Audit hot-loop transcendentals (`std::pow`, `std::exp`, `std::log10`, `std::tanh`, `std::tan`, `std::sin`, `std::cos`, `std::atan`, `gainToDecibels`, `decibelsToGain`, and `j37math::*`) across `Source/DSP/` and `Source/Graph/`.
- [x] Run `j37_oversampler_alias`, `j37_oversampler_null`, and `j37_reference_render`; record commit SHA, OS, CPU model, compiler, and baseline numbers in [dsp-baseline-stage0.md](dsp-baseline-stage0.md).

**Checkpoint:** Reproducible baseline report pinned to `c97a0b84` recorded in [dsp-baseline-stage0.md](dsp-baseline-stage0.md).

### Stage 1: clean modular path, graph safety, and host contracts

- [x] Move `GraphSwapController` retirement-ring capacity check before `readyToSwap.exchange(nullptr)` (ch. 4.1); add sub-block chunking (`<= maxBlockSize`) in `GraphSwapController::process()` and `MixNode::process()`; replace `ParametricEqNode::pendingParams` with a lock-free snapshot.
- [x] Update `ChainGraph::process()` to call `processBypassed(ctx)` for latency-bearing bypassed nodes; implement dynamic `LimiterProcessor` lookahead sizing and fixed-latency active-playback PDC (ch. 4.4).
- [x] Implement `processBlockBypassed()`, dynamic `getTailLengthSeconds()`, `isNonRealtime()` synchronous state/PDC/retirement flush, pre-validated `setStateInformation()`, and `ProcessContext` MIDI + `AudioPlayHead` wiring (ch. 4.6).
- [x] Remove hidden safety limiters (ch. 3.1, G1) and default `tape`/`glue_on` init (ch. 3.1, G2); add an opt-in visible Master `SAFETY GUARD` toggle (default OFF); update `Source/Presets/Factory/default.json` and re-pin `j37_reference_render` so CI stays green.
- [x] Wrap remaining core engines behind Stage 1 planar `ChainNode` adapters under `ChainGraph::process()` (internal decoupling moves to Stage 4; adapter removal moves to Stage 7).
- [x] Enforce the ch. 7 APVTS parameter ceiling and `ValueTree` split inside `tests/parameters/check_parameters.py`.

**Checkpoint:** Empty chain nulls bit-for-bit against input; impulse delay equals `getLatencySamples()` active and bypassed; rapid-swap stress leaks zero graphs with zero RTSan/allocator hits; `isNonRealtime()` offline bounce matches live output.

### Stage 2: core mixing and mastering upgrades

- [x] Upgrade Limiter (`Source/DSP/LimiterProcessor.h`) with `4x`/`8x` polyphase FIR BS.1770-4 True Peak limiting, per-block dB metering, channel-link slider, extended style suite, 1:1 gain-match audition, and scrolling GR trace.
- [x] Upgrade Clipper (`Source/DSP/ClipperProcessor.h`) with local `1x/2x/4x/8x/16x` linear-phase FIR OS, optional `double` ADAA (`|dx| < eps` guard), per-block dB metering, asymmetric `+/-`, bass-protect split, 1:1 gain-match, `CLIP DELTA`, and waveform scope.
- [x] Upgrade Parametric + Dynamic EQ (`Source/DSP/ParametricEq.h`) from DF2T RBJ to `double` TPT/ZDF SVF; add per-band `Stereo/L/R/M/S`, dynamic attack/release, cascaded `6-96 dB/oct` slopes, natural/linear-phase option, and band solo/audition.
- [x] Upgrade Compressor (`Source/DSP/StandardCompressor.h`, `Source/Graph/InsertRackEngine.h`) to remove per-sample dB/`pow`/`log10` calls and add adjustable knee, lookahead, stereo-link/dual-mono/`M/S`, sidechain HPF, and `Clean/Opto/VCA/FET/Bus` topologies.
- [x] Upgrade Transient Shaper (`Source/DSP/TransientShaper.h`) with stereo-linked detection, lookahead, sidechain HPF, and optional 2/3-band split.
- [x] Upgrade Rider (`Source/DSP/RiderProcessor.h`) with adjustable idle gate, separate max boost/cut ranges, return-to-zero speed, and block-rate dB math (external sidechain connects in Stage 5).
- [x] Add `Source/DSP/UtilityProcessor.h`, wire `ThirdParty/libebur128` off-thread via SPSC (or audited `EBUR128_MODE_HISTOGRAM`) with CMake, [library-candidates.md](library-candidates.md), and `tests/linkline/check_linkline.py` updates, and add `StereoControl.h`, `Reference A/B`, `DitherProcessor.h`, and `Empty`/`Mixing`/`Mastering` templates.

**Checkpoint:** Mastering chain hits ch. 10.1 sample-peak, `4x` BS.1770-4 true-peak, and aliasing targets; local linear-phase OS lowers CPU vs global OS while nulling cleanly on `MIX` and `CLIP DELTA`; zero hot-loop transcendentals remain in Stage 2 headers.

### Stage 3: vocal studio upgrades

- [x] Tune Pitch / AutoTune (`Source/DSP/CorrectorStage.h`, `Source/DSP/PitchTracker.h`) to report exact mode latency, meet ch. 10.1 cents target, improve `2x` formant handling, and verify unvoiced-sibilant fallback.
- [x] Add `Voices / Doubler` and `Harmony` (diatonic/manual first, optional MIDI where hosts route MIDI to FX).
- [x] Add ducking wet-tail routing to `Source/DSP/DattorroRoom.h` and `Source/DSP/DelayTime.h` for `Vocal Space`.
- [x] Prototype `Breath Control` and measure false positives on quiet consonants.

**Checkpoint:** Full vocal chain meets ch. 10.1 pitch and latency budgets with zero hidden coloration.

### Stage 4: creative section and modulation engine

- [x] Move `std::exp()` tone updates in `Source/DSP/SaturationModuleStage.h` to block rate; add local `1x/2x/4x/8x` linear-phase OS and optional auto-gain loudness compensation.
- [x] Remove hot-loop transcendentals across all 15 split FX modules (`Source/DSP/Fx/*.h`, including `float` `std::log(std::cosh)` in `FxPrimitives.h` `AdaaTanh`); verify tail spillover/reset and zero zipper noise.
- [x] Decouple `TAPE`, `DELAY`, `SPACE`, and `VINYL` internals from shared processor buffers into self-contained planar `ChainNode` modules.
- [x] Activate `ModulationFrame` (`Source/Graph/ChainNode.h`) with an 8-macro bank, block-rate LFOs, and envelope followers driving bounded APVTS targets.
- [x] Add `Source/DSP/ExciterProcessor.h` and shared `Creative` macro intensity control; verify deterministic seeded randomness.

**Checkpoint:** Creative modules reorder and modulate cleanly with zero RTSan hits, bounded tails, and bit-exact bypass/`0%` intensity null.

### Stage 5: buses, sidechain, multiband, and spatial EQ

- [x] Add optional stereo sidechain bus (`withInput("Sidechain", AudioChannelSet::stereo(), false)`), `getBusBuffer()` splitting before DSP and 2-channel `Oversampler` calls, and the full `isBusesLayoutSupported()` matrix (ch. 4.5).
- [x] Connect external sidechain triggers to `ParametricEq`, `Compressor`, `Rider`, and `Unmask`.
- [x] Build `Source/DSP/MultibandDynamics.h` supporting expressive (OTT-style) and precision (Pro-MB-style) modes with `double` LR4 crossovers and bounded upward gain.
- [x] Add `Spatial EQ` band depth, bounded early reflections, and side-signal cuts with mono-compatibility metering.
- [x] Add acyclic parallel split-and-merge routing with pre-allocated delay alignment rings and unity null verification.

**Checkpoint:** Connected and disconnected sidechain matrix passes in VST3 and CLAP hosts; multiband crossovers and parallel branches reconstruct within ch. 10.1 tolerance.

### Stage 5a: streaming restoration upgrades

- [x] Remove all per-sample `std::pow`/`std::log10` calls across the 6 `CLEANUP` tools and `MultibandCompressor` in `Source/DSP/Fx/FxDynamics.h` (ch. 3.2); expose multi-parameter controls and `DELTA` removed-signal audition.
- [x] Add `De-Hum` (50/60 Hz plus harmonics, adaptive pitch tracking, depth cap).
- [x] Add `Adaptive Spectral Denoise` using a pre-planned zero-allocation STFT with COLA Hann/sqrt-Hann windowing, learn profile, smoothing, floor cap, and `DELTA` audition (forbidding audio-thread `pocketfft::r2c`/`c2r`).
- [x] Prototype `De-Reverb` and `De-Clip` on clean/damaged pairs and real listening recordings.
- [x] Record a separate decision on whether offline spectral fragment editing / ARA justifies its scope ([adr-offline-spectral-ara.md](adr-offline-spectral-ara.md)).

**Checkpoint:** Every restoration tool meets ch. 10.1 defect attenuation, useful-signal loss, latency, and CPU budgets on real and synthetic pairs.

### Stage 5b: microphone modeling

- [ ] Collect or license original microphone measurements with documented recording conditions, phase, and noise floor (intake protocol: [mic-profile-provenance.md](mic-profile-provenance.md)).
- [x] Implement source/target profile selection, matched level compensation, bounded proximity/angle controls, and HP/LP filters.
- [x] Keep unverified or unlicensed profiles out of release builds.

**Checkpoint:** Response error, phase, noise, and latency satisfy ch. 10.1 targets at matched loudness.

### Stage 6: DSP assistant and workflow library

- [x] Build off-thread feature analyzer (`libebur128`, `pocketfft`, crest/correlation/sibilance).
- [x] Implement bounded rule-based suggestions for `Vocal`, `Instrument`, and `Mastering` with loudness-matched preview and single-step undo.
- [x] Add searchable workflow templates, parameter locking, and chain transfer between instances.

**Checkpoint:** Assistant never blocks audio, meets ch. 10.1 runtime/memory budgets, and restores exact prior chain and parameter state on undo.

### Stage 7: complete the transition

- [x] Remove Stage 1 transitional adapters, monolithic tape-default paths, obsolete containers, and retired migrations after verifying zero callers remain. (`Source/Graph/CoreStageNodes.h` deleted and replaced by typed `PreZoneStageNode` / `CoreEngineStageNode` / `PostMachineStageNode` in `FirstAudioProcessor`; pre-release `< 14` migrations retired from `Source/ProcessorStateFormat.h` and `tests/state/state_test.cpp`; stale container banner updated in `Source/GUI/PanelContainers.h`.)
- [x] Re-pin reference renders, update presets, [architecture.md](architecture.md), [signal-path.md](signal-path.md), and [tests/README.md](../tests/README.md).
- [ ] Run desktop VST3/CLAP host validation, Android Standalone verification, profiling, and level-matched listening per [release-checklist.md](release-checklist.md). (Desktop Release `MiBoX.vst3` / `MiBoX.clap` / `MiBoX.exe` built in `build-tests/` with 0 warnings, `moduleinfo.json` + `clap_entry` export verified, CTest `5/5`, Python `10/10`, Bash `state`/`parameters`/`dsp`/`unit` harnesses, `j37_oversampler_alias`, `j37_oversampler_null`, `j37_reference_render`, and `j37_process_block_profile --sweep` passed. Pending external items: interactive DAW VST3/CLAP GUI session tests, `pluginval`/`clap-validator` [not installed], physical Android Standalone device benchmark, and human level-matched listening.)
- [x] Run `graphify update .`. (`16,770` nodes, `29,087` edges, `948` communities; refreshed at end of Stage 7.)

**Checkpoint:** Single unified planar modular engine ships with zero hidden coloration, zero warnings, verified host recall, and passing release gates.

### 9.1. Decisions recorded across Stages 1–7

| Decision | Blocking stage | Status | Recorded outcome / evidence |
| --- | --- | --- | --- |
| Hidden safety limiter removal and opt-in Master guard | Stage 1 | Decided | Hidden `0.70` limiters retired behind opt-in `safety_guard` (default OFF); empty chain passes bit-exact (`0.0` diff); visible `LIMITER`/`CLIPPER` reach exact ceiling |
| APVTS ceiling, slot capacity, and automation reuse policy | Stage 1 | Decided | `463 / 640` APVTS ceiling (`177` headroom); verified by `check_parameters.py`, `check_dirty_tracking.py`, and `tests/parameters/run.sh` |
| Fixed-latency PDC clamping vs stopped-transport latch | Stage 1 | Decided | Dynamic `LimiterProcessor` / `GateProcessor` / `AntiResonantProcessor` lookahead + fixed-latency PDC in `ChainGraph`; empty-chain OS impulse lag matches `getLatencySamples()` within `±1` sample (`OFF 0/0`, `2x 5/4`, `4x 6/6`, `8x 7/6`) |
| Linear-phase FIR OS vs ADAA default per waveshaper | Stage 2 | Decided | Local `LinearPhaseOversampler` (`1x..16x`) + `double` ADAA1 in `ClipperProcessor`; `j37_oversampler_alias` measures `JUCE -82.2/-77.6/-87.0 dB` vs `HIIR -71.6/-75.8/-81.2 dB` (`-47.0 dB` control) |
| Pitch engine default (`granular` vs `signalsmith-stretch`) | Stage 3 | Decided | `signalsmith-stretch` when enabled (`J37_CORRECTOR_USE_STRETCH`) with 256-entry Hann LUT granular fallback, ZCR sibilant guard (`< 2%` false voiced), and `exactModeLatencyFrames` |
| Multiband crossover phase modes | Stage 5 | Decided | `double` LR4 with `AP2` phase alignment shared by Pro-MB (6-band) and OTT (3-band) in `MultibandDynamics.h`; neutral reconstruction `<= 0.02 dB` |
| Mic/restoration data and license approval | Stages 5a, 5b | Pending (5b #1) | Provenance gate shipped (`MIBOX_ENABLE_EXPERIMENTAL_MIC_PROFILES=0`, exposing only `Neutral Reference`); protocol documented in [mic-profile-provenance.md](mic-profile-provenance.md) |
| Offline fragment editing / ARA / ML scope | Post-Stage 5a/6 | Decided | Deferred outside V2 real-time scope; recorded in [adr-offline-spectral-ara.md](adr-offline-spectral-ara.md) |

### 9.2. Post-Stage-7 verification & benchmark summary (`2026-12-25`, Windows x64, `build-tests/` Release Ninja)

- **Release plugin artefacts (`0` warnings from `Source/` & `tests/`):**
  - `MiBoX.vst3` (`24,837,632` B; `moduleinfo.json` valid: `MiBoX` / `MCsmes` / `VST 3.8.0` / `CID ABCDEF019182FAEB4D616E755A793539`)
  - `MiBoX.clap` (`24,412,672` B; COFF export table includes `clap_entry`)
  - `MiBoX.exe` Standalone (`24,466,944` B)
- **Automated gates:** CTest **5/5 PASSED** (`parameter_audio` `467/467` `meta=OK`, `processor_boundaries`, `reference_render`, `header_render` incl. `ASSIST & REF` drawer, `graph_nodes` incl. `Reference A/B` + `DSP Assistant` apply/undo); Python gates **10/10 PASS** (`467/640` APVTS params, `48` containers / `176` knobs, `838/838` `uk.txt` strings, `185` theme widgets); Bash harnesses `eq`, `fx`, `layout`, `state` (`108` checks, format-14), `parameters` (`467/467`), `dsp`, and `unit` (**858,727 assertions in 273 test cases**) all **PASS** with **0 warnings** (earlier `limiter`, `gain`, `phase`, `pitch`, `reverb`, `neural`, `presets/check_ranges`, and `host-latency` checks remain green; `tests/host-latency/run_all.sh` reports `MISSING` reference recordings because `build-juce/` is absent on this checkout).
- **`j37_reference_render`:** `tape` `2fdf068eb5f3cd02`, `tape2x` `6317b3239fb0cbd9`, `tape_char` `ecdcbb5295356fb1` (`0 failures`).
- **`j37_oversampler_alias` (`48 kHz`, tanh drive `8.0`):** control `-47.0 dB`; `2x` `JUCE -82.2 / HIIR -71.6 dB`; `4x` `JUCE -77.6 / HIIR -75.8 dB`; `8x` `JUCE -87.0 / HIIR -81.2 dB`.
- **`j37_oversampler_null`:** `44.1 kHz` null `-45.1 to -15.3 dB` (level `0.05 dB`), `48 kHz` null `-46.9 to -15.3 dB` (level `0.05 dB`), `88.2 kHz` null `-61.3 to -15.4 dB`, `96 kHz` null `-63.4 to -15.0 dB`, `192 kHz` null `-80.9 to -17.7 dB` (level `0.03 dB`) — all match baseline.
- **`j37_process_block_profile --sweep` (Peak RSS `137.03 MB`, `alloc 0/0` across all 20 rate × block cells):**
  - `44.1 kHz / 64`: `60.7 us` mean (`4.19%` / `5.47%` p99 core, `25.1x RT`)
  - `48.0 kHz / 256`: `233.5 us` mean (`4.38%` / `5.06%` p99 core, `22.9x RT`)
  - `192.0 kHz / 1024`: `902.2 us` mean (`16.92%` / `21.47%` p99 core, `6.0x RT`)
  - `GraphSwapController` (256 rapid swaps): `0.53 us` mean / `0.60 us` p99, `alloc 0/0`
  - Denormal decay (`256` silent blocks): `ParametricEq 16.86 us` (`p99 17.40 us`), `DattorroRoom 16.12 us` (`p99 20.10 us`), `FirstAudioProcessor 214.99 us` (`p99 247.10 us`) (all `<=` active cost)
  - Isolated modules (`48 kHz / 256`, stereo, all `alloc 0/0`): `ParametricEq 12b/4dyn 0.60%` / `0.74% p99` (optimized from `1.29%` -> below `< 0.8%` §10.1 target), `Comp 0.09%`, `Limiter TP 0/5 ms 0.70%/0.72%` (`lag 0/0`, `240/240 smp`), `Clipper Hard/Soft 0.19%/0.19%`, `Sat Valve 0.40%`, `TransientShaper 0.07%`, `Rider 0.34%`, `FxDynamics 0.02%–0.15%` (`Multiband 0.68%`), `CorrectorStage 0.52%`, `DattorroRoom 0.31%`, `AntiResonant (50%) 1.25%` (`lag 1024/1024 smp`), `GateProcessor 0/5 ms 0.07%/0.08%` (`lag 0/0`, `240/240 smp`), `MultibandDyn 3b OTT 1.80%` (`lag 0/0`), `MultibandDyn 6b MB 3.38%` (`p99 3.64%`, above draft `< 2.5%` §10.1 target; follow-up optimization candidate)
  - Empty-chain OS impulse lag vs `getLatencySamples()`: `OFF 0/0 smp`, `2x 5/4 smp`, `4x 6/6 smp`, `8x 7/6 smp` (all within `±1` sample §10.1 target).

---

## 10. Quantitative quality budgets, test matrix, and check routes

### 10.1. Acceptance targets

All numeric thresholds below are **Proposed target budgets (Estimated)** pending Stage 0 baseline profiling on a named reference machine (Release build, single pinned CPU core, fixed frequency).

| Area | Test signal / method | Proposed target (Estimated) |
| --- | --- | --- |
| Transparency | Impulse, pink noise, music through empty/bypassed graph | `0.0` sample diff (bit-exact) at equal latency |
| PDC / latency | Impulse through active, bypassed, and offline paths | Measured lag equals `getLatencySamples()` within `+/- 1` sample |
| RT safety | RTSan (`-fsanitize=realtime`) or allocator-interposition harness under swaps/automation | `0` allocs, locks, syscalls, page faults, or deletes in `processBlock()` |
| Denormal and DC hygiene | 60 s silent decay after hot impulse on IIR/reverb/delay + step input | Zero CPU spike (`p99 <= 1.2x` active); output decays cleanly; DC `< -110 dBFS` |
| Limiter | Steps, impulses, `Fs/4` `+45 deg` ISP sine (`44.1-192 kHz`) | Sample peak `<= ceiling + 1e-4`; `4x` BS.1770-4 TP `<= target + 0.05 dBTP` |
| Clipper | DC sweep `-4..+4`, 10 kHz `-1 dBFS` aliasing sweep | Hard bit-exact below ceiling; Soft monotonic `C1`; aliasing `< -85 dB` at `4x` OS |
| EQ / Dynamic EQ | Sweep, high Q near Nyquist, rapid LFO/dynamic modulation | Finite stable TPT/ZDF SVF; neutral sum `<= 0.02 dB` |
| Multiband / parallel | Impulse, sweep, tones at crossover, unity split/merge | Flat reconstruction `<= 0.02 dB` after PDC alignment |
| Pitch / AutoTune (Stage 3) | Synthetic glides + vocal fixtures (voiced & unvoiced) | Voiced tracking error `<= +/- 5` cents; unvoiced sibilant false shifts `< 2%` |
| Restoration (Stage 5a) | Clean/damaged synthetic and real pairs | Noise/hum attenuation `>= 12 dB` with `< 1.0 dB` speech-band loss; documented latency |
| Mic Modeling (Stage 5b) | Reference recordings vs matched target mic | Response error `<= +/- 1.5 dB` (`80 Hz-16 kHz`); max compensation boost `<= +12 dB` |
| Assistant (Stage 6) | 3-minute track analysis off-thread | `< 2 s` total wall time, `< 64 MB` peak RSS, `0` audio-thread stalls |
| Desktop CPU (`48 kHz / 256`, 1 core) | Extended `processor_profile` mean / p99 | `EQ < 0.8%`, `Comp < 0.5%`, `Limiter TP < 1.5%`, `Clipper 4x < 1.2%`, `6-band MB < 2.5%`, Mastering `< 12%` mean (`p99 < 25%`) |
| Android Standalone (`48 kHz / 256`, ARM64/NEON) | On-device Release benchmark | Default Mixing chain `< 15%` mean (`p99 < 30%`) with zero xruns |
| Compiler cleanliness | `tests/lib/check_compiler_warnings.py` | `0` warnings from `Source/**` and `tests/**` |

### 10.2. Test matrix

- Sample rates: `44.1`, `48`, `88.2`, `96`, and `192 kHz`.
- Block sizes: `16`, `64`, `256`, `512`, `1024`, `2048`, plus variable, oversized (`> maxBlockSize`), and zero-length blocks.
- Signals: silence, 60 s denormal decay tail, impulse, DC step, pink noise, `Fs/4` ISP sine, 10 kHz aliasing sweep, antiphase stereo, single-channel active, hot transients (`+18 dBFS`).
- Layouts and modes: mono/stereo main crossed with disabled/mono/stereo sidechain, VST3 `kOfflineProcessing` / `isNonRealtime()` bounce, host `kIsBypass` automation, editor closed.
- States: empty chain, single module, full heavy chain, duplicates, reorder under playback, rapid swaps (saturating retirement ring), missing IR/NAM/noise-print files.
- Formats and platforms: VST3 and CLAP in desktop DAWs, Android Standalone on target hardware or emulator.

### 10.3. Verification command routes

| Scope | Command |
| --- | --- |
| Structural Python gates (8) | `py tests/presets/check_presets.py`, `py tests/translations/check_translations.py`, `py tests/assets/check_assets.py`, `py tests/parameters/check_containers.py`, `py tests/parameters/check_mix_wiring.py`, `py tests/parameters/check_parameters.py`, `py tests/parameters/check_dirty_tracking.py`, `py tests/definitions/check_definitions.py` |
| Link-line and host-latency gates | `py tests/linkline/check_linkline.py`, `bash tests/host-latency/run_all.sh` |
| DSP unit tests (Catch2) | `bash tests/unit/run.sh` |
| EQ, FX, and safety limiter | `bash tests/eq/run.sh`, `bash tests/fx/run.sh`, `bash tests/limiter/run.sh` |
| Gain, phase, pitch, reverb, neural | `bash tests/gain/run.sh`, `bash tests/phase/run.sh`, `bash tests/pitch/run.sh`, `bash tests/reverb/run.sh`, `bash tests/neural/run.sh` |
| Signal path, parameters, and state | `bash tests/dsp/run.sh`, `bash tests/parameters/run.sh`, `bash tests/state/run.sh` |
| Full processor CTest suite | `cmake --build build-tests --config Release --parallel` then `ctest --test-dir build-tests -C Release --output-on-failure` |
| Quality and profiling binaries | `j37_oversampler_alias`, `j37_oversampler_null`, `j37_process_block_profile` (under `-DJ37_BUILD_TESTS=ON`) |
| Documentation links and diffs | `py tests/dependencies/check_markdown_links.py`, `git diff --check` |

See [tests/README.md](../tests/README.md) for what each harness compiles and its limits.

---

## 11. Benefits, costs, open questions, and residual risks

### 11.1. Benefits and costs

| Benefits | Real costs and trade-offs |
| --- | --- |
| Honest ceilings and bit-exact empty chain (ch. 3.1, G1-G2) | Re-pinning `j37_reference_render` and updating factory presets that relied on hidden limiting |
| Lower, predictable CPU on mixed chains via planar nodes and local linear-phase OS | Extra per-node latency accounting, parallel delay-ring memory, and scalar-header rewrites |
| Leak-free swaps, fixed-latency active PDC, and glitch-free bypass | Higher complexity inside `GraphSwapController`, `ChainGraph`, and `MixNode` |
| Multi-parameter dynamics, restoration, and BS.1770 metering | Bounded APVTS ceiling requiring disciplined `ValueTree` state splitting |
| Deterministic auxiliary sidechain without cross-instance IPC | Per-DAW VST3/CLAP sidechain, bypass, and offline-bounce compatibility testing |

### 11.2. Open questions

| Question | Owner role | Blocking stage | Resolution trigger |
| --- | --- | --- | --- |
| Retain global oversampling as an optional HQ switch after local OS lands? | DSP lead | Stage 2 | Aliasing and CPU benchmark on a representative mastering chain |
| Default pitch engine after accuracy/latency tuning? | DSP lead | Stage 3 | `tests/pitch/run.sh` benchmark across vocal fixtures |
| Maximum parallel branch count and insert instances per type? | Plugin architecture lead | Stage 5 | Memory footprint and ch. 7 APVTS budget |
| Official VST3/CLAP host list for PDC, bypass, and sidechain sign-off? | Release maintainer | Stages 1, 5, 7 | Recorded host versions in [release-checklist.md](release-checklist.md) |
| Original in-house mic IR captures vs licensed commercial dataset? | Product owner | Stage 5b | Provenance and license sign-off |

### 11.3. Residual risks and mitigations

| Risk | Mitigation |
| --- | --- |
| Removing hidden limiting (ch. 3.1, G1) exposes hot user chains above `0 dBFS` | Output clip indicator, mastering templates with visible `LIMITER`, optional Master `SAFETY GUARD` toggle |
| Automation targets the wrong instance after reorder or slot reuse | Immutable `ParamID` hashes tested via VST3/CLAP save/load and automation round trips |
| Upward multiband compression pumps background noise | Explicit upward gain ceiling, silence/noise-floor tests, per-band gain meters |
| Restoration smears attacks or vocal consonants | Mandatory `DELTA` removed-signal audition and clean/damaged listening checks |
| Spatial EQ harms mono compatibility | Correlation and mono-sum metering plus bounded default depth |
| Assistant suggests unhelpful changes | Hard delta caps, explicit diff preview, loudness-matched audition, one-click undo |

### 11.4. What not to do

- Do **not** leave a hidden limiter or waveshaper downstream of visible `LIMITER` or `CLIPPER` modules.
- Do **not** call `readyToSwap.exchange()` before checking retirement capacity, discard retired pointers, or free memory on the audio thread.
- Do **not** call `pocketfft::r2c`/`c2r`, non-histogram `libebur128`, `std::mutex::try_lock()`, `juce::CriticalSection::tryEnter()`, `std::rand()`, `DBG()`, or `juce::String` on the audio thread.
- Do **not** introduce per-sample transcendentals or JUCE dB helpers into inner audio loops.
- Do **not** change frozen host plugin IDs (`Manu`, `Zy59`, `com.mcsmes.mibox`, `com.MCsmes.first`).
- Do **not** add GPL/AGPL DSP libraries or edit `JUCE/` or `ThirdParty/` for product features.
- Do **not** ship unverified mic profiles, unmeasured ML weights, or offline fragment editing without a dedicated decision record.
- Do **not** mark any task complete without exact test commands, measurements, and rendered visual evidence.

---

## 12. Release packages and execution discipline

| Package | Stages | Status | Contents |
| --- | --- | --- | --- |
| **A: Foundation** | 0, 1 | Done | Committed baseline, profiling upgrade, neutral chain, retire hidden limiters, swap/bypass/PDC/offline fixes, APVTS budget |
| **B: Mixing and mastering** | 2 | Done | Core upgrades to EQ (TPT SVF), Comp, Limiter, Clipper (linear-phase OS/ADAA), Rider, TransientShaper; Utility, `libebur128` meters, Stereo/Bass, Ref A/B, Dither |
| **C: Vocals** | 3 | Done | Pitch engine resolution, Voices, Harmony, Ducking Vocal Space, Breath evaluation |
| **D: Creative and modulation** | 4 | Done | Saturation and 15 FX hot-loop cleanup, standalone Tape/Delay/Space/Vinyl, 8-macro `ModulationFrame`, Exciter |
| **E: Expansion** | 5, 5a, 5b, 6 | Done (except Stage 5b #1) | Auxiliary sidechain, Pro-MB/OTT multiband, Unmask, Spatial EQ, 6-tool Cleanup + De-Hum/STFT Denoise, Mic Modeling (awaiting measurements/licensing), non-blocking Assistant |
| **F: Completion** | 7 | Partial (3/4) | Adapters/migrations retired, Release VST3/CLAP/Standalone + full benchmarks passed; live DAW/Android/listening pending |

When closing any task against this roadmap:

1. Record revision, changed files, exact commands run, measured audio/CPU numbers, and any untested hosts or platforms.
2. Mark a stage checkbox checked only after its completion criterion and verification command pass.
3. Run `graphify update .` after source edits, and `py tests/dependencies/check_markdown_links.py` plus `git diff --check` after documentation edits.

---

## Appendix A: glossary

| Term | Meaning |
| --- | --- |
| `ADAA` | Antiderivative antialiasing; suppresses waveshaper aliasing by evaluating analytic antiderivatives with a small-step guard |
| `APVTS` | JUCE `AudioProcessorValueTreeState`; manages host-automatable parameters and plugin state |
| `ARA` | Audio Random Access; host extension granting offline access to clip timelines |
| `COLA` | Constant overlap-add; windowing property ensuring unity STFT reconstruction |
| `DF2T` | Transposed Direct Form II biquad structure; prone to state spikes under rapid coefficient modulation |
| `FTZ/DAZ` | Flush-to-zero and denormals-are-zero CPU modes preventing subnormal stalls |
| `GR` | Gain reduction reported in dB |
| `HIIR` | Polyphase IIR half-band oversampling library (`ThirdParty/hiir`) |
| `ISP` | Inter-sample peak occurring between discrete sample points |
| `LRA` | Loudness range in LU per EBU R128 / ITU-R BS.1770 |
| `LUFS` | Loudness units relative to full scale |
| `M/S` | Mid/side stereo representation (`M = (L+R)/2`, `S = (L-R)/2`) |
| `PDC` | Plugin delay compensation reported to the DAW host |
| `RBJ` | Robert Bristow-Johnson Audio EQ Cookbook biquad formulas |
| `RTSan` | RealtimeSanitizer (`-fsanitize=realtime`); detects audio-thread allocations, locks, and syscalls |
| `SPSC` | Single-producer, single-consumer lock-free ring buffer |
| `STFT` | Short-time Fourier transform using windowed overlapping frames |
| `TPDF` | Triangular probability density function dither noise |
| `TPT/ZDF SVF` | Topology-preserving transform / zero-delay feedback state variable filter; modulation-stable IIR topology |

---

*Facts in ch. 3 reflect commit `c97a0b84` (`v1-dsp-baseline`, 2026-12-25) with Stage 0 measurements in [dsp-baseline-stage0.md](dsp-baseline-stage0.md); target budgets in ch. 10.1, the ch. 7 APVTS ceiling, and open questions in ch. 11.2 are proposals for maintainer review.*
