// =============================================================================
//  The effects rack: twenty-five creative stages between the machine and the
//  protection chain.
//
//  WHERE IT SITS
//
//  The rack is called from the engine's per-sample loop, after the transient
//  shaper and before the conventional compressor, at the ENGINE rate - inside
//  the oversampled region, so the stages that make harmonics (the overdrive, the
//  fuzz, the folder, the two crushers) are already running above the session's
//  bandwidth before their own antialiasing has to do anything. That is the same
//  argument the record head's own curvature is placed under, and it is why this
//  is a per-sample stage rather than one of the block stages at the end of the
//  chain: a limiter that has already run cannot undo a fuzz.
//
//  ORDER
//
//  The order is a pedalboard's, not a list: the dynamics and the pitch stages sit
//  in front of the modulation, and the modulation in front of the time stages,
//  because that is the order in which each stage's decisions still mean something
//  - a gate in front of a delay can close between notes, a gate behind it can
//  only chop the tail.
//
//      wah -> anti-spike -> gate -> overdrive -> fuzz -> folder ->
//      bitcrusher -> rate crusher -> ring mod -> octaver -> pitch ->
//      comb -> formant -> dynamic EQ -> de-esser -> chorus -> flanger ->
//      phaser -> tremolo -> vibrato -> rotary -> vocoder -> granular ->
//      spectral gate -> speed
//
//  THE CONTROL
//
//  Each stage has ONE control, its AMOUNT, and zero means the stage is out of
//  the path - not "bypassed in code", but not called at all, so an untouched
//  rack is bit-for-bit the signal it was handed. The amounts arrive at BLOCK
//  rate (the signal path reads its parameters once per block, like every other
//  control it owns) and are smoothed here at audio rate, so a host writing a
//  parameter between two blocks cannot step the gain of a fuzz.
//
//  The one exception is SPEED, which is a rate and not an amount: its middle is
//  1x, so it is out of the path at the middle rather than at zero, and it reads
//  its target directly. See the note at its call site.
// =============================================================================
#pragma once

#include "Fx/FxDrive.h"
#include "Fx/FxDynamics.h"
#include "Fx/FxFilter.h"
#include "Fx/FxModulation.h"
#include "Fx/FxPitch.h"
#include "Fx/FxPrimitives.h"
#include "Fx/FxStutter.h"

#include <algorithm>
#include <cmath>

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

class FxRack
{
public:
    /** The smoothed amounts. Declared before its uses because a member
        function's return type is looked up where it stands, not at the end of
        the class. */
    struct Amounts
    {
        float wah = 0.0f, antiSpike = 0.0f, gate = 0.0f, overdrive = 0.0f, fuzz = 0.0f;
        float wavefolder = 0.0f, bitcrusher = 0.0f, rateCrusher = 0.0f, ringMod = 0.0f;
        float octaver = 0.0f, pitch = 0.0f, comb = 0.0f, formant = 0.0f, dynamicEq = 0.0f;
        float deEsser = 0.0f, chorus = 0.0f, flanger = 0.0f, phaser = 0.0f, tremolo = 0.0f;
        float vibrato = 0.0f, rotary = 0.0f, vocoder = 0.0f, granular = 0.0f, spectral = 0.0f;
        float stutter = 0.0f;
    };

    /** Called from prepareToPlay with the ENGINE rate - session rate times the
        oversampling factor - because that is the rate the loop runs at. */
    void prepare (double engineSampleRate)
    {
        rate = engineSampleRate > 0.0 ? engineSampleRate : 48000.0;

        wah.prepare (rate);
        antiSpike.prepare (rate);
        gate.prepare (rate);
        overdrive.prepare (rate);
        fuzz.prepare (rate);
        wavefolder.prepare (rate);
        bitcrusher.prepare (rate);
        rateCrusher.prepare (rate);
        ringModulator.prepare (rate);
        octaver.prepare (rate);
        pitchShifter.prepare (rate);
        comb.prepare (rate);
        formant.prepare (rate);
        dynamicEqualiser.prepare (rate);
        deEsser.prepare (rate);
        chorus.prepare (rate);
        flanger.prepare (rate);
        phaser.prepare (rate);
        tremolo.prepare (rate);
        vibrato.prepare (rate);
        rotary.prepare (rate);
        vocoder.prepare (rate);
        granular.prepare (rate);
        spectralGate.prepare (rate);
        stutter.prepare (rate);
        speed.prepare (rate);

        // 15 ms of smoothing: fast enough that a knob feels immediate, slow
        // enough that a host's parameter step is a fade rather than a click.
        smoothingCoefficient = 1.0f - std::exp (-1.0f
                                                / (0.015f * static_cast<float> (rate)));

        reset();
    }

    void reset()
    {
        wah.reset();
        antiSpike.reset();
        gate.reset();
        overdrive.reset();
        fuzz.reset();
        wavefolder.reset();
        bitcrusher.reset();
        rateCrusher.reset();
        ringModulator.reset();
        octaver.reset();
        pitchShifter.reset();
        comb.reset();
        formant.reset();
        dynamicEqualiser.reset();
        deEsser.reset();
        chorus.reset();
        flanger.reset();
        phaser.reset();
        tremolo.reset();
        vibrato.reset();
        rotary.reset();
        vocoder.reset();
        granular.reset();
        spectralGate.reset();
        stutter.reset();
        speed.reset();

        amounts = Amounts {};
        activeAmounts = 0;
        targetsAbove = anyTargetAboveThreshold();
    }

    /** Block rate: what the parameters say now. */
    //  `newTargets`, not `targets`: a parameter named after the member it fills
    //  is a shadow (-Wshadow) and reads like a self-assignment at a glance.
    void setTargets (const FxTargets& newTargets) noexcept
    {
        targets = newTargets;
        targetsAbove = anyTargetAboveThreshold();
    }

    /** The smoothed amounts, for the panel and for the harness. */
    const Amounts& currentAmounts() const noexcept { return amounts; }

    /** Audio rate: one frame. Both channels, because the chorus, the rotary and
        the vocoder put the two sides out of step. */
    void processSample (float& left, float& right) noexcept
    {
        step (amounts.wah, targets.wah);
        step (amounts.antiSpike, targets.antiSpike);
        step (amounts.gate, targets.gate);
        step (amounts.overdrive, targets.overdrive);
        step (amounts.fuzz, targets.fuzz);
        step (amounts.wavefolder, targets.wavefolder);
        step (amounts.bitcrusher, targets.bitcrusher);
        step (amounts.rateCrusher, targets.rateCrusher);
        step (amounts.ringMod, targets.ringMod);
        step (amounts.octaver, targets.octaver);
        step (amounts.pitch, targets.pitch);
        step (amounts.comb, targets.comb);
        step (amounts.formant, targets.formant);
        step (amounts.dynamicEq, targets.dynamicEq);
        step (amounts.deEsser, targets.deEsser);
        step (amounts.chorus, targets.chorus);
        step (amounts.flanger, targets.flanger);
        step (amounts.phaser, targets.phaser);
        step (amounts.tremolo, targets.tremolo);
        step (amounts.vibrato, targets.vibrato);
        step (amounts.rotary, targets.rotary);
        step (amounts.vocoder, targets.vocoder);
        step (amounts.granular, targets.granular);
        step (amounts.spectral, targets.spectral);
        step (amounts.stutter, targets.stutter);

        if (amounts.wah > threshold)             wah.process (left, right, amounts.wah);
        if (amounts.antiSpike > threshold)       antiSpike.process (left, right, amounts.antiSpike);
        if (amounts.gate > threshold)            gate.process (left, right, amounts.gate);
        if (amounts.overdrive > threshold)       overdrive.process (left, right, amounts.overdrive);
        if (amounts.fuzz > threshold)            fuzz.process (left, right, amounts.fuzz);
        if (amounts.wavefolder > threshold)      wavefolder.process (left, right, amounts.wavefolder);
        if (amounts.bitcrusher > threshold)      bitcrusher.process (left, right, amounts.bitcrusher);
        if (amounts.rateCrusher > threshold)     rateCrusher.process (left, right, amounts.rateCrusher);
        if (amounts.ringMod > threshold)         ringModulator.process (left, right, amounts.ringMod);
        if (amounts.octaver > threshold)         octaver.process (left, right, amounts.octaver);

        if (amounts.pitch > threshold)
        {
            pitchShifter.setSemitones (amounts.pitch * 12.0f);
            pitchShifter.process (left, right);
        }

        if (amounts.comb > threshold)            comb.process (left, right, amounts.comb);
        if (amounts.formant > threshold)         formant.process (left, right, amounts.formant);
        if (amounts.dynamicEq > threshold)       dynamicEqualiser.process (left, right, amounts.dynamicEq);
        if (amounts.deEsser > threshold)         deEsser.process (left, right, amounts.deEsser);
        if (amounts.chorus > threshold)          chorus.process (left, right, amounts.chorus);
        if (amounts.flanger > threshold)         flanger.process (left, right, amounts.flanger);
        if (amounts.phaser > threshold)          phaser.process (left, right, amounts.phaser);
        if (amounts.tremolo > threshold)         tremolo.process (left, right, amounts.tremolo);
        if (amounts.vibrato > threshold)         vibrato.process (left, right, amounts.vibrato);
        if (amounts.rotary > threshold)          rotary.process (left, right, amounts.rotary);
        if (amounts.vocoder > threshold)         vocoder.process (left, right, amounts.vocoder);
        if (amounts.granular > threshold)        granular.process (left, right, amounts.granular);
        if (amounts.spectral > threshold)        spectralGate.process (left, right, amounts.spectral);
        if (amounts.stutter > threshold)         stutter.process (left, right, amounts.stutter);

        // SPEED is the one control on this panel that is a RATE, not an amount:
        // its middle is the identity (1x) and its zero is half speed, not
        // silence. So it is read from the target rather than from a smoothed
        // amount - a tape does not fade between two speeds, it jumps, and the
        // splice is the sound of the knob - and it is called whenever the switch
        // sits away from the middle, including at zero.
        if (std::abs (targets.speed - 0.5f) > threshold)
            speed.process (left, right, targets.speed);
    }

    /** True while any stage is in the path. The signal path uses it to skip the
        loop's own bookkeeping when the rack is untouched.

        It reads the TARGETS as well as the smoothed amounts, and that is not a
        detail: the smoothing happens in processSample(), so an amount can only
        leave zero if processSample() has run - and the signal path only runs it
        when this returns true. Asked of the amounts alone, a rack that had never
        been reached could never be entered, and every one of the twenty-five
        controls was silent while its parameter read whatever the host wrote. The
        target is what the parameter says, so that is what has to open the door. */
    bool isActive() const noexcept
    {
        // Two loads. This is called once per sample by the engine's own loop, so
        // it must not walk the rack: see the fields below for how the answer is
        // kept exact without the walk. Measured here, 20 000 000 calls, clang -O2:
        // 17.1 ns a call when it walked the rack, 0.81 ns now - 0.78 ms of every
        // second at 48 kHz, given back to the audio thread.
        return activeAmounts > 0 || targetsAbove;
    }

private:
    static constexpr float threshold = 1.0e-4f;

    /** A stage is in the path when it is moving toward a non-zero amount as well
        as when it has arrived at one. See isActive(). */
    static bool stageIsActive (float amount, float target) noexcept
    {
        return amount > threshold || target > threshold;
    }

    /** The 26-condition answer, asked of the TARGETS alone: once per block, from
        setTargets(). What the smoothed amounts add to it is counted by step(). */
    bool anyTargetAboveThreshold() const noexcept
    {
        return targets.wah > threshold
            || targets.antiSpike > threshold
            || targets.gate > threshold
            || targets.overdrive > threshold
            || targets.fuzz > threshold
            || targets.wavefolder > threshold
            || targets.bitcrusher > threshold
            || targets.rateCrusher > threshold
            || targets.ringMod > threshold
            || targets.octaver > threshold
            || targets.pitch > threshold
            || targets.comb > threshold
            || targets.formant > threshold
            || targets.dynamicEq > threshold
            || targets.deEsser > threshold
            || targets.chorus > threshold
            || targets.flanger > threshold
            || targets.phaser > threshold
            || targets.tremolo > threshold
            || targets.vibrato > threshold
            || targets.rotary > threshold
            || targets.vocoder > threshold
            || targets.granular > threshold
            || targets.spectral > threshold
            || targets.stutter > threshold
            || std::abs (targets.speed - 0.5f) > threshold;
    }

    /** One amount's smoothing step, and the only place the amount half of the
        gate changes: a stage counts while its amount is non-zero, so the gate is
        exact without re-reading the rack. A stage whose amount the step has just
        zeroed stops counting here, which is the moment isActive() can close. */
    void step (float& value, float target) noexcept
    {
        const auto wasSilent = value <= 0.0f;

        value += (target - value) * smoothingCoefficient;

        if (value < threshold)
            value = 0.0f;

        if (wasSilent != (value <= 0.0f))
            activeAmounts += wasSilent ? 1 : -1;
    }

    j37dsp::fx::EnvelopeWah wah;
    j37dsp::fx::AntiSpike antiSpike;
    j37dsp::fx::Gate gate;
    j37dsp::fx::Overdrive overdrive;
    j37dsp::fx::Fuzz fuzz;
    j37dsp::fx::Wavefolder wavefolder;
    j37dsp::fx::Bitcrusher bitcrusher;
    j37dsp::fx::RateCrusher rateCrusher;
    j37dsp::fx::RingModulator ringModulator;
    j37dsp::fx::Octaver octaver;
    j37dsp::fx::PitchShifter pitchShifter;
    j37dsp::fx::CombFilter comb;
    j37dsp::fx::FormantFilter formant;
    j37dsp::fx::DynamicEqualizer dynamicEqualiser;
    j37dsp::fx::DeEsser deEsser;
    j37dsp::fx::Chorus chorus;
    j37dsp::fx::Flanger flanger;
    j37dsp::fx::Phaser phaser;
    j37dsp::fx::Tremolo tremolo;
    j37dsp::fx::Vibrato vibrato;
    j37dsp::fx::Rotary rotary;
    j37dsp::fx::Vocoder vocoder;
    j37dsp::fx::Granular granular;
    j37dsp::fx::SpectralGate spectralGate;
    j37dsp::FxStutter stutter;
    j37dsp::fx::Speed speed;

    FxTargets targets;
    Amounts amounts;

    /** How many amounts are non-zero, kept by step(). The gate's amount half. */
    int activeAmounts = 0;

    /** Whether any TARGET is above the threshold, kept by setTargets(). The gate's
        target half: a parameter that has moved must open the door before a single
        sample has been through, or the rack could never be entered at all. */
    bool targetsAbove = false;

    double rate = 48000.0;
    float smoothingCoefficient = 0.001f;
};

} // namespace j37dsp
