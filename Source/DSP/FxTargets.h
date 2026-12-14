// =============================================================================
//  The creative effects rack's amounts, read once per block.
//
//  This is a stage taken out of processTapeEngine() (see step F in
//  SPLITTING-BIG-FILES.md). It was twenty-six `param != nullptr ? param->load() :
//  default` reads beside the block loop, and it is the last run of parameter
//  reads that function held inline.
//
//  The split is the same one every other control in the engine uses - block rate
//  sets up, sample rate consumes - and it is what keeps twenty-six atomics out of
//  the per-sample loop. The rack smooths each amount at audio rate from here
//  (Source/DSP/FxRack.h), so a host writing a parameter between two blocks moves
//  a fuzz's gain as a ramp rather than as a step.
//
//  A parameter with no value (a session saved before the rack existed) reads as
//  zero: every stage out of the path, which is exactly the plugin those sessions
//  were made with. SPEED is the one whose default is not zero - its 0.5 is 1x -
//  so a missing SPEED falls back to the middle: zero here would mean half speed,
//  a session that never stated the control would come back an octave down, and
//  the rack would never close, because isActive() reads this target as
//  off-centre. STUTTER is an amount like the rest, and a missing parameter means
//  out of the path - the machine every session written before it existed was.
//
//  `std::atomic<float>*` is the type a JUCE AudioProcessorValueTreeState hands
//  out (`getRawParameterValue`), and it is standard C++, so this header stays
//  JUCE-free and a harness can hand it a set of atomics and check exactly what
//  it produced (section 22 of tests/dsp/subfund_test.cpp). The struct itself
//  lives here rather than in FxRack.h because FxRack.h pulls in every stage
//  header under Source/DSP/Fx/, and a reader of the amounts should not have to
//  compile the rack to read them.
// =============================================================================
#pragma once

#include <atomic>

namespace j37dsp
{

/** The twenty-five amounts, as the signal path reads them. A plain struct rather
    than an array so a stage added here cannot silently take another's control. */
struct FxTargets
{
    float wah = 0.0f;
    float antiSpike = 0.0f;
    float gate = 0.0f;
    float overdrive = 0.0f;
    float fuzz = 0.0f;
    float wavefolder = 0.0f;
    float bitcrusher = 0.0f;
    float rateCrusher = 0.0f;
    float ringMod = 0.0f;
    float octaver = 0.0f;
    float pitch = 0.0f;
    float comb = 0.0f;
    float formant = 0.0f;
    float dynamicEq = 0.0f;
    float deEsser = 0.0f;
    float chorus = 0.0f;
    float flanger = 0.0f;
    float phaser = 0.0f;
    float tremolo = 0.0f;
    float vibrato = 0.0f;
    float rotary = 0.0f;
    float vocoder = 0.0f;
    float granular = 0.0f;
    float spectral = 0.0f;
    float stutter = 0.0f;

    /** SPEED is a rate rather than an amount: half speed, the tape's own speed at
        the middle, twice at the top. Its neutral position is therefore the middle
        and not zero, which is why the default is not the default of the rest. */
    float speed = 0.5f;
};

/** The rack's raw parameter handles, in the order they are read. A null pointer
    means "this session predates the parameter", which is why every amount below
    has a default rather than a zero from a missing read. */
struct FxHandles
{
    std::atomic<float>* wah = nullptr;
    std::atomic<float>* antiSpike = nullptr;
    std::atomic<float>* gate = nullptr;
    std::atomic<float>* overdrive = nullptr;
    std::atomic<float>* fuzz = nullptr;
    std::atomic<float>* wavefolder = nullptr;
    std::atomic<float>* bitcrusher = nullptr;
    std::atomic<float>* rateCrusher = nullptr;
    std::atomic<float>* ringMod = nullptr;
    std::atomic<float>* octaver = nullptr;
    std::atomic<float>* pitch = nullptr;
    std::atomic<float>* comb = nullptr;
    std::atomic<float>* formant = nullptr;
    std::atomic<float>* dynamicEq = nullptr;
    std::atomic<float>* deEsser = nullptr;
    std::atomic<float>* chorus = nullptr;
    std::atomic<float>* flanger = nullptr;
    std::atomic<float>* phaser = nullptr;
    std::atomic<float>* tremolo = nullptr;
    std::atomic<float>* vibrato = nullptr;
    std::atomic<float>* rotary = nullptr;
    std::atomic<float>* vocoder = nullptr;
    std::atomic<float>* granular = nullptr;
    std::atomic<float>* spectral = nullptr;
    std::atomic<float>* speed = nullptr;
    std::atomic<float>* stutter = nullptr;
};

/** Reads one block's rack amounts into the targets above. The reads happen in
    declaration order, exactly as the inline run in processTapeEngine() did. */
inline FxTargets readFxTargets (const FxHandles& handles) noexcept
{
    FxTargets targets;

    const auto load = [] (std::atomic<float>* handle, float fallback)
    {
        return handle != nullptr ? handle->load() : fallback;
    };

    targets.wah = load (handles.wah, 0.0f);
    targets.antiSpike = load (handles.antiSpike, 0.0f);
    targets.gate = load (handles.gate, 0.0f);
    targets.overdrive = load (handles.overdrive, 0.0f);
    targets.fuzz = load (handles.fuzz, 0.0f);
    targets.wavefolder = load (handles.wavefolder, 0.0f);
    targets.bitcrusher = load (handles.bitcrusher, 0.0f);
    targets.rateCrusher = load (handles.rateCrusher, 0.0f);
    targets.ringMod = load (handles.ringMod, 0.0f);
    targets.octaver = load (handles.octaver, 0.0f);
    targets.pitch = load (handles.pitch, 0.0f);
    targets.comb = load (handles.comb, 0.0f);
    targets.formant = load (handles.formant, 0.0f);
    targets.dynamicEq = load (handles.dynamicEq, 0.0f);
    targets.deEsser = load (handles.deEsser, 0.0f);
    targets.chorus = load (handles.chorus, 0.0f);
    targets.flanger = load (handles.flanger, 0.0f);
    targets.phaser = load (handles.phaser, 0.0f);
    targets.tremolo = load (handles.tremolo, 0.0f);
    targets.vibrato = load (handles.vibrato, 0.0f);
    targets.rotary = load (handles.rotary, 0.0f);
    targets.vocoder = load (handles.vocoder, 0.0f);
    targets.granular = load (handles.granular, 0.0f);
    targets.spectral = load (handles.spectral, 0.0f);

    // SPEED's neutral is 0.5 (1x), not zero, so a missing parameter has to fall
    // back to the middle - see the banner.
    targets.speed = load (handles.speed, 0.5f);

    // STUTTER is an amount like the rest, and a missing parameter means out of
    // the path - the machine every session written before it existed was.
    targets.stutter = load (handles.stutter, 0.0f);

    return targets;
}

} // namespace j37dsp
