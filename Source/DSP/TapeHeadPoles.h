// =============================================================================
//  The playback head's two poles, and the tape hiss's two gains.
//
//  Both are stages taken out of processTapeEngine() (see step F in
//  SPLITTING-BIG-FILES.md), and both are pure functions of numbers the block
//  already holds - the head corners, SPEED's scale, MODERN mode's scale, the rate,
//  and the noise department's own three terms - so a harness can check them without
//  an engine, a parameter tree or a block.
//
//  The conventions of the directory apply, and they are stated in J37Math.h: one
//  concern per header, the header includes what it needs, and it does not pull JUCE
//  in. It names `juce::jlimit` and `juce::MathConstants`, which its includer has
//  already declared.
// =============================================================================
#pragma once

#include "HotPathMath.h"

namespace j37head
{

/** The head's two one-pole coefficients for this block, plus the corners they came
    from, so a caller that needs to print or test the corner does not have to invert
    the coefficient. */
struct Poles
{
    /** The head-gap corner after SPEED and MODERN are applied, in Hz. */
    float headGapHz = 0.0f;

    /** The head-damping (HF post) corner after SPEED and MODERN are applied, in Hz. */
    float headDampingHz = 0.0f;

    float headGapCoefficient = 0.0f;
    float hfPostCoefficient = 0.0f;
};

/** The playback head poles.

    The playback head poles are constants for the whole block (they only depend on
    the controls and the rate), so they are built once per block rather than per
    sample. The head-gap pole is the TONE macro's own crossfade - slow/soft machine
    (4.3 kHz) to fast/open machine (24 kHz) - divided by the selected speed's
    damping, so SPEED and TONE keep their independent meaning on the same head.

    MODERN mode opens the head losses up: the gap and damping corners move further
    out of the audio band, which is what a better-maintained machine actually does.
    The scale is 1.0 when the mode is off, so the tape machine is bit-for-bit
    unchanged. */
inline Poles makeHeadPoles (float headGapHz, float headDampingHz, float speedScale,
                            float modernHeadGapScale, float engineSampleRate) noexcept
{
    Poles poles;

    poles.headGapHz = headGapHz * speedScale * modernHeadGapScale;
    poles.headDampingHz = headDampingHz * speedScale * modernHeadGapScale;
    poles.headGapCoefficient = onePoleCoefficientHz (poles.headGapHz, engineSampleRate);
    poles.hfPostCoefficient = onePoleCoefficientHz (poles.headDampingHz, engineSampleRate);

    return poles;
}

/** The hiss's density and its gated version. */
struct Hiss
{
    /** The floor's gain before the transport gate. */
    float gain = 0.0f;

    /** What reaches the loop: `gain` gated by the transport and the drive coupling. */
    float gatedGain = 0.0f;
};

/** The tape hiss's two gains.

    Tape hiss is a continuous noise floor, so its density is expressed per sample and
    therefore scales with the sample rate.

    Two things are needed for this to stay correct up to 192 kHz:

      1. The noise is BAND-LIMITED by the block's own coefficient (see
         TapeOutputStage.h) rather than running white all the way to Nyquist. Real
         tape hiss comes from the medium and stops well short of the top octave; left
         white it would spread over 96 kHz at a 192 kHz rate, which sounds like a
         bright digital hiss instead of tape. Filtering it also means the noise
         occupies a fixed bandwidth at every rate, which is what makes point 2 work.

      2. Because the bandwidth is now fixed, the gain no longer needs the sqrt(rate)
         compensation - that term existed only to keep total white-noise energy
         constant as more samples were added per second. Adding it on top of the band
         limit would double-compensate and the hiss would get louder as the rate went
         up, which is exactly the bug this replaces.

    MODERN mode lowers the floor, which is the single most obvious difference between
    an old machine and a well-kept one. 1.0 when the mode is off. NOISE LVL is the
    trim that acts on the floors themselves. NOISE is the mix of every noise source;
    this is the level both floors share. It rides the same smoother family, so a drag
    glides rather than steps.

    A narrower track has a proportionally higher noise floor for the same tape,
    because the signal it carries is smaller and the medium's noise is not: that is
    the `trackNoiseScale` term, the same geometric fact that costs the low end below.

    The floor is gated by the transport. Tape hiss exists only while the tape is
    actually MOVING across the head: a machine at rest is silent, because the oxide
    never passes the playback gap. When both Wow and Flutter are closed the machine is
    at rest and the floor coasts down to silence; opening either control spins it back
    up. The fade itself is the hiss ramp's own slow window (750 ms, see
    resetSampleRateDependentState), so a stop between takes reads as the machine
    coasting to rest rather than a mute-switch drop. This is the fix for the "noise
    while paused with Wow and Flutter at zero" report: the floor was the only ungated
    always-on source left in the engine.

    `driveHissCoupling` rides on top of that: a head driven harder is a noisier head,
    so the floor rises with the drive actually reaching the tape. It is added to the
    gate rather than to the gain, so a machine whose transport is at rest still cannot
    hiss - the coupling only makes a moving machine louder, which is the physical
    thing it models. */
inline Hiss makeHissGains (float tapeHiss, float modernHissScale, float noiseLevel,
                           float trackNoiseScale, float transportActivityGate,
                           float driveHissCoupling) noexcept
{
    Hiss hiss;

    hiss.gain = tapeHiss * 0.00042f * modernHissScale
              * noiseLevel
              * trackNoiseScale;

    hiss.gatedGain = hiss.gain * juce::jlimit (0.0f, 1.0f,
                                              transportActivityGate + driveHissCoupling * 0.6f
                                                  * transportActivityGate);

    return hiss;
}

} // namespace j37head
