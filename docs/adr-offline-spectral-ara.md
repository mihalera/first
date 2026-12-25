# ADR: Defer Offline Spectral Fragment Editing and ARA Integration

- **Status:** Accepted (deferred out of MiBoX V2 real-time plugin scope)
- **Date:** 2026-12-25
- **Related roadmap:** [dsp-refresh-plan.md](dsp-refresh-plan.md) (Stage 5a)

## Context

MiBoX Stage 5a delivers real-time streaming restoration across VST3, CLAP, and
Android Standalone:

- Zero-transcendental `FxDynamics.h` (`Gate`, `DeEsser`, `AntiSpike`, `DeHarsh`,
  `DeBox`, `MouthDeClick`) with multi-parameter `Settings` and `DELTA` audition.
- `DeHumProcessor.h` (50/60 Hz + harmonics notch bank with adaptive pitch
  tracking and depth cap).
- `SpectralDenoise.h` (pre-planned radix-2 STFT denoiser with COLA `sqrt-Hann`
  windowing, learn profile, adaptive floor, floor cap, and `DELTA`).
- `RestorationPrototypes.h` (`DeReverbPrototype` and `DeClipPrototype`).

Offline spectral lasso/fragment repair (RX-style canvas editing) requires random
access to full host clip timelines via ARA2/ARA3 or a standalone audio-editor
document model.

## Decision

Defer offline spectral fragment editing and ARA2/ARA3 integration to a separate
future milestone. Do **not** pull the ARA SDK or timeline ownership into the
real-time MiBoX V2 plugin targets.

## Consequences and Trade-offs

- **Kept clean:** VST3, CLAP, and Android Standalone share one deterministic
  real-time processing contract with bounded latency and memory.
- **Avoided fragmentation:** CLAP does not yet have a universally deployed ARA
  host extension, and Android Standalone has no DAW clip timeline.
- **Avoided bloat:** No additional SDK dependency, license review, or large
  off-thread spectral spectrogram cache inside plugin instances.
- **Revisit triggers:** Re-evaluate only if a standalone MiBoX Editor companion
  app is greenlit, or when VST3 and CLAP share a stable, widely supported
  timeline extension with verified host demand.
