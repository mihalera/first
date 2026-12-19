# MiBoX · Roadmap to a Modular Audio Studio

## 1. Product Goal

MiBoX is intended to become a general-purpose environment for mixing, mastering, vocal processing, and creative sound design. Users build a chain from independent modules, choose a ready-made workflow, and control each stage individually.

The tape machine no longer defines the architecture, default sound, or appearance of the product. Tape saturation, noise, and pitch instability remain available as separate creative modules or a ready-made combination. A clean, empty chain should pass the signal without coloration when output protection is disabled.

References by purpose

| Reference | What to take as a reference | Result in MiBoX |
| --- | --- | --- |
| Ozone | Mastering sequence, loudness measurement, equalization, stereo processing, and peak limiting | A mastering-bus workspace with controlled output |
| Neutron | Track-level modules, dynamic equalization, compression, and masking management | A mix builder for instruments and buses |
| Nectar | Voice processing, de-essing, pitch correction, harmonies, and space | A vocal toolkit with manual controls and suggestions |
| RC-20 Retro Color v2 | Independent creative effects, reordering, shared intensity, and repeat processing | A creative section with saturation, noise, modulation, and degradation |
| Xfer OTT | Expressive upward and downward multiband compression | A multiband dynamics preset with separate intensity controls for both directions |
| FabFilter Pro-MB | Freely placed bands, compression and expansion, detector control, and stereo linking | Precise multiband processing with independent bands and metering |
| iZotope RX 12 | Noise, click, and hum removal, spectral editing, and defect analysis | A separate restoration section with a limited set of real-time modules |
| RiverFlux Audio Spatial EQ | Per-band depth, dynamics, and M/S equalization | Spatial control of bands in the shared EQ |
| Universal Audio Hemisphere Mic Collection | Microphone model selection, proximity effect, angle, and filters | A microphone modeling module with profiles and manual controls |

These references guide the feature set. MiBoX algorithms, names, interface, and presets are developed independently. Full parity with every product is outside the scope of the first release.

### 1.1. Delivery Scope

The first usable modular release includes a clean chain, EQ, compression, gating, de-essing, saturation, clipping, limiting, and output metering. It includes editing, automation, preset recall, and host validation for the modules it ships.

The expansion packages add vocal tools, creative effects, multiband dynamics, spatial EQ, streaming restoration, microphone profiles, and the assistant. Each package has its own acceptance gate. Spectral fragment editing, source separation, dual-capsule modeling, and cross-instance communication remain research items until their integration and quality are demonstrated.

The release scope is a set of independently usable packages. A feature is included only when its audio path, controls, state, and tests are ready. Experimental features stay out of default templates.

Sources describing the products — [Ozone](https://www.izotope.com/products/ozone-advanced?tab=features), [Neutron](https://izotope.com/products/neutron), [Nectar](https://izotope.com/products/nectar), [RC-20 v2](https://support.xlnaudio.com/hc/en-us/articles/40377279553949-Update-RC-20-Retro-Color-v2), [Xfer OTT](https://xferrecords.com/freeware), [FabFilter Pro-MB](https://www.fabfilter.com/help/pro-mb/intro/about), [iZotope RX 12](https://izotope.com/products/rx-standard), [Spatial EQ](https://riverfluxaudio.com/spatialeq), [Hemisphere](https://help.uaudio.com/hc/en-us/articles/18739731158932-Hemisphere-Mic-Collection-Manual). The compression approach used by OTT is also described in this [review](https://www.production-expert.com/production-expert-1/free-plugin-xfer-records-ott).

## 2. Principles of the New Product

- **Clean start.** A new instance opens with an empty or neutral chain. No creative effect is enabled automatically.
- **Independent modules.** EQ, compression, saturation, vocal processing, and space work without a mandatory tape path.
- **One builder.** Users add, remove, duplicate, reorder, and automate modules within defined limits.
- **Separate workflows.** Mixing, Mastering, Vocal, and Creative offer different starting chains and meters. They share the same algorithms.
- **Controlled sound.** Each module has bypass, a clear level control, relevant meters, and predictable behavior when parameters change.
- **Freedom to change.** MiBoX is in development and has no users relying on old sessions. The new state format and parameters can change without support for previous versions.
- **Bounded resources.** The audio callback does not allocate memory, wait for other threads, or read files. The cost of expensive modules is measurable.

## 3. Current Foundation and Gaps

| What exists | Where it lives | How to use it |
| --- | --- | --- |
| Central path with tape stages and post-processing | `Source/ProcessorSignalPath.cpp`, [signal path](signal-path.md) | Replace the route with a graph of independent modules. Remove tape dependencies that are no longer needed. |
| Module order, insert zones, repeated instances | `Source/Graph/ChainModel.h`, `ChainNode.h`, `InsertRackEngine.h` | Verify the graph's actual capabilities and gradually make it the primary route. There are currently nine base containers, separate saturation types, and six insert types. |
| Graph publication across threads | `Source/Graph/GraphSwapController.h` | Keep preparation outside the audio thread. Check shared nodes, the retirement queue, and transitions. |
| EQ, compressors, protection, modulation | `Source/DSP/ParametricEq.h`, `ThreeBandEq.h`, `StandardCompressor.h`, `SafetyLimiter.h`, `FxRack.h`, `Fx/` | Identify which algorithms already meet the requirements for independent modules. Extend them where measurements show a need. |
| Voice and pitch | `Source/DSP/PitchTracker.h`, `CorrectorStage.h`, `RealtimePitchShifter.h`, de-esser in `Fx/` | Move vocal capabilities into ordinary modules with their own parameters, latency, and tests. |
| Space, impulse responses, models | `DattorroRoom.h`, `IrStage.h`, `NeuralStage.h`, `RateBridge.h` in `Source/DSP/` | Reuse preparation and processing. Clarify ownership of files, tails, and instance state. |
| Automation and presets | `Source/ParameterTable.cpp`, `ProcessorStateFormat.h`, `ProcessorPresets.*` | Design IDs, presets, and the state format for the new graph. The current format is version 8. Obsolete fields and migrations may be removed. |
| Meters and tests | `LoudnessMeter.h`, `SpectrumAnalyser.h`, [test list](../tests/README.md) | Use them as the basis for metering and verify where values are captured after the final output stage. |

The main gap is that modular ordering already exists, while part of the audio and control path still runs through special tape-machine branches. Before moving each stage, verify its actual call site, latency, and state-saving rules.

## 4. Target Architecture

```text
Host input
  → input gain and metering
  → ordered list of independent modules
      EQ → compressor → de-esser → saturation → space …
  → output gain and selected protection
  → output metering
  → host output
```

The order within the list is flexible within verified rules. For example, the mastering limiter goes after all modules that can increase level. Bypassing output protection must be explicit. The output-protection position contains a visible limiter when enabled. Avoid applying a second hidden limiter after the chain.

### 4.1. Module Contract

Each module has a stable type, instance ID, state version, its own parameters, and independent DSP state. Preparation receives the sample rate, maximum block size, and channel count. Processing receives a buffer, tempo context, a detector bus when available, and parameter values. Reset defines what happens to history and tails.

The contract also describes latency in engine samples, channel limits, MIX support, bypass, tails, and available meters. Calculate host latency using the engine rate and resamplers. Add new nodes through the existing `ChainNode` and `ChainGraph`, extending them only for required capabilities.

### 4.2. Order and Ownership

- Each instance owns its filters, envelopes, and buffers. Two compressors have independent state.
- The graph describes order and routing. Publication, preparation, and retirement have defined ownership across threads.
- A transition between graphs must not advance shared state twice. Test approaches with separately prepared states or a dedicated transition for tails and latency.
- Define a bounded policy for a full retirement queue without losing pointers or freeing memory on the audio thread.
- Define bypass, spillover, and hard-reset modes for modules with tails. Make their behavior visible to users.
- Multiband modules own their crossovers. Check summed phase, reconstruction, and behavior when frequencies are automated.

The current `ChainGraph` stores non-owning node pointers and skips bypassed nodes when summing latency. `GraphSwapController` crossfades old and new graphs for one block and has a fixed retirement ring. Stage 1 must establish ownership and a full-ring policy before relying on swaps for arbitrary chains.

- Build and prepare graph snapshots off the audio thread. Each concurrently rendered graph must own independent mutable DSP state or use a proven transition that processes shared state only once.
- Publish only fully prepared snapshots. Check retirement capacity before accepting a replacement on the audio thread. If capacity is exhausted, keep processing the active graph and leave the replacement owned by the publication mechanism until it can be accepted. Never delete a graph on the audio thread or discard its pointer. Reclaim retired snapshots off-thread.
- Align old and new outputs during transitions and test the maximum supported block size. Define behavior for empty and oversized blocks, rapid edits, and shutdown with pending snapshots.
- Decide which parameter changes update a running node and which require a new snapshot. Prepare buffers and filters before publishing; send continuous values through bounded, real-time-safe controls.

### 4.3. Sample Rate and Latency

The main graph runs at the host sample rate. Expensive nonlinear stages may use local oversampling after quality and cost are checked. Determine whether global oversampling is needed from measurements of the new graph.

Parallel branches and MIX require latency alignment. Check transitions between quality modes, bypass, and reordering. Reported host latency must match the actual output, including fractional-delay rounding.

Choose a fixed reported latency for each prepared graph configuration where practical. A bypassed module must preserve that latency through its dry path. If a configuration changes the total, define when the host is notified and how playback resumes. Test hosts that defer or ignore live latency changes.

For the first release, keep latency-changing quality modes fixed during playback unless the host's supported reconfiguration behavior is verified. Bypass and MIX must use the same declared delay. The existing graph skips bypassed nodes when summing latency, so this policy needs a processor-level test before it is enabled.

Track latency in host samples at the processor boundary and engine samples inside nodes. Include resampling, lookahead, and parallel-path compensation in the conversion. Separate intentional effect tails from algorithmic latency.

### 4.4. Routing and Channel Layout

Start with a serial mono/stereo chain and explicit input/output gain. Keep the output protection position visible and prevent a mastering template from placing gain-changing effects after its final limiter.

The current processor declares a main input and output. Add an optional sidechain bus only when its layout, channel mapping, and disconnected behavior are defined. Start parallel routing after serial latency and state ownership are verified. Limit the first parallel graph to acyclic split-and-merge paths with a declared mix law and delay compensation.

| Case | Initial behavior |
| --- | --- |
| Mono input | Process as mono unless a module explicitly supports stereo output and the host layout permits it. |
| Stereo input | Preserve channel order and expose M/S only on modules that support it. |
| Disconnected sidechain | Show the disconnected state and use a documented fallback per module. Never read an absent bus. |
| Unsupported layout | Reject the layout during host negotiation or disable the unsupported feature with a visible status. |

### 4.5. User Interface

Use the existing editor shell and renderer adapters where they fit the new workflow. The primary view shows input/output meters, chain order, module selection, bypass, and a focused control panel. Remove the tape deck as the default product view when the clean chain becomes primary.

- Expose add, remove, duplicate, reorder, undo/redo, and preset recall through keyboard-accessible controls with clear labels.
- Show active routing, gain reduction, latency, and unavailable controls for the selected module. Publish bounded meter snapshots to the editor.
- Keep A/B level matching outside saved effect parameters. Check layout and legibility at supported window sizes and display scales.
- Provide a simple view for common controls and an expanded view for detailed settings. Both views edit the same state.

### 4.6. Audio-Thread and Host Boundaries

- The audio callback consumes prepared state and bounded parameter updates. It performs no allocation, file I/O, blocking, UI calls, or destruction of retired graphs.
- Handle variable and zero-length blocks. If a host exceeds the prepared capacity, use a documented bounded fallback and request re-preparation off the audio thread.
- Serialize topology edits and resource loading on a non-audio thread. Treat host state restoration as potentially concurrent with processing. Validate and prepare a complete replacement before publishing it.
- Publish meters and status through bounded snapshots. The editor may be closed or absent during processing.
- Report latency through the processor. Test bypass, quality changes, transport resets, sample-rate changes, and offline rendering against the actual signal path.
- Exercise graph replacement under rapid edits and shutdown. A full retirement queue must defer publication or retain the outgoing graph until it can be reclaimed safely.

## 5. Module Catalog

The statuses in the tables describe planned priority. A related class in the code does not establish that a complete module is ready. Each module needs its own parameters, state, tests, and interface.

### 5.1. Tone and Dynamics

| Module | Capabilities | Priority |
| --- | --- | --- |
| Parametric EQ | Bell filters, shelves, HP/LP, spectrum analysis, stereo and M/S | Core |
| Dynamic EQ | Threshold- or envelope-driven band gain, internal detector | Core |
| Compressor | Threshold, ratio, knee, attack, release, makeup, stereo link, MIX | Core |
| Gate / Expander | Threshold, hysteresis, hold, attack, release, attenuation range | Core |
| De-esser | Sibilance detector, frequency and width, split-band or broadband attenuation | Core |
| Multiband Dynamics | Crossovers, upward and downward compression and expansion, band solo and bypass, gain limits | Second |
| Transient Shaper | Attack and sustain control, bounded gain range | Second |
| Spectral Sculptor | Smooth attenuation of local spectral peaks | Experiment after the core |
| Unmask | Frequency-selective attenuation driven by another track | After external detector support |

### 5.2. Mastering and Metering

| Module | Capabilities | Priority |
| --- | --- | --- |
| Gain / Utility | Gain, pan, polarity, mono, M/S | Core |
| Limiter | Lookahead detector, ceiling, release, gain-reduction metering | Core |
| Clipper | Soft and hard curves, local oversampling, clipping control | Core |
| Metering | Peak, true peak, RMS, LUFS, loudness history, correlation, spectrum | Core |
| Stereo / Bass Control | Width, frequency-limited side channel, mono compatibility checks | Second |
| Reference | Local reference comparison and loudness matching | Second |
| Dither | Bit-depth and noise-shaping selection for final export | Separate mode after verifying the quantization point |

For the limiter, define the guaranteed sample-peak ceiling and the true-peak target separately. Check output after all modules and downsampling. Apply dither only where final quantization is known.

### 5.3. Vocals

| Module | Capabilities | Priority |
| --- | --- | --- |
| Vocal Level | Slow phrase-level leveling, gain limits | Second |
| Pitch | Key, scale, correction speed, depth, confidence threshold | Second |
| Voices | Voice copies with intervals, delay, and panning | Second |
| Harmony | Diatonic intervals, manual notes, MIDI when the host supports it | After validating Voices |
| Breath Control | Breath detection with gentle attenuation and protection for quiet phonemes | Experiment after collecting material |
| Dimension | Chorus, micro pitch, width, and frequency-selective side processing | Second |
| Vocal Space | Reverb and delay with tail ducking under the voice | Second |

Vocal modules should behave correctly on sibilants, silence, noise, and polyphonic input. Measure pitch accuracy, response time, artifacts, and latency. MIDI harmonies depend on the actual MIDI route in each format.

### 5.4. Creative Color

| Module | Capabilities | Priority |
| --- | --- | --- |
| Saturation | Independent curve types, drive, tone, MIX, and level compensation | Core |
| Exciter | Harmonics in selected bands, level, and filters | Second |
| Noise | Synthesized noise and user recordings, filters, signal following | Second |
| Wobble | Slow and fast pitch changes, controlled randomness | Second |
| Digital Degrade | Sample-rate and bit-depth reduction, digital dropouts | Second |
| Space / Echo | Room, plate, delay with filtering and creative repeat processing | Second |
| Grain | Granular texture, density, duration, feedback | Experimental |

The shared Creative intensity control should scale the contribution of selected modules. Define the behavior of noise, tails, and nonlinear effects at zero and intermediate values. Select MIX and send types explicitly.

### 5.5. Multiband Dynamics

OTT and Pro-MB define two workflows for one Multiband Dynamics engine. The first provides quick, expressive settings. The second provides precise control over individual ranges.

| Workflow | Controls | Implementation conditions |
| --- | --- | --- |
| Expressive compression | Three bands, separate upward and downward compression intensity, timing, input and output gain | Implement as an editable preset with shared controls. Limit quiet-signal gain and define behavior near the noise floor. |
| Precise band processing | Band frequency and width, threshold, ratio, knee, gain range, attack, release, solo, bypass | Start with crossovers and independent detectors. Define summation for freely placed and overlapping bands and check it with impulses and sweeps. |
| Detector and channels | Stereo link, M/S, internal or external sidechain, detector audition | Show the detector source for each band. When no external signal is connected, show the connection state and apply a defined mode. |
| Phase and latency | Minimum-phase mode as the initial implementation, lookahead as needed | Investigate linear-phase mode and dynamic filtering separately. Measure phase, ringing, latency, and cost before selecting an implementation. |

At neutral settings, the summed output must match the defined reconstruction response. Account for phase and latency in parallel MIX. The expressive compression preset must leave all changes available for editing.

### 5.6. Restoration

RX 12 is a reference for defect detection, noise reduction, and spectral work. Limit the first MiBoX release to streaming modules with defined latency.

| Module | Capabilities | Priority |
| --- | --- | --- |
| De-hum | 50/60 Hz fundamental or manual tuning, harmonics, attenuation depth | First prototype |
| De-click | Short-impulse detection, sensitivity, audition of the removed signal | Prototype with transient checks |
| Noise Reduction | Noise profile or adaptive estimate, frequency-dependent attenuation, depth limit | After measuring artifacts and latency |
| De-reverb / Breath Control | Tail or breath attenuation with checks for vocal damage | Experiment after the core |
| De-clip | Estimate clipped peaks, define recovery limits, compare with the original | Separate fragment-processing prototype |
| Spectral repair and source separation | Time-frequency selection, preview, possible separation models | Future fragment editor after a separate decision on format and resources |

Streaming modules should show the defect estimate and applied attenuation. Auditioning the removed signal helps reveal loss of useful audio. For fragment editing, define audio access, saving changes, and host support. Evaluate a separate editor or ARA integration later. Source separation requires a separate review of models, licenses, privacy, and resource use.

### 5.7. Spatial EQ

RiverFlux Spatial EQ combines frequency processing with per-band depth. Extend the shared Parametric EQ and Dynamic EQ in MiBoX with spatial parameters. Start with a small number of bands and check whether greater capacity is needed.

- For each band, provide frequency, gain, Q, Stereo/L/R/M/S selection, and depth. At zero depth, the band behaves as a conventional EQ.
- For boosts, investigate frequency-limited early reflections and widening. For cuts, provide a way to shift attenuation to the side signal while protecting the center. Define behavior at zero gain.
- Dynamic mode uses the shared EQ detector with threshold, range, attack, and release. Connect the external sidechain after the bus and routing contract in stage 5 is verified.
- Check mono, stereo, antiphase signals, mono compatibility, correlation, and latency. Early reflections must have a bounded tail and must not occur at zero depth.
- Start with a flat graph and a depth control. Consider a 3D view after checking whether it makes band control easier.

### 5.8. Microphone Modeling

Universal Audio Hemisphere Mic Collection is a reference for microphone sound selection, proximity effect, angle, and filters. Hemisphere is optimized for UA Standard Series microphones. Determine which source profiles can be reliably measured and used in MiBoX.

- Create an independent Microphone Model module with source and target profile selection, level compensation, bypass, and filters. When the source is unknown, offer clearly labeled general tonal profiles.
- Prototype proximity and angle changes from measured responses. Limit controls to the range supported by profile data. A single-channel recording does not contain full directional information about the sound field.
- Use original or properly licensed measurements. Document recording conditions, frequency response, phase, and maximum compensation gain. Check noise and filter stability.
- Consider dual-capsule models and polar-pattern control separately after defining input-channel requirements. The initial module works with mono or stereo input and makes no claim to recover missing spatial data.

## 6. Typical Workflows

| Mode | Starting chain | Main indicators |
| --- | --- | --- |
| Mixing | EQ → Compressor → optional Saturation | Spectrum, gain reduction, level |
| Mastering | EQ → Dynamics → Clipper → Limiter | LUFS, true peak, correlation, gain reduction |
| Vocal | Level → De-esser → Compressor → EQ → Space | Pitch, sibilance, dynamics, tail |
| Creative | Saturation → Wobble → Digital → Echo | Intensity, spectrum, tempo, and tails |
| Multiband | Multiband Dynamics → Gain | Per-band gain change, spectrum, peaks |
| Restoration | De-hum → Noise Reduction → optional De-click | Residual noise, removed signal, latency |
| Spatial | Spatial EQ → optional Vocal Space | Band depth, correlation, mono compatibility |
| Mic | Microphone Model → optional EQ | Source and target profiles, A/B level |

These are starting templates. Each can be edited. Create a separate template without modules for the empty state. Templates must not make hidden sound changes outside visible parameters.

Templates reference the same module types and parameter values available in the builder. Loading a template previews or clearly identifies the chain replacement and supports undo. Include a dry, level-matched comparison where practical.

## 7. Parameters, Presets, and State

1. Design the table of IDs, defaults, ranges, and automation for independent modules. Remove unnecessary tape-path parameters.
2. Add a new chain schema with instance IDs, order, types, and state versions. Store automation parameters within a predefined capacity. Verify stable slot assignments after reordering.
3. Define the new state format and clean-start values. Support and migration of previous sessions are unnecessary.
4. Check saving and loading current presets, repeated instances, unknown module types, missing files, and saving again. Unsupported state versions should produce a clear message.
5. Verify automation of the current ID set in VST3 and CLAP after reordering and removing modules.

### 7.1. Identity and Automation Policy

- Keep the host plugin identity unchanged during the refresh. The new internal state format may replace format 8 and its migrations while the product remains in development.
- Define a fixed, host-visible parameter layout at processor construction. Each automatable slot has stable IDs, ranges, defaults, and units. Store the module type and instance ID separately from the slot's position in the chain.
- Reordering moves the instance and its slot binding together. Duplicating allocates a new instance and slot. Removing a module disables its slot. Define and test how a newly assigned slot handles existing host automation before allowing reuse.
- Decide the slot capacity and supported module parameters from a prototype before freezing the layout. Surface capacity limits in the editor. Controls outside the host layout need an explicit non-automatable state policy.
- Serialize the chain order, slot bindings, module state, and required resource references together. Validate incoming state before publication. Missing resources and unsupported versions produce a visible recoverable status with a safe fallback.
- Test save/load and host automation through the processor interface, including duplicate, reorder, remove, slot reuse, and preset recall while playing.

## 8. Automation and External Signals

- Smooth continuous parameters. For discrete changes, define the application point and transition between states.
- Preserve an unambiguous connection between automation, slot, and parameter during reordering. Define the behavior when an automated module is removed.
- The initial internal sidechain uses a copy of the input or a defined graph point. Add bus support for external sidechains and check VST3, CLAP, and behavior without a connection.
- For Unmask, first implement an explicit detector-signal connection. Consider communication between plugin instances separately, with defined synchronization and behavior when the link is absent.
- For multiband processing, show detector selection for each band. Check mono, stereo, M/S, and the absence of an external bus signal.
- Add MIDI support for harmonies after checking event reception in formats and hosts. Without MIDI, the module works in manual or diatonic mode.

## 9. Assistant and Analysis

The assistant analyzes an audio fragment and suggests a chain, parameters, and an explanation. The initial version uses measured features such as loudness, peaks, spectrum, dynamics, and sibilance.

- Analysis modes for vocals, instruments, and the mastering bus have different goals and limits.
- Results include proposed changes, parameter limits, and a way to audition and undo them.
- Changes are applied after a user action. Analysis and suggestion generation do not block the audio callback.
- A/B comparison uses loudness and latency alignment. Verify that compensation does not change saved effect parameters.
- Evaluate machine-learning models after the basic assistant. Check quality, cost, privacy, and operation without the model for each one.

## 10. Implementation Stages

### 10.1. Dependencies and Checkpoints

| Stage | Depends on | Deliverable and checkpoint |
| --- | --- | --- |
| 0 | None | Baseline measurements, current routing and state inventory, and a test plan for the clean path |
| 1 | 0 | Serial graph, stable slot bindings, clean bypass, and save/load through the processor |
| 2 | 1 | Core mixing and mastering workflow with verified output protection, meters, and basic saturation |
| 3 | 1, 2 for dynamics | Vocal workflow with measured pitch latency and confidence behavior |
| 4 | 1, saturation from 2 | Independent creative modules with bounded tails and repeatable settings |
| 5 | 1, 2 | External sidechain, latency-aligned parallel routing, multiband processing, and spatial EQ |
| 5a | 1, 5 for optional routing | Streaming restoration prototypes with audio-quality and resource measurements |
| 5b | 1 | Microphone profiles with documented provenance and measured limits |
| 6 | 2, plus the modules it recommends | Auditionable, reversible suggestions and searchable templates |
| 7 | All stages included in the release | Host, build, state, and listening checks for the selected package |

Stages 3, 4, and 5b can proceed independently after their dependencies are met. Changes to the shared graph, host parameter layout, and state format require coordinated integration. Each checkpoint must leave the selected workflow usable and record any deferred features.

### 10.2. Execution Rules

- Work in vertical slices. Each module needs a DSP implementation, controls, state round trip, focused tests, and a processor-level check before it enters a default template.
- Run the smallest relevant checks during each slice. At a checkpoint, run the graph and processor checks, review measurements, and record remaining limitations.
- Establish numeric tolerances from baseline repeatability in stage 0. Record units, test signals, sample rates, and the reason for each threshold. Do not mark a quality gate passed without results.
- Keep a working serial path throughout the transition. Remove the mandatory tape path after the new path passes its checkpoint. No legacy-session migration is required.

### Stage 0 · Establish the Baseline

- [ ] Map all stages, parameters, latencies, buses, and state owners.
- [ ] Collect reference renders of neutral signals and current modules for algorithm comparison.
- [ ] Measure CPU cost, memory, peaks, and latency across block sizes and sample rates.
- [ ] Record defects and missing measurements in the baseline log.

**Completion criterion** — a reproducible baseline with commands, code revision, and results.

### Stage 1 · Clean Modular Path

- [ ] Add a new graph route with clean input and output.
- [ ] Make the empty chain transparent. Disable mandatory tape stages, coloration, and hidden automatic gain in the new mode.
- [ ] Connect Gain, EQ, and Compressor as independent instances.
- [ ] Implement adding, duplicating, removing, reordering, bypass, and MIX.
- [ ] Remove the mandatory tape path after verifying independent modules.

**Completion criterion** — the clean path works without tape, modules have independent state, and the current format passes save/load checks.

Deliver in this order

1. Add a processor-level test for the empty path and the existing host boundaries.
2. Prepare and publish a serial graph with owned state and a bounded retirement policy. Exercise rapid edits and shutdown.
3. Connect Gain, EQ, and Compressor to the editor and fixed automation slots. Verify duplication and reordering with distinct settings.
4. Save and reload the new state through the processor. Confirm the empty default, correct slot bindings, and reported latency before removing the mandatory tape route.

The checkpoint requires a working editor-to-audio-to-state round trip. Compare the empty path with the input and use an impulse to verify every reported delay.

### Stage 2 · Core Mixing Studio

- [ ] Add Dynamic EQ, Gate, De-esser, Limiter, Clipper, basic Saturation, and output meters.
- [ ] Define mono, stereo, and M/S support for each module.
- [ ] Add the internal detector and verify the frequency distribution of dynamic bands.
- [ ] Add Mixing and Mastering templates, A/B comparison, and loudness compensation.

**Completion criterion** — a typical mix and mastering bus can be assembled from independent modules, with peak limiting measured at the output.

Verify the limiter at the host output after any resampling. Test sample-peak and true-peak behavior separately, including transients and level increases before the limiter. Confirm that bypass and the visible protection setting match the rendered signal.

### Stage 3 · Vocal Studio

- [ ] Connect Vocal Level, Pitch, Voices, and Dimension.
- [ ] Add reverb and delay with tail ducking under the voice.
- [ ] Check correction on different voices, noise, and note transitions.
- [ ] Prototype Harmony and Breath Control. Implement them after confirming quality and cost.

**Completion criterion** — the vocal chain works without a special tape route, and latency and low-confidence detector behavior are documented.

Test voiced and unvoiced transitions, silence, vibrato, and pitch changes. Measure actual latency for every pitch mode. Define a stable fallback when pitch confidence is low, and verify that the host receives the correct latency.

### Stage 4 · Creative Section

- [ ] Make saturation, Noise, Wobble, and Digital Degrade independent modules.
- [ ] Add shared intensity, tempo synchronization, filters, and randomness control.
- [ ] Implement Echo with selectable repeat processing and bounded feedback.
- [ ] Check Space, Grain, and ready-made creative chains for tail stability.

**Completion criterion** — creative effects can be added and reordered without compromising the independence of the rest of the chain.

Check deterministic results for a fixed random seed, feedback limits, and tail behavior on bypass and reset. Verify the shared intensity control at zero, midpoint, and full scale.

### Stage 5 · Buses and Advanced Processing

- [ ] Add external sidechain support and check detector disconnection in supported hosts.
- [ ] Implement Multiband Dynamics, Transient Shaper, and Stereo / Bass Control.
- [ ] Prototype Unmask and spectral processing with reference measurements.
- [ ] Add spatial parameters to the shared EQ. Check early reflections, side-signal cuts, automation, and mono compatibility.
- [ ] Add latency alignment for parallel branches and constrain the allowed graph structure.
- [ ] For Multiband Dynamics, check crossover reconstruction, compression in both directions, quiet-signal gain limits, and frequency automation.
- [ ] Add an expressive compression preset and individual band controls. Measure phase, latency, and cost before adding alternative phase modes.

**Completion criterion** — buses and parallel routes are reproducible, with no cycles or unaligned branches.

Test connected and disconnected sidechains in each supported desktop format. Use impulse and null tests for split-and-merge routes. Check band crossover movement, M/S behavior, and spatial depth at zero before enabling the advanced templates.

### Stage 5a · Restoration

- [ ] Collect clean/damaged audio pairs with hum, noise, clicks, and clipped peaks. Add real defect recordings for listening.
- [ ] Prototype De-hum, De-click, and Noise Reduction separately. Measure residual defects, loss of useful signal, latency, and cost.
- [ ] Add removed-signal audition and loudness-matched A/B. Check voice, percussion, and quiet fragments.
- [ ] Evaluate De-clip and spectral repair on fragments. Determine whether a separate editor is needed and check available host integration options.

**Completion criterion** — streaming modules pass measurements and listening checks on reference examples. Fragment processing has documented quality limits, audio access, and a decision on further implementation.

### Stage 5b · Microphone Modeling

- [ ] Collect or license profile measurements and define their conditions of use.
- [ ] Implement source and target profile selection, level compensation, and A/B comparison.
- [ ] Check proximity and angle on measured recordings. Limit controls where data is insufficient.

**Completion criterion** — frequency response, phase, noise, and latency are measured. Profiles are checked on reference recordings at matched loudness.

### Stage 6 · Assistant and Workflow

- [ ] Add analysis, suggestions, and preview of changes.
- [ ] Implement a workflow template library, search, and module-state saving.
- [ ] Check undo/redo, locking selected parameters, and transferring settings between chains.
- [ ] Measure whether recommendations help on reference examples and whether they are easy to undo.

**Completion criterion** — users see proposed changes, control their application, and can restore the previous state.

Run recommendations against a curated set of vocals, instruments, and buses. Record the input, proposed changes, measured outcome, and listening review. Verify undo restores both audio settings and the chain structure.

### Stage 7 · Complete the Transition

- [ ] Remove obsolete migrations, presets, and tests that apply only to the previous route. Update reference renders of the new graph.
- [ ] Remove dependencies of the new route on tape parameters and obsolete containers.
- [ ] Remove the old route's code and unused resources after confirming that new modules do not depend on them.
- [ ] Profile, listen, and verify hosts and target builds. Update documentation and the code graph.

**Completion criterion** — the new path is the only standard route, obsolete dependencies are removed, and current state and automation are verified.

### 10.3. Decisions to Record Before Implementation

| Decision | When | Evidence required |
| --- | --- | --- |
| Slot capacity and parameter mapping | Stage 1, before freezing the host layout | Prototype duplicate, reorder, removal, and slot reuse with recorded host automation. Record capacity limits and the UI behavior at capacity. |
| Graph ownership and retirement | Stage 1, before enabling live topology edits | Stress rapid publication, a full retirement queue, empty blocks, and shutdown. Show that every graph is reclaimed off the audio thread. |
| Latency policy | Stage 1 for serial processing, stage 5 for parallel routing | Measure impulse delay for active and bypassed nodes, transitions, and resampling. Record host notification behavior for each supported format. |
| Multiband phase modes | Stage 5, after the initial crossover prototype | Compare reconstruction, phase, ringing, delay, and CPU cost. Select additional modes only when the measurements justify them. |
| Restoration and microphone resources | Stages 5a and 5b, before shipping profiles or models | Record data provenance, license terms, resource size, runtime cost, and fallback behavior. Keep unverified profiles and models out of release packages. |
| Fragment editing and source separation | After streaming restoration passes its checkpoint | Document host access, persistence, model requirements, quality results, and a separate delivery decision. |

Record each decision and its evidence in the execution log. If a decision remains open, keep the dependent feature out of the release and identify the next experiment.

## 11. Quality Measurement

| Area | Method | Initial acceptance condition |
| --- | --- | --- |
| Transparency | Impulse, noise, and music through an empty graph | Bitwise equality where no processing is active |
| EQ | Sweep, impulse, high Q, frequencies near Nyquist | Stable coefficients, measured magnitude and phase |
| Spatial EQ | Mono, stereo, antiphase, impulse, 0 and 100% depth | Conventional EQ at zero depth. Correlation, mono compatibility, tail, and latency are measured. |
| Microphone models | Reference recordings and sweeps for known profiles, different distances and angles | Response error, noise, phase, and latency are measured. Level compensation is checked. |
| Dynamics | Level steps, hits, quiet signals, stereo pairs | Matches curves, timing, and stated channel linking |
| Multiband dynamics | Impulse, sweep, tones near crossovers, noise, stereo and M/S | Reconstruction, phase, latency, and per-band gain change are measured. Noise amplification is bounded. |
| Restoration | Clean/damaged pairs, real defect recordings, removed-signal audition | Defect attenuation, loss of useful signal, latency, and listening results are recorded. Thresholds are set per module. |
| Saturation | Two tones, sweep, high-frequency reference | Harmonics, DC, and aliasing recorded for each quality mode |
| Limiter | Impulses, high-frequency signals, active modules before output | Sample-peak and true-peak ceilings measured at host output |
| Pitch | Stable tone, vibrato, note changes, noise | Pitch accuracy in cents, latency, and response to low confidence are known |
| Space | Impulse, T60, tempo changes, bypass | Duration in seconds and tail behavior match the description |
| Graph | Reordering, duplicates, frequent changes, MIX 0 and 100% | Independent state, aligned branches, no uncontrolled dropouts |
| Performance | Block time, p95, p99, memory, transitions | Zero allocations and locks in the audio callback. Set the target headroom on baseline machines. |

For numeric tolerances, first measure repeatability on supported compilers. Set aliasing and loudness thresholds by scenario. Accept new references after reviewing sound changes and reasons for deviation.

## 12. Test Matrix

- Host rates of 44.1, 48, 88.2, 96, and 192 kHz.
- Blocks of 16, 64, 256, 512, 1024, and 2048 frames, plus variable and empty blocks.
- Mono, stereo, antiphase, one active channel, silence, and strong transients.
- Empty graph, single module, long chain, duplicates, bypass, automation, and reordering.
- Oversampling modes, available resampler implementations, missing and replaced external files.
- Supported VST3 and CLAP hosts, Android Standalone, sample-rate changes, and session reopening.

Run the short set on each change. Run the extended set, loudness-matched listening, and profiling before merging large changes and before release.

### 12.1. Acceptance Signals

| Scenario | Required evidence |
| --- | --- |
| Empty chain and bypass | Bitwise comparison for an unchanged, zero-latency path. For a latency-preserving bypass, compare against the appropriately delayed input. |
| Graph edits | Distinct instances retain their settings through duplication and reordering. Stress tests cover full retirement storage, rapid edits, and shutdown. |
| Latency and parallel routing | Impulse timing matches the host-reported delay. A unity split-and-merge path matches its declared reconstruction response after alignment. |
| Automation and state | Recorded automation targets the intended instance after edits and reload. Invalid state and missing resources produce a visible, safe fallback. |
| DSP stability | Silence, extreme legal parameter values, and rapid automation produce finite output without uncontrolled growth. |
| Real-time safety | Instrument the callback for allocations and blocking operations. Check variable and empty blocks and processing without an editor. |
| Host and platform | Exercise supported desktop formats in real hosts and Android Standalone on its target device or emulator. Record the host and platform versions. |

Set numerical tolerances and performance budgets from stage 0 measurements. Record the signal, units, rate, block size, and reference machine with each result. Listening reviews use level-matched examples and include a note on audible artifacts.

## 13. Existing Check Routes

| Change | Initial check |
| --- | --- |
| EQ and graph | `bash tests/eq/run.sh`, `j37_processor_boundary_tests` |
| Dynamics and protection | `bash tests/limiter/run.sh`, `bash tests/gain/run.sh`, `bash tests/phase/run.sh` |
| Multiband processing and restoration | Add tests of the actual modules for crossovers, detectors, latency, and paired audio. Initial dynamics and phase checks are listed above. |
| Spatial EQ and microphone models | Add tests for spatial-band mono compatibility and latency, and compare profiles with reference measurements. |
| Creative effects | `bash tests/fx/run.sh`, `bash tests/dsp/run.sh` |
| Pitch and models | `bash tests/pitch/run.sh`, `bash tests/neural/run.sh` |
| Space | `bash tests/reverb/run.sh`, `bash tests/mix_crossfader/run.sh` |
| Parameters and state | `python tests/parameters/check_parameters.py`, `bash tests/state/run.sh`, `python tests/presets/check_presets.py` |
| Whole processor | `j37_reference_render --check`, `j37_parameter_audio_tests`, `j37_processor_boundary_tests` |
| Quality and cost | `j37_oversampler_alias`, `j37_oversampler_null`, `j37_process_block_profile` |

CMake render and profiling targets require configuration with `-DJ37_BUILD_TESTS=ON`. See [tests/README.md](../tests/README.md) for details and limitations. For new features, extend tests of the actual modules and end-to-end path. Check headers with `bash tests/dsp/check_headers_juce.sh` after moving DSP.

### 13.1. Checkpoints and Evidence

For a documentation-only edit, run `python tests/dependencies/check_markdown_links.py` and `git diff --check`. For code changes, select focused checks from the table and [tests/README.md](../tests/README.md).

For processor-level checkpoints, configure the opt-in test build and build the relevant targets. Configuration may fetch the test dependencies.

```powershell
cmake -S . -B build-tests -DJ37_BUILD_TESTS=ON
cmake --build build-tests --config Release --target j37_graph_node_tests j37_processor_boundary_tests j37_parameter_audio_tests j37_reference_render
ctest --test-dir build-tests -C Release --output-on-failure -R "graph_nodes|processor_boundaries|parameter_audio|reference_render"
```

The reference render checks pinned audio from the current implementation. Review and intentionally update pins when sound changes. Profiling results are informational and require a recorded machine and configuration. These checks do not replace a plugin build or host listening tests.

For release candidates, build the intended plugin formats using the [release checklist](release-checklist.md). Verify loading, automation, state recall, bypass, latency, and playback in the selected hosts. Record any unavailable platform or host checks as open items.

## 14. Risks and Responses

| Risk | Action |
| --- | --- |
| The new route has hidden coloration | Check empty-graph transparency and module independence |
| Modules have hidden tape dependencies | Check each module in the clean graph with a unity signal |
| Latency changes on bypass or reordering | Measure impulses, align branches, and check host reports |
| A node advances state twice during a transition | Check graph ownership and tails with a reference signal |
| Automation controls a different instance | Use stable slot IDs and test reordering with save and restore |
| Excessive CPU load | Measure each module and a heavy chain, then optimize from profiles |
| Upward compression amplifies noise | Limit gain, check silence and quiet tails, and show band gain changes |
| Restoration damages attacks or voice | Audition the removed signal, check reference pairs, and limit intensity |
| Spectral editing needs access to fragments | Evaluate editor format, host integration, and cost before implementation |
| Spatial widening harms mono compatibility | Check correlation and summed channels, and limit band depth |
| A microphone profile amplifies noise or assumes an unknown source | Limit compensation, label general profiles, and verify measurements |
| The assistant suggests poor processing | Limit changes, show them, and allow audition and undo |

## 15. Release Packages

1. **A · Foundation** — stages 0–1. Clean path, EQ, compressor, and state saving.
2. **B · Mixing and Mastering** — stage 2. Dynamic EQ, protection, meters, and templates.
3. **C · Vocals** — stage 3. Correction, voice layers, and space.
4. **D · Creative** — stage 4. Independent effects and repeat control.
5. **E · Expansion** — stages 5, 5a, 5b, and 6. Buses, multiband and spatial processing, verified streaming restoration modules, microphone models, and the assistant. The fragment editor has a separate release decision.
6. **F · Completion** — stage 7. Remove the obsolete route and verify the new state and builds.

Each package has separate acceptance criteria and a way to return to the previous state. Estimate schedules after measuring stage 0 and prototyping the new graph.

## 16. Execution Log

For each task, record the revision, changed files, commands, measurement results, tested hosts, and open questions. Mark an item complete after confirming its criterion. If a check is unavailable, record the reason and remaining work.

After code changes, run `graphify update .`. Before release, review the [release checklist](release-checklist.md), licenses, and validation results on target platforms.
