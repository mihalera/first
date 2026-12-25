// =============================================================================
//  Modular creative effects bank (split from monolithic RACK into 15 dedicated
//  optional modules + DYNAMICS CLEANUP).
//
//  Each stage has its own real-time-safe process*() method taking a per-module
//  slotMix (0..1) so removed/bypassed modules cost zero CPU and zero coloring.
//  processSample() remains available for standalone harnesses.
// =============================================================================
#pragma once

#include "Fx/FxDrive.h"
#include "Fx/FxDynamics.h"
#include "Fx/FxFilter.h"
#include "Fx/FxModulation.h"
#include "Fx/FxPitch.h"
#include "Fx/FxPrimitives.h"
#include "Fx/FxStutter.h"
#include "FxTargets.h"

#include <algorithm>
#include <cmath>
#include <tuple>
#include <utility>

namespace j37dsp
{

class FxRack
{
public:
    struct Amounts
    {
        float wah = 0.0f, gate = 0.0f;
        float bitcrusher = 0.0f, rateCrusher = 0.0f, ringMod = 0.0f;
        float octaver = 0.0f, pitch = 0.0f, comb = 0.0f, formant = 0.0f;
        float deHarsh = 0.0f, deBox = 0.0f, mouthDeClick = 0.0f, antiSpike = 0.0f;
        float deEsser = 0.0f, chorus = 0.0f, flanger = 0.0f, phaser = 0.0f, tremolo = 0.0f;
        float vibrato = 0.0f, rotary = 0.0f, vocoder = 0.0f, granular = 0.0f, spectral = 0.0f;
        float stutter = 0.0f;
    };

    void prepare (double engineSampleRate)
    {
        rate = engineSampleRate > 0.0 ? engineSampleRate : 48000.0;
        forEachStage ([this] (auto& stage) { stage.prepare (rate); });
        smoothingCoefficient = 1.0f - std::exp (-1.0f
                                                / (0.015f * static_cast<float> (rate)));
        reset();
    }

    void reset()
    {
        forEachStage ([] (auto& stage) { stage.reset(); });
        amounts = Amounts {};
        activeAmounts = 0;
        targetsAbove = anyTargetAboveThreshold();
    }

    void setTargets (const FxTargets& newTargets) noexcept
    {
        targets = newTargets;
        targetsAbove = anyTargetAboveThreshold();
    }

    const Amounts& currentAmounts() const noexcept { return amounts; }

    bool isActive() const noexcept
    {
        return activeAmounts > 0 || targetsAbove;
    }

    // Dedicated CLEANUP module (Anti-Spike -> Mouth De-Click -> De-Box -> De-Harsh -> De-Esser)
    void processCleanup (float& left, float& right, float slotMix) noexcept
    {
        if (slotMix <= mixThreshold) return;
        const auto dL = left, dR = right;
        bool ran = false;
        ran |= runOne (antiSpike, amounts.antiSpike, targets.antiSpike, left, right);
        ran |= runOne (mouthDeClick, amounts.mouthDeClick, targets.mouthDeClick, left, right);
        ran |= runOne (deBox, amounts.deBox, targets.deBox, left, right);
        ran |= runOne (deHarsh, amounts.deHarsh, targets.deHarsh, left, right);
        ran |= runOne (deEsser, amounts.deEsser, targets.deEsser, left, right);
        if (ran && slotMix < fullMixThreshold)
        {
            left = dL + (left - dL) * slotMix;
            right = dR + (right - dR) * slotMix;
        }
    }

    void processGate (float& l, float& r, float m) noexcept { processSingle (gate, amounts.gate, targets.gate, l, r, m); }

    // 15 dedicated optional creative FX modules
    void processChorus   (float& l, float& r, float m) noexcept { processSingle (chorus, amounts.chorus, targets.chorus, l, r, m); }
    void processFlanger  (float& l, float& r, float m) noexcept { processSingle (flanger, amounts.flanger, targets.flanger, l, r, m); }
    void processPhaser   (float& l, float& r, float m) noexcept { processSingle (phaser, amounts.phaser, targets.phaser, l, r, m); }
    void processTremolo  (float& l, float& r, float m) noexcept { processSingle (tremolo, amounts.tremolo, targets.tremolo, l, r, m); }
    void processVibrato  (float& l, float& r, float m) noexcept { processSingle (vibrato, amounts.vibrato, targets.vibrato, l, r, m); }
    void processRotary   (float& l, float& r, float m) noexcept { processSingle (rotary, amounts.rotary, targets.rotary, l, r, m); }
    void processWah      (float& l, float& r, float m) noexcept { processSingle (wah, amounts.wah, targets.wah, l, r, m); }
    void processComb     (float& l, float& r, float m) noexcept { processSingle (comb, amounts.comb, targets.comb, l, r, m); }
    void processFormant  (float& l, float& r, float m) noexcept { processSingle (formant, amounts.formant, targets.formant, l, r, m); }
    void processSpectral (float& l, float& r, float m) noexcept { processSingle (spectralGate, amounts.spectral, targets.spectral, l, r, m); }
    void processRingMod  (float& l, float& r, float m) noexcept { processSingle (ringModulator, amounts.ringMod, targets.ringMod, l, r, m); }
    void processVocoder  (float& l, float& r, float m) noexcept { processSingle (vocoder, amounts.vocoder, targets.vocoder, l, r, m); }

    void processCrusher (float& left, float& right, float slotMix) noexcept
    {
        if (slotMix <= mixThreshold) return;
        const auto dL = left, dR = right;
        bool ran = false;
        ran |= runOne (bitcrusher, amounts.bitcrusher, targets.bitcrusher, left, right);
        ran |= runOne (rateCrusher, amounts.rateCrusher, targets.rateCrusher, left, right);
        if (ran && slotMix < fullMixThreshold)
        {
            left = dL + (left - dL) * slotMix;
            right = dR + (right - dR) * slotMix;
        }
    }

    void processPitch (float& left, float& right, float slotMix) noexcept
    {
        if (slotMix <= mixThreshold) return;
        const auto dL = left, dR = right;
        bool ran = false;
        ran |= runOne (octaver, amounts.octaver, targets.octaver, left, right);
        step (amounts.pitch, targets.pitch);
        if (amounts.pitch > threshold)
        {
            pitchShifter.setSemitones (amounts.pitch * 12.0f);
            float pL = left, pR = right;
            pitchShifter.process (pL, pR);
            const float engage = std::min (1.0f, amounts.pitch * 20.0f);
            left += (pL - left) * engage;
            right += (pR - right) * engage;
            ran = true;
        }
        {
            const float speedDev = std::abs (targets.speed - 0.5f);
            if (speedDev > 0.25f)
            {
                float sL = left, sR = right;
                speed.process (sL, sR, targets.speed);
                const float engage = std::min (1.0f, (speedDev - 0.25f) * 8.0f);
                left += (sL - left) * engage;
                right += (sR - right) * engage;
                ran = true;
            }
            else
            {
                float dummyL = left, dummyR = right;
                speed.process (dummyL, dummyR, targets.speed);
            }
        }
        if (ran && slotMix < fullMixThreshold)
        {
            left = dL + (left - dL) * slotMix;
            right = dR + (right - dR) * slotMix;
        }
    }

    void processGranular (float& left, float& right, float slotMix) noexcept
    {
        if (slotMix <= mixThreshold) return;
        const auto dL = left, dR = right;
        bool ran = false;
        ran |= runOne (granular, amounts.granular, targets.granular, left, right);
        ran |= runOne (stutter, amounts.stutter, targets.stutter, left, right);
        if (ran && slotMix < fullMixThreshold)
        {
            left = dL + (left - dL) * slotMix;
            right = dR + (right - dR) * slotMix;
        }
    }

    /** Standalone combined pass (used by tests/fx/fx_test.cpp). */
    void processSample (float& left, float& right) noexcept;

private:
    auto stages() noexcept
    {
        return std::tie (wah, gate, antiSpike, mouthDeClick, bitcrusher, rateCrusher,
                         ringModulator, octaver, pitchShifter, comb, formant,
                         deBox, deHarsh, deEsser, chorus, flanger, phaser, tremolo,
                         vibrato, rotary, vocoder, granular, spectralGate, stutter, speed);
    }

    template <typename Operation>
    void forEachStage (Operation operation)
    {
        std::apply ([&operation] (auto&... stage) { (operation (stage), ...); }, stages());
    }

    template <typename Stage>
    bool runOne (Stage& stage, float& amount, float target, float& left, float& right) noexcept
    {
        step (amount, target);
        if (amount <= threshold)
            return false;
        stage.process (left, right, amount);
        return true;
    }

    template <typename Stage>
    void processSingle (Stage& stage, float& amount, float target,
                        float& left, float& right, float slotMix) noexcept
    {
        if (slotMix <= mixThreshold) return;
        const auto dL = left, dR = right;
        if (runOne (stage, amount, target, left, right) && slotMix < fullMixThreshold)
        {
            left = dL + (left - dL) * slotMix;
            right = dR + (right - dR) * slotMix;
        }
    }

    static constexpr float threshold = 1.0e-4f;
    static constexpr float mixThreshold = 1.0e-5f;
    static constexpr float fullMixThreshold = 0.999999f;

    bool anyTargetAboveThreshold() const noexcept
    {
        const float* const list[] = {
            &targets.wah,        &targets.gate,
            &targets.bitcrusher, &targets.rateCrusher, &targets.ringMod,
            &targets.octaver,    &targets.pitch,       &targets.comb,
            &targets.formant,    &targets.deHarsh,     &targets.deBox,
            &targets.mouthDeClick, &targets.antiSpike, &targets.deEsser,
            &targets.chorus,     &targets.flanger,     &targets.phaser,
            &targets.tremolo,    &targets.vibrato,     &targets.rotary,
            &targets.vocoder,    &targets.granular,    &targets.spectral,
            &targets.stutter,
        };

        for (const auto* amount : list)
            if (*amount > threshold)
                return true;

        return std::abs (targets.speed - 0.5f) > threshold;
    }

    void step (float& value, float target) noexcept
    {
        const auto wasSilent = value <= 0.0f;
        value += (target - value) * smoothingCoefficient;
        if (target < threshold && value < threshold)
            value = 0.0f;
        if (wasSilent != (value <= 0.0f))
            activeAmounts += wasSilent ? 1 : -1;
    }

    j37dsp::fx::EnvelopeWah wah;
    j37dsp::fx::Gate gate;
    j37dsp::fx::Bitcrusher bitcrusher;
    j37dsp::fx::RateCrusher rateCrusher;
    j37dsp::fx::RingModulator ringModulator;
    j37dsp::fx::Octaver octaver;
    j37dsp::fx::PitchShifter pitchShifter;
    j37dsp::fx::CombFilter comb;
    j37dsp::fx::FormantFilter formant;
    j37dsp::fx::AntiSpike antiSpike;
    j37dsp::fx::MouthDeClick mouthDeClick;
    j37dsp::fx::DeBox deBox;
    j37dsp::fx::DeHarsh deHarsh;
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

    int activeAmounts = 0;
    bool targetsAbove = false;
    double rate = 48000.0;
    float smoothingCoefficient = 0.001f;
};

inline void FxRack::processSample (float& left, float& right) noexcept
{
    processWah (left, right, 1.0f);
    processGate (left, right, 1.0f);
    processCleanup (left, right, 1.0f);
    processCrusher (left, right, 1.0f);
    processRingMod (left, right, 1.0f);
    processComb (left, right, 1.0f);
    processFormant (left, right, 1.0f);
    processChorus (left, right, 1.0f);
    processFlanger (left, right, 1.0f);
    processPhaser (left, right, 1.0f);
    processTremolo (left, right, 1.0f);
    processVibrato (left, right, 1.0f);
    processRotary (left, right, 1.0f);
    processVocoder (left, right, 1.0f);
    processGranular (left, right, 1.0f);
    processSpectral (left, right, 1.0f);
    processPitch (left, right, 1.0f);
}

} // namespace j37dsp
