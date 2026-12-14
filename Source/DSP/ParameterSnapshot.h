// =============================================================================
//  The block's parameter snapshot: what one block is set up as.
//
//  This is a stage taken out of processTapeEngine() (see step F in
//  SPLITTING-BIG-FILES.md). It was the run of `const auto x = param != nullptr ?
//  param->load() : default;` reads at the top of that function - forty-odd
//  scalars, each with the default a missing parameter means, each clamped where
//  its control is bounded - and the same reads scattered through it: the delay's
//  sync switch, CABINET, the vinyl switches, the DI pad and SUB FUNDAMENTAL.
//
//  One block, one snapshot. Nothing below the read changes any of these values,
//  and every stage after it reads them: the smoothers' targets, the coefficients,
//  the transport rig and the per-sample loop (which reads the third of them that
//  live in TapeBlockState). That is why they are ONE struct rather than forty
//  locals - the block's whole picture of the parameter tree, in the one place a
//  reader can look for it.
//
//  Nothing here touches audio and nothing here reads engine state: every field is
//  a parameter, a documented default, a clamp, or a dB-to-gain conversion. A
//  harness can hand this function a set of atomics and check exactly what it
//  produced (section 20 of tests/dsp/subfund_test.cpp).
//
//  `std::atomic<float>*` is the type a JUCE AudioProcessorValueTreeState hands out
//  (`getRawParameterValue`), and it is standard C++, so a header in this directory
//  can take it without pulling JUCE in. The conventions of the directory are stated
//  in J37Math.h: one concern per header, the header includes what it needs, and it
//  does not pull JUCE in. It names `juce::jlimit` and `juce::Decibels`, which its
//  includer has already declared.
// =============================================================================
#pragma once

#include <atomic>

#include "StereoWidth.h"

namespace j37params
{

/** The block's raw parameter handles. A null pointer means "this session predates
    the parameter" or "this build has no such control", which is why every value
    below has a default rather than a zero from a missing read. */
struct Handles
{
    std::atomic<float>* tapeType = nullptr;
    std::atomic<float>* speed = nullptr;
    std::atomic<float>* instrument = nullptr;

    std::atomic<float>* drive = nullptr;
    std::atomic<float>* bias = nullptr;
    std::atomic<float>* tone = nullptr;
    std::atomic<float>* character = nullptr;

    std::atomic<float>* wow = nullptr;
    std::atomic<float>* flutter = nullptr;
    std::atomic<float>* mix = nullptr;
    std::atomic<float>* outputDb = nullptr;
    std::atomic<float>* inputDb = nullptr;
    std::atomic<float>* width = nullptr;

    std::atomic<float>* compressorThreshold = nullptr;
    std::atomic<float>* compressorRatio = nullptr;
    std::atomic<float>* compressorAttack = nullptr;
    std::atomic<float>* compressorRelease = nullptr;
    std::atomic<float>* compressorMakeup = nullptr;
    std::atomic<float>* compressorMix = nullptr;
    std::atomic<float>* compressorUpward = nullptr;

    std::atomic<float>* autoTuneAmount = nullptr;

    std::atomic<float>* antiPhaseGuard = nullptr;
    std::atomic<float>* tracks = nullptr;
    std::atomic<float>* polarity = nullptr;
    std::atomic<float>* autoGain = nullptr;
    std::atomic<float>* glueOn = nullptr;
    std::atomic<float>* bypass = nullptr;
    std::atomic<float>* delta = nullptr;

    std::atomic<float>* delayTime = nullptr;
    std::atomic<float>* delayFeedback = nullptr;
    std::atomic<float>* delayPingPong = nullptr;
    std::atomic<float>* delayTone = nullptr;
    std::atomic<float>* delayLowCut = nullptr;
    std::atomic<float>* delayDamp = nullptr;
    std::atomic<float>* delaySync = nullptr;
    std::atomic<float>* delayRate = nullptr;
    std::atomic<float>* stOffset = nullptr;

    std::atomic<float>* transportState = nullptr;

    std::atomic<float>* cabinet = nullptr;

    std::atomic<float>* vinylSpeed = nullptr;
    std::atomic<float>* vinylGeneration = nullptr;
    std::atomic<float>* vinylTurntable = nullptr;
    std::atomic<float>* vinylCartridge = nullptr;
    std::atomic<float>* vinylDust = nullptr;
    std::atomic<float>* vinylScratch = nullptr;
    std::atomic<float>* vinylWarp = nullptr;
    std::atomic<float>* vinylElectrical = nullptr;
    std::atomic<float>* vinylClicks = nullptr;

    std::atomic<float>* diPad = nullptr;
    std::atomic<float>* subFundamental = nullptr;
};

/** The DI box's pad positions, in dB. The parameter is a CHOICE (its raw value is
    the index), so the dB it means is looked up in ONE place - this table - and a
    pad is a switch rather than a sweep, which is why it goes through no smoother.
    A smoothed pad would glide between two pads and briefly sit at a level that is
    neither. */
inline constexpr float diPadDbValues[4] { 0.0f, -10.0f, -20.0f, -30.0f };

/** One block's controls, read once and never read again below. */
struct Values
{
    // The two switches the machine is built from, and the three that voice it.
    int tapeType = 0;
    int speed = 0;
    int instrument = 0;

    // The four shaping controls, and the tape formula's own pair.
    float drive = 0.0f;
    float bias = 0.0f;
    float tone = 0.5f;
    float character = 0.5f;

    float wow = 0.0f;
    float flutter = 0.0f;

    // MIX arrives as a percentage and leaves as a 0..1 blend position.
    float mix = 0.5f;

    // The two trims, as the dB the controls read, and as the gains the ramps take:
    // 0 dB is exactly 1.0.
    float outputDb = 0.0f;
    float inputDb = 0.0f;
    float inputGain = 1.0f;
    float outputGain = 1.0f;

    // WIDTH is centred at 50%: 0 is mono, 50 is natural, 100 doubles SIDE.
    float stereoWidth = 1.0f;

    // The glue compressor's own controls, and the two amounts the stages take.
    float compressorThreshold = -18.0f;
    float compressorRatio = 2.0f;
    float compressorAttack = 10.0f;
    float compressorRelease = 120.0f;
    float compressorMakeup = 0.0f;
    float compressorMixAmount = 0.0f;
    float compressorUpwardAmount = 0.0f;

    float autoTuneStrength = 0.0f;

    /** The anti-phase guard's switch. A missing parameter (a host that restored a
        session written before the switch existed) means ON: the guard is
        protection, and the safe reading of "not stated" is the state the plugin
        has always shipped in. */
    bool antiPhaseGuardOn = true;

    /** The track layout's index, clamped to the three the geometry table has. */
    int tracksIndex = 0;

    /** The output polarity, as the sign the final multiply uses. */
    float polaritySign = 1.0f;

    /** AUTO GAIN gates the slow programme-level compensator. A missing parameter
        means ON, which is the machine those sessions were made with. */
    bool autoGainEnabled = true;

    /** The two glue compressors, as one switch: 1.0 engaged, 0.0 out of the path.
        A missing parameter means ON, the machine those sessions were made with. */
    float glueShare = 1.0f;

    /** BYPASS and DELTA, read here as plain flags for the smoother targets;
        processBypassedBlock reads them again for its own early-out. */
    bool bypassRequested = false;
    bool deltaRequested = false;

    // Delay, stereo offset and the transport's state.
    float delayMs = 0.0f;
    /** The second head has ONE control and this is it: the tapped output's level is
        its return amount, which is what a single LEVEL knob on a tape machine means
        (TIME says where the head is, LEVEL says how loud its output is). */
    float delayFeedback = 0.0f;
    float delayPingPong = 0.0f;
    float delayTone = 0.5f;
    float delayLowCut = 80.0f;
    float delayDamp = 0.0f;

    /** The delay head's time source: the free DELAY control, or the host tempo
        scaled by the RATE note choice. */
    bool delaySyncOn = false;
    int delayRateIndex = 2;

    /** ST OFFSET, in microseconds. Only the magnitude is the read offset; the sign
        decides WHICH channel is delayed, so a negative value lags the left channel
        instead of the right. */
    float stOffsetUs = 0.0f;

    /** The transport state, read once per block from the parameter. The engine
        reads it here and does not write it: the state it settles on by itself
        (START arriving at speed, or a hold released on a stopped machine) leaves
        the rig as a request, and the editor's timer is what turns that into a host
        notification. */
    int transportState = 1;

    /** CABINET as it is, rather than through the smoother targets: it is a shaping
        term inside the block-rate coefficients, not a target of its own. */
    float cabinetAmount = 0.0f;

    // The vinyl page's three selectors and five faults, each clamped to the four
    // entries its list has.
    int vinylSpeedChoice = 0;
    int vinylSpeed = 0;
    int vinylGeneration = 0;
    int vinylTurntable = 0;
    int vinylCartridge = 0;
    float vinylDust = 0.0f;
    float vinylScratch = 0.0f;
    float vinylWarp = 0.0f;
    float vinylElectrical = 0.0f;
    float vinylClicks = 0.0f;

    /** The DI box's pad, as the index of the table beside this struct. */
    int diPadIndex = 0;

    float subFundamental = 0.0f;
};

/** Reads one block's controls into the snapshot above. */
inline Values read (const Handles& handles) noexcept
{
    Values values;

    const auto load = [] (std::atomic<float>* handle, float fallback)
    {
        return handle != nullptr ? handle->load() : fallback;
    };

    const auto switched = [] (std::atomic<float>* handle, bool fallback)
    {
        return handle != nullptr ? handle->load() >= 0.5f : fallback;
    };

    const auto clampedIndex = [] (std::atomic<float>* handle, int highest, int fallback)
    {
        return handle != nullptr ? juce::jlimit (0, highest, static_cast<int> (handle->load()))
                                 : fallback;
    };

    values.tapeType = static_cast<int> (load (handles.tapeType, 0.0f));
    values.speed = static_cast<int> (load (handles.speed, 0.0f));
    values.instrument = static_cast<int> (load (handles.instrument, 0.0f));

    values.drive = load (handles.drive, 0.0f);
    values.bias = load (handles.bias, 0.0f);
    values.tone = load (handles.tone, 0.5f);
    values.character = load (handles.character, 0.5f);

    values.wow = load (handles.wow, 0.0f);
    values.flutter = load (handles.flutter, 0.0f);

    values.mix = load (handles.mix, 50.0f) * 0.01f;

    values.outputDb = load (handles.outputDb, 0.0f);
    values.inputDb = load (handles.inputDb, 0.0f);
    values.inputGain = juce::Decibels::decibelsToGain (values.inputDb);
    values.outputGain = juce::Decibels::decibelsToGain (values.outputDb);

    values.stereoWidth = handles.width != nullptr
                             ? j37dsp::stereoWidthFromControl (handles.width->load())
                             : 1.0f;

    values.compressorThreshold = load (handles.compressorThreshold, -18.0f);
    values.compressorRatio = load (handles.compressorRatio, 2.0f);
    values.compressorAttack = load (handles.compressorAttack, 10.0f);
    values.compressorRelease = load (handles.compressorRelease, 120.0f);
    values.compressorMakeup = load (handles.compressorMakeup, 0.0f);
    values.compressorMixAmount = juce::jlimit (0.0f, 1.0f, load (handles.compressorMix, 0.0f));
    values.compressorUpwardAmount = juce::jlimit (0.0f, 1.0f,
                                                  load (handles.compressorUpward, 0.0f));

    values.autoTuneStrength = juce::jlimit (0.0f, 1.0f, load (handles.autoTuneAmount, 0.0f));

    values.antiPhaseGuardOn = switched (handles.antiPhaseGuard, true);
    values.tracksIndex = clampedIndex (handles.tracks, 3, 0);
    values.polaritySign = switched (handles.polarity, false) ? -1.0f : 1.0f;
    values.autoGainEnabled = switched (handles.autoGain, true);
    values.glueShare = switched (handles.glueOn, true) ? 1.0f : 0.0f;
    values.bypassRequested = switched (handles.bypass, false);
    values.deltaRequested = switched (handles.delta, false);

    values.delayMs = load (handles.delayTime, 0.0f);
    values.delayFeedback = load (handles.delayFeedback, 0.0f);
    values.delayPingPong = load (handles.delayPingPong, 0.0f);
    values.delayTone = juce::jlimit (0.0f, 1.0f, load (handles.delayTone, 0.5f));
    values.delayLowCut = juce::jlimit (20.0f, 500.0f, load (handles.delayLowCut, 80.0f));
    values.delayDamp = juce::jlimit (0.0f, 1.0f, load (handles.delayDamp, 0.0f));
    values.delaySyncOn = switched (handles.delaySync, false);
    values.delayRateIndex = handles.delayRate != nullptr
                                ? static_cast<int> (handles.delayRate->load()) : 2;

    values.stOffsetUs = load (handles.stOffset, 0.0f);

    values.transportState = static_cast<int> (load (handles.transportState, 1.0f));

    values.cabinetAmount = load (handles.cabinet, 0.0f);

    values.vinylSpeedChoice = static_cast<int> (load (handles.vinylSpeed, 0.0f));
    values.vinylSpeed = clampedIndex (handles.vinylSpeed, 3, 0);
    values.vinylGeneration = clampedIndex (handles.vinylGeneration, 3, 0);
    values.vinylTurntable = clampedIndex (handles.vinylTurntable, 3, 0);
    values.vinylCartridge = clampedIndex (handles.vinylCartridge, 3, 0);
    values.vinylDust = load (handles.vinylDust, 0.0f);
    values.vinylScratch = load (handles.vinylScratch, 0.0f);
    values.vinylWarp = load (handles.vinylWarp, 0.0f);
    values.vinylElectrical = load (handles.vinylElectrical, 0.0f);
    values.vinylClicks = load (handles.vinylClicks, 0.0f);

    values.diPadIndex = clampedIndex (handles.diPad, 3, 0);

    values.subFundamental = load (handles.subFundamental, 0.0f);

    return values;
}

/** The DI pad's level in dB, from its index. */
inline float diPadDb (const Values& values) noexcept
{
    return diPadDbValues[juce::jlimit (0, 3, values.diPadIndex)];
}

} // namespace j37params
