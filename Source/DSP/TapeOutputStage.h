// =============================================================================
//  The machine's output side: the noise floor's band limit, the playback AC
//  coupling, and the static output calibration.
//
//  This is a stage taken out of processTapeEngine() (see step F in
//  SPLITTING-BIG-FILES.md), and it is a PURE function of three numbers - the drive
//  curve, the speed scale and the engine rate - so a harness can call it without an
//  engine, a parameter tree or a block. Nothing here touches audio: what it produces
//  is three coefficients the block then holds as state.
//
//  The conventions of the directory apply, and they are stated in J37Math.h: one
//  concern per header, the header includes what it needs, and it does not pull JUCE
//  in. It names `juce::jlimit` and `juce::MathConstants`, which its includer has
//  already declared.
//
//  The prose came with the code, out of Source/ProcessorSignalPath.cpp by matching
//  its exact text. The per-sample work that USES these three numbers - the hiss
//  low-pass, the DC blocker's one-pole and the output trim - stays in the sample
//  loop, because it is state, not a coefficient.
// =============================================================================
#pragma once

#include "HotPathMath.h"
#include "TapeSaturationDrive.h"

namespace j37out
{

/** The three numbers the block's output side is set up with. */
struct Setup
{
    /** One-pole coefficient of the 16 kHz corner that band-limits the hiss. */
    float hissBandLimit = 0.0f;

    /** The DC blocker's pole, an 8 Hz corner rebuilt from the rate. */
    float dcBlockR = 0.0f;

    /** The static output trim the saturation curve's nominal gain is balanced against. */
    float finalOutputGain = 1.0f;
};

/** The machine's output-side coefficients for one block.

    Noise floor. The hiss is a constant, band-limited floor - the sound of the
    medium. It is deliberately NOT programme-dependent: tracking the signal would
    make the noise breathe with the music, and the hiss must sound the same in a
    pause as under the programme.

    Playback AC coupling. An 8 Hz one-pole DC blocker, rebuilt per block from the
    rate. The standard form is y = x - x1 + R*y; R = 1 - 2*pi*fc/rate puts the corner
    exactly at fc Hz, and clamping keeps the arithmetic safe at any rate.

    Output staging. The loudness the model adds is balanced out here, so OUTPUT is a
    clean, calibrated +/- dB trim rather than an extra hidden gain stage.

    This is the STATIC calibration only: it compensates for the fixed gain the
    saturation curve adds at a nominal level. The level that is actually lost inside
    the shaper as it clamps is tracked per sample in the tape loop (driveCompensation),
    so the two do not fight each other - one sets the operating level, the other keeps
    the stage gain-neutral as DRIVE and the signal level move.

    Recalibrated for the corrected shaper. The old constants assumed a stage that
    saturated at every setting, so they were fighting a permanent loss; now that the
    shaper is near-unity at zero drive and only compresses when pushed, the static trim
    has to be close to unity as well or the plugin ends up quiet instead of clean. The
    slow programme compensator after this stage restores any residual broadband loss
    against the post-INPUT reference, which is why no extra static boost is wanted
    here: with the tape poles in the audio range the passband is close to unity and
    the wet path level-tracks the dry one at any MIX setting. */
inline Setup makeTapeOutputStage (float driveCurve, float speedScale, float engineSampleRate) noexcept
{
    Setup setup;

    // onePoleCoefficient takes MILLISECONDS, so the 16 kHz corner is converted to the
    // equivalent time constant first: 1 / (2*pi*f). Passing 16000 here would be read as a
    // 16-second time constant, which would all but remove the hiss instead of shaping it.
    setup.hissBandLimit = onePoleCoefficient (1000.0f / (juce::MathConstants<float>::twoPi * 16000.0f),
                                              engineSampleRate);

    setup.dcBlockR = juce::jlimit (0.5f, 0.9999f,
                                   1.0f - (juce::MathConstants<float>::twoPi * 8.0f)
                                             / engineSampleRate);

    setup.finalOutputGain = 0.78f * j37dsp::tapeDriveGainCompensation (driveCurve)
                                   * (0.94f + speedScale * 0.08f);

    return setup;
}

} // namespace j37out
