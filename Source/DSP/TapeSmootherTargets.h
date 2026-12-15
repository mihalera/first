// =============================================================================
//  The smoother targets: one block's control values, clamped and defaulted.
//
//  This is a stage taken out of processTapeEngine(). What it moves is the
//  block's "smoother-feeding runs":
//  forty targets, each of which was a parameter read with a default beside a clamp
//  beside a setTargetValue call, spread over five prose-heavy sections of the
//  function. Here they are one function of one struct of raw parameter handles, so a
//  harness can hand it values and check every clamp, and the engine's own block is a
//  call plus forty assignments.
//
//  Every target is a pure function of the parameters: a clamp, a default for a
//  parameter the session predates, or a dB-to-gain conversion. Nothing here reads
//  engine state and nothing here can step the audio.
//
//  `std::atomic<float>*` is the type a JUCE AudioProcessorValueTreeState hands out
//  (`getRawParameterValue`), and it is standard C++, so a header in this directory
//  can take it without pulling JUCE in. The convention is stated in J37Math.h.
// =============================================================================
#pragma once

#include <atomic>

namespace j37targets
{

/** The block's raw parameter handles. A null pointer means "this session predates
    the parameter", which is why every target has a default in the function below
    rather than a zero from a missing read. */
struct Handles
{
    std::atomic<float>* tapeSource = nullptr;
    std::atomic<float>* valveSource = nullptr;
    std::atomic<float>* pentodeSource = nullptr;
    std::atomic<float>* triodeSource = nullptr;
    std::atomic<float>* transistorSource = nullptr;
    std::atomic<float>* foldSource = nullptr;
    std::atomic<float>* glassSource = nullptr;
    std::atomic<float>* transformerSource = nullptr;
    std::atomic<float>* digitalSource = nullptr;
    std::atomic<float>* sag = nullptr;
    std::atomic<float>* presence = nullptr;
    std::atomic<float>* cabinet = nullptr;
    std::atomic<float>* ampBias = nullptr;

    std::atomic<float>* transientAttack = nullptr;
    std::atomic<float>* transientSustain = nullptr;
    std::atomic<float>* transientMix = nullptr;
    std::atomic<float>* transientAttackTime = nullptr;
    std::atomic<float>* transientReleaseTime = nullptr;
    std::atomic<float>* neuralMix = nullptr;
    std::atomic<float>* irMix = nullptr;

    std::atomic<float>* preamp = nullptr;
    std::atomic<float>* distortion = nullptr;
    std::atomic<float>* flux = nullptr;
    std::atomic<float>* wear = nullptr;
    std::atomic<float>* mechanics = nullptr;
    std::atomic<float>* reverbMix = nullptr;
    std::atomic<float>* reverbSize = nullptr;
    std::atomic<float>* vinyl = nullptr;
    std::atomic<float>* vinylCrackle = nullptr;
    std::atomic<float>* vinylRumble = nullptr;

    std::atomic<float>* di = nullptr;
    std::atomic<float>* diLoad = nullptr;
    std::atomic<float>* diTransformer = nullptr;

    std::atomic<float>* inputEqLow = nullptr;
    std::atomic<float>* inputEqMid = nullptr;
    std::atomic<float>* inputEqHigh = nullptr;
    std::atomic<float>* outputEqLow = nullptr;
    std::atomic<float>* outputEqMid = nullptr;
    std::atomic<float>* outputEqHigh = nullptr;

    std::atomic<float>* noise = nullptr;
    std::atomic<float>* noiseLevel = nullptr;
    std::atomic<float>* stLink = nullptr;
};

/** The block's targets, in the shape the smoothers take them. */
struct Targets
{
    // All nine SOURCE amounts, so none of them can step the curve. The weights
    // themselves are applied inside the core from the SMOOTHED values, so moving a
    // SOURCE knob morphs the harmonics continuously rather than switching between
    // nine curves.
    float tapeSource = 1.0f;
    float valveSource = 0.0f;
    float pentodeSource = 0.0f;
    float triodeSource = 0.0f;
    float transistorSource = 0.0f;
    float foldSource = 0.0f;
    float glassSource = 0.0f;
    float transformerSource = 0.0f;
    float digitalSource = 0.0f;
    float sag = 0.0f;
    float presence = 0.5f;
    float cabinet = 0.0f;
    float ampBias = 0.5f;

    // The transient shaper and the neural stage's dry/wet pairs. -1..1 for the two
    // shaper amounts because they are bipolar controls, 0..1 for the mixes.
    float transientAttack = 0.0f;
    float transientSustain = 0.0f;
    float transientMix = 0.0f;
    // Detector time constants in MILLISECONDS. The defaults are the detector
    // the stage shipped with (2 ms fast, 120 ms slow), so a session that
    // predates the two knobs loads to exactly the old sound.
    float transientAttackTime = 2.0f;
    float transientReleaseTime = 120.0f;
    float neuralMix = 0.0f;
    float irMix = 0.0f;

    // Preamp, distortion, tape condition, reverb and vinyl - read once per block and
    // fed to smoothers, so none of them can step the signal.
    float preamp = 0.0f;
    float distortion = 0.0f;
    float flux = 0.5f;
    float wear = 0.0f;
    float mechanics = 0.0f;
    float reverbMix = 0.0f;
    float reverbSize = 0.4f;
    float vinyl = 0.0f;
    float vinylCrackle = 0.5f;
    float vinylRumble = 0.35f;

    // The DI box. A pad is a switch rather than a sweep and goes through no smoother,
    // so only these three are targets; the pad itself is read beside the stage.
    float di = 0.0f;
    float diLoad = 0.0f;
    float diTransformer = 0.0f;

    // The two equalisers' band gains, already converted from dB to linear: 0 dB is
    // exactly 1.0, which is what keeps a neutral EQ bit-for-bit transparent.
    float inputEqLow = 1.0f;
    float inputEqMid = 1.0f;
    float inputEqHigh = 1.0f;
    float outputEqLow = 1.0f;
    float outputEqMid = 1.0f;
    float outputEqHigh = 1.0f;

    // NOISE trims the floor on top of the formula's own figure: 0.5 is unity, so the
    // knob starts neutral and the stock's own character is unchanged unless the user
    // asks for a different floor. ST LINK: 1.0 is fully linked (one shared detector
    // per stage), 0.0 is fully unlinked (two independent detectors).
    float noiseTrim = 0.0f;
    float noiseLevel = 0.0f;
    float stLink = 1.0f;
};

/** Reads one block's controls and returns their clamped, defaulted targets. */
inline Targets readSmootherTargets (const Handles& handles) noexcept
{
    Targets targets;

    const auto load = [] (std::atomic<float>* handle, float fallback)
    {
        return handle != nullptr ? handle->load() : fallback;
    };

    targets.tapeSource = juce::jlimit (0.0f, 1.0f, load (handles.tapeSource, 1.0f));
    targets.valveSource = juce::jlimit (0.0f, 1.0f, load (handles.valveSource, 0.0f));
    targets.pentodeSource = juce::jlimit (0.0f, 1.0f, load (handles.pentodeSource, 0.0f));
    targets.triodeSource = juce::jlimit (0.0f, 1.0f, load (handles.triodeSource, 0.0f));
    targets.transistorSource = juce::jlimit (0.0f, 1.0f, load (handles.transistorSource, 0.0f));
    targets.foldSource = juce::jlimit (0.0f, 1.0f, load (handles.foldSource, 0.0f));
    targets.glassSource = juce::jlimit (0.0f, 1.0f, load (handles.glassSource, 0.0f));
    targets.transformerSource = juce::jlimit (0.0f, 1.0f, load (handles.transformerSource, 0.0f));
    targets.digitalSource = juce::jlimit (0.0f, 1.0f, load (handles.digitalSource, 0.0f));
    targets.sag = juce::jlimit (0.0f, 1.0f, load (handles.sag, 0.0f));
    targets.presence = juce::jlimit (0.0f, 1.0f, load (handles.presence, 0.5f));
    targets.cabinet = juce::jlimit (0.0f, 1.0f, load (handles.cabinet, 0.0f));
    targets.ampBias = juce::jlimit (0.0f, 1.0f, load (handles.ampBias, 0.5f));

    targets.transientAttack = juce::jlimit (-1.0f, 1.0f, load (handles.transientAttack, 0.0f));
    targets.transientSustain = juce::jlimit (-1.0f, 1.0f, load (handles.transientSustain, 0.0f));
    targets.transientMix = juce::jlimit (0.0f, 1.0f, load (handles.transientMix, 0.0f));
    targets.transientAttackTime = juce::jlimit (0.1f, 100.0f, load (handles.transientAttackTime, 2.0f));
    targets.transientReleaseTime = juce::jlimit (5.0f, 500.0f, load (handles.transientReleaseTime, 120.0f));
    targets.neuralMix = juce::jlimit (0.0f, 1.0f, load (handles.neuralMix, 0.0f));
    targets.irMix = juce::jlimit (0.0f, 1.0f, load (handles.irMix, 0.0f));

    targets.preamp = juce::jlimit (0.0f, 1.0f, load (handles.preamp, 0.0f));
    targets.distortion = juce::jlimit (0.0f, 1.0f, load (handles.distortion, 0.0f));
    targets.flux = juce::jlimit (0.0f, 1.0f, load (handles.flux, 0.5f));
    targets.wear = juce::jlimit (0.0f, 1.0f, load (handles.wear, 0.0f));
    targets.mechanics = juce::jlimit (0.0f, 1.0f, load (handles.mechanics, 0.0f));
    targets.reverbMix = juce::jlimit (0.0f, 1.0f, load (handles.reverbMix, 0.0f));
    targets.reverbSize = juce::jlimit (0.0f, 1.0f, load (handles.reverbSize, 0.4f));
    targets.vinyl = juce::jlimit (0.0f, 1.0f, load (handles.vinyl, 0.0f));
    targets.vinylCrackle = juce::jlimit (0.0f, 1.0f, load (handles.vinylCrackle, 0.5f));
    targets.vinylRumble = juce::jlimit (0.0f, 1.0f, load (handles.vinylRumble, 0.35f));

    targets.di = juce::jlimit (0.0f, 1.0f, load (handles.di, 0.0f));
    targets.diLoad = juce::jlimit (0.0f, 1.0f, load (handles.diLoad, 0.0f));
    targets.diTransformer = juce::jlimit (0.0f, 1.0f, load (handles.diTransformer, 0.0f));

    targets.inputEqLow = juce::Decibels::decibelsToGain (load (handles.inputEqLow, 0.0f));
    targets.inputEqMid = juce::Decibels::decibelsToGain (load (handles.inputEqMid, 0.0f));
    targets.inputEqHigh = juce::Decibels::decibelsToGain (load (handles.inputEqHigh, 0.0f));
    targets.outputEqLow = juce::Decibels::decibelsToGain (load (handles.outputEqLow, 0.0f));
    targets.outputEqMid = juce::Decibels::decibelsToGain (load (handles.outputEqMid, 0.0f));
    targets.outputEqHigh = juce::Decibels::decibelsToGain (load (handles.outputEqHigh, 0.0f));

    // 0.5 is the NOISE mix's own unity, so a session that predates the parameter
    // starts at the stock's own floor rather than at silence; NOISE LVL's is 1.0.
    targets.noiseTrim = juce::jlimit (0.0f, 2.0f, load (handles.noise, 0.5f) * 2.0f);
    targets.noiseLevel = juce::jlimit (0.0f, 1.0f, load (handles.noiseLevel, 1.0f));
    targets.stLink = juce::jlimit (0.0f, 1.0f, load (handles.stLink, 1.0f));

    return targets;
}

} // namespace j37targets
