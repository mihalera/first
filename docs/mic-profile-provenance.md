# Microphone Profile Provenance and Release Gate

- **Related roadmap:** [dsp-refresh-plan.md](dsp-refresh-plan.md) (Stage 5b)
- **Implementation:** `Source/DSP/MicModelProcessor.h`

## Release Policy

In default Release builds (`MIBOX_ENABLE_EXPERIMENTAL_MIC_PROFILES = 0`),
`MicModelProcessor::getAvailableProfiles()` exposes **only** the
`Neutral Reference` identity profile. Unverified prototypes, profiles without a
documented `provenanceRef`, or profiles whose measured noise floor exceeds
`-70 dBFS` are blocked by `MicProfile::isProfileAllowedInRelease()`.

## Required Intake Protocol for New Profiles

Before marking any microphone profile `MicProvenance::verifiedMeasurement`,
record the following evidence:

1. **Measurement Conditions**
   - Anechoic chamber or documented nearfield capture geometry (distance in cm,
     on-axis angle, reference SPL in dB).
   - Reference measurement microphone ID and calibration certificate date.
   - Preamp model, gain setting, sample rate (`>= 96 kHz`), and verified linear
     headroom.
2. **Phase & Noise Verification**
   - Documented minimum-phase extraction / phase-coherence check.
   - Measured self-noise floor `<= -70 dBFS` (A-weighted or broadband).
3. **Provenance & Licensing**
   - Written ownership or commercial license record referenced verbatim by
     `MicProfile::provenanceRef`.
4. **Quantitative Acceptance Gate (ch. 10.1)**
   - Composite magnitude error `<= +/- 1.5 dB` across `80 Hz - 16 kHz`.
   - Net compensation boost capped at `<= +12.0 dB` (enforced in code).
   - Loudness matched within `+/- 0.25 dB` at `1 kHz` when `levelMatch` is on.
