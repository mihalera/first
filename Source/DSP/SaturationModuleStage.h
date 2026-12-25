// =============================================================================
//  Dedicated single-flavor saturation stage for modular Mix Box saturation slots
//  (VALVE, PENTODE, TRIODE, TRANSISTOR, TRANSFORMER, FOLD, GLASS, DIGITAL).
//
//  Real-time safe: zero heap allocations, zero locks, NaN-safe, and bit-exact
//  zero-CPU bypass when mix or drive is idle.
// =============================================================================
#pragma once

#include "J37Math.h"
#include "LinearPhaseOversampler.h"
#include "SaturationCore.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace mibox
{
    enum class SaturationFlavor : int
    {
        valve = 0,
        pentode = 1,
        triode = 2,
        transistor = 3,
        transformer = 4,
        fold = 5,
        glass = 6,
        digital = 7
    };

    inline constexpr std::size_t saturationFlavorCount = 8;

    class SaturationModuleStage
    {
    public:
        static constexpr int maxDryDelayRing = 64;

        explicit SaturationModuleStage (SaturationFlavor flavorIn = SaturationFlavor::valve) noexcept
            : flavor (flavorIn)
        {
        }

        void prepare (float sampleRateIn, int maxBlockSizeIn = 512) noexcept
        {
            sampleRate = sampleRateIn > 1.0f ? sampleRateIn : 48000.0f;
            preparedMaxBlock = std::max (1, maxBlockSizeIn);
            const float activeRate = sampleRate * static_cast<float> (multiplierForFactor (osFactor));
            for (auto& c : core)
                c.prepare (activeRate);
            agAlpha = 1.0f - std::exp (-1.0f / (0.150f * sampleRate));
            reset();
        }

        void reset() noexcept
        {
            for (auto& c : core)
                c.reset();
            for (auto& o : oversamplers)
                o.reset();
            for (auto& r : dryDelayRing)
                r.fill (0.0f);
            dryDelayWritePos = 0;
            toneLpState.fill (0.0f);
            inPower = 0.0f;
            wetPower = 0.0f;
            autoGainSmooth = 1.0f;
            autoGainTarget = 1.0f;
            autoGainCounter = 0;
            cachedTone = -1.0f;
            cachedToneAlpha = 0.25f;
        }

        void setOversampleFactor (int factor) noexcept
        {
            const auto next = factorForInt (factor);
            if (next == osFactor)
                return;
            osFactor = next;
            const float activeRate = sampleRate * static_cast<float> (multiplierForFactor (osFactor));
            for (auto& c : core)
                c.prepare (activeRate);
            for (auto& o : oversamplers)
                o.reset();
            for (auto& r : dryDelayRing)
                r.fill (0.0f);
            dryDelayWritePos = 0;
            toneLpState.fill (0.0f);
            cachedTone = -1.0f;
        }

        int getOversampleFactor() const noexcept { return multiplierForFactor (osFactor); }

        int getLatencySamples() const noexcept
        {
            return j37dsp::LinearPhaseOversampler::latencySamples (osFactor);
        }

        void setAutoGain (bool enabled) noexcept
        {
            if (autoGainEnabled == enabled)
                return;
            autoGainEnabled = enabled;
            inPower = 0.0f;
            wetPower = 0.0f;
            autoGainSmooth = 1.0f;
            autoGainTarget = 1.0f;
            autoGainCounter = 0;
        }

        bool isAutoGainEnabled() const noexcept { return autoGainEnabled; }

        /** Block-rate tone coefficient update (single exact std::exp per block). */
        void prepareBlock (float tone) noexcept
        {
            const float tClamped = std::clamp (tone, 0.0f, 1.0f);
            if (std::abs (tClamped - cachedTone) > 1.0e-4f)
            {
                const float activeRate = sampleRate * static_cast<float> (multiplierForFactor (osFactor));
                const float lpCutHz = 1800.0f + tClamped * 14000.0f;
                cachedToneAlpha = 1.0f - std::exp (-6.283185307179586f * lpCutHz / activeRate);
                cachedTone = tClamped;
            }
        }

        void setVoice (int voiceIndex) noexcept
        {
            for (auto& c : core)
            {
                switch (flavor)
                {
                    case SaturationFlavor::valve:       c.setValveVoice (voiceIndex); break;
                    case SaturationFlavor::pentode:     c.setPentodeVoice (voiceIndex); break;
                    case SaturationFlavor::triode:      c.setTriodeVoice (voiceIndex); break;
                    case SaturationFlavor::transistor:  c.setTransistorVoice (voiceIndex); break;
                    case SaturationFlavor::transformer: c.setTransformerVoice (voiceIndex); break;
                    case SaturationFlavor::digital:     c.setDigitalVoice (voiceIndex); break;
                    case SaturationFlavor::fold:
                    case SaturationFlavor::glass:
                        break;
                }
            }
        }

        /** Processes a single sample for channel `ch` (0 or 1) at base rate (no OS).
            `drive` in 0..1, `bias` in 0..1 (0.5 = symmetric), `tone` in 0..1 (0.5 = flat),
            `mix` in 0..1 (0 = dry bypass). Zero libm transcendentals inside. */
        float processSample (int ch, float x, float drive, float bias, float tone, float mix) noexcept
        {
            if (mix <= 1.0e-5f || drive <= 1.0e-5f)
                return x;
            if (! std::isfinite (x))
                return 0.0f;

            const auto cIdx = static_cast<std::size_t> (ch == 0 ? 0 : 1);
            if (isFlavorOff (cIdx))
                return x;

            const float clampedDrive = std::clamp (drive, 0.0f, 1.0f);
            const float physDrive = clampedDrive * SaturationCore::shaperDriveRange;
            const float asymmetry = (std::clamp (bias, 0.0f, 1.0f) - 0.5f) * 0.55f;

            updateToneAlphaFast (tone);
            float toned = shapeAndTone (cIdx, x, physDrive, asymmetry, tone);

            if (autoGainEnabled)
            {
                inPower += agAlpha * (x * x - inPower);
                wetPower += agAlpha * (toned * toned - wetPower);
                if (! std::isfinite (inPower) || inPower < 1.0e-18f) inPower = 0.0f;
                if (! std::isfinite (wetPower) || wetPower < 1.0e-18f) wetPower = 0.0f;
                if ((++autoGainCounter & 31) == 0)
                    autoGainTarget = std::clamp (std::sqrt ((inPower + 1.0e-8f) / (wetPower + 1.0e-8f)), 0.25f, 4.0f);
                autoGainSmooth += 0.01f * (autoGainTarget - autoGainSmooth);
                toned *= autoGainSmooth;
            }

            // Smooth low-drive engage ramp avoids a step click crossing drive = 1e-5.
            const float driveRamp = std::min (1.0f, clampedDrive * 20.0f);
            return x + (toned - x) * std::clamp (mix, 0.0f, 1.0f) * driveRamp;
        }

        /** Processes a stereo block with optional local linear-phase FIR oversampling
            (1x / 2x / 4x / 8x), exact integer dry delay alignment, and optional
            stereo-linked auto-gain loudness compensation. */
        void processBlock (float* left, float* right, int numSamples,
                           float drive, float bias, float tone, float mix) noexcept
        {
            if (left == nullptr || numSamples <= 0)
                return;

            prepareBlock (tone);

            const bool idle = (mix <= 1.0e-5f || drive <= 1.0e-5f || isFlavorOff (0));
            const int lat = getLatencySamples();

            if (osFactor == j37dsp::LinearPhaseOversampler::Factor::x1)
            {
                if (idle)
                    return;

                const float clampedDrive = std::clamp (drive, 0.0f, 1.0f);
                const float physDrive = clampedDrive * SaturationCore::shaperDriveRange;
                const float asymmetry = (std::clamp (bias, 0.0f, 1.0f) - 0.5f) * 0.55f;
                const float blend = std::clamp (mix, 0.0f, 1.0f) * std::min (1.0f, clampedDrive * 20.0f);

                for (int i = 0; i < numSamples; ++i)
                {
                    const float inL = std::isfinite (left[i]) ? left[i] : 0.0f;
                    const float wetL = shapeAndTone (0, inL, physDrive, asymmetry, tone);
                    if (right != nullptr)
                    {
                        const float inR = std::isfinite (right[i]) ? right[i] : 0.0f;
                        const float wetR = shapeAndTone (1, inR, physDrive, asymmetry, tone);
                        const float ag = updateStereoAutoGain (0.5f * (inL * inL + inR * inR),
                                                               0.5f * (wetL * wetL + wetR * wetR));
                        left[i] = inL + (wetL * ag - inL) * blend;
                        right[i] = inR + (wetR * ag - inR) * blend;
                    }
                    else
                    {
                        const float ag = updateStereoAutoGain (inL * inL, wetL * wetL);
                        left[i] = inL + (wetL * ag - inL) * blend;
                    }
                }
                return;
            }

            const float clampedDrive = std::clamp (drive, 0.0f, 1.0f);
            const float physDrive = clampedDrive * SaturationCore::shaperDriveRange;
            const float asymmetry = (std::clamp (bias, 0.0f, 1.0f) - 0.5f) * 0.55f;
            const float blend = std::clamp (mix, 0.0f, 1.0f) * std::min (1.0f, clampedDrive * 20.0f);

            for (int i = 0; i < numSamples; ++i)
            {
                const float inL = std::isfinite (left[i]) ? left[i] : 0.0f;
                const float inR = (right != nullptr && std::isfinite (right[i])) ? right[i] : 0.0f;

                dryDelayRing[0][static_cast<std::size_t> (dryDelayWritePos)] = inL;
                dryDelayRing[1][static_cast<std::size_t> (dryDelayWritePos)] = inR;
                const int readPos = (dryDelayWritePos - lat + maxDryDelayRing) % maxDryDelayRing;
                const float dryL = dryDelayRing[0][static_cast<std::size_t> (readPos)];
                const float dryR = dryDelayRing[1][static_cast<std::size_t> (readPos)];
                if (++dryDelayWritePos >= maxDryDelayRing)
                    dryDelayWritePos = 0;

                if (idle)
                {
                    left[i] = dryL;
                    if (right != nullptr)
                        right[i] = dryR;
                    continue;
                }

                const float wetL = oversamplers[0].processSample (inL, osFactor,
                    [this, physDrive, asymmetry, tone] (float s) noexcept
                    {
                        return shapeAndTone (0, s, physDrive, asymmetry, tone);
                    });

                if (right != nullptr)
                {
                    const float wetR = oversamplers[1].processSample (inR, osFactor,
                        [this, physDrive, asymmetry, tone] (float s) noexcept
                        {
                            return shapeAndTone (1, s, physDrive, asymmetry, tone);
                        });
                    const float ag = updateStereoAutoGain (0.5f * (dryL * dryL + dryR * dryR),
                                                           0.5f * (wetL * wetL + wetR * wetR));
                    left[i] = dryL + (wetL * ag - dryL) * blend;
                    right[i] = dryR + (wetR * ag - dryR) * blend;
                }
                else
                {
                    const float ag = updateStereoAutoGain (dryL * dryL, wetL * wetL);
                    left[i] = dryL + (wetL * ag - dryL) * blend;
                }
            }
        }

    private:
        static j37dsp::LinearPhaseOversampler::Factor factorForInt (int factor) noexcept
        {
            if (factor >= 8) return j37dsp::LinearPhaseOversampler::Factor::x8;
            if (factor >= 4) return j37dsp::LinearPhaseOversampler::Factor::x4;
            if (factor >= 2) return j37dsp::LinearPhaseOversampler::Factor::x2;
            return j37dsp::LinearPhaseOversampler::Factor::x1;
        }

        static int multiplierForFactor (j37dsp::LinearPhaseOversampler::Factor factor) noexcept
        {
            return j37dsp::LinearPhaseOversampler::factorMultiplier (factor);
        }

        bool isFlavorOff (std::size_t cIdx) const noexcept
        {
            const auto& sc = core[cIdx];
            switch (flavor)
            {
                case SaturationFlavor::valve:       return sc.valveOff;
                case SaturationFlavor::pentode:     return sc.pentodeOff;
                case SaturationFlavor::triode:      return sc.triodeOff;
                case SaturationFlavor::transistor:  return sc.transistorOff;
                case SaturationFlavor::transformer: return sc.transformerOff;
                case SaturationFlavor::digital:     return sc.digitalOff;
                case SaturationFlavor::fold:
                case SaturationFlavor::glass:
                    return false;
            }
            return false;
        }

        void updateToneAlphaFast (float tone) noexcept
        {
            const float tClamped = std::clamp (tone, 0.0f, 1.0f);
            if (std::abs (tClamped - cachedTone) > 1.0e-4f)
            {
                const float activeRate = sampleRate * static_cast<float> (multiplierForFactor (osFactor));
                const float lpCutHz = 1800.0f + tClamped * 14000.0f;
                // 2 * pi / ln(2) = 9.064720283654388f
                cachedToneAlpha = 1.0f - j37math::fastExp2 (-9.064720283654388f * lpCutHz / activeRate);
                cachedTone = tClamped;
            }
        }

        float shapeAndTone (std::size_t cIdx, float x, float physDrive,
                            float asymmetry, float tone) noexcept
        {
            auto& sc = core[cIdx];
            float wet = x;
            switch (flavor)
            {
                case SaturationFlavor::valve:       wet = sc.shapeValve (x, physDrive, asymmetry); break;
                case SaturationFlavor::pentode:     wet = sc.shapePentode (x, physDrive, asymmetry); break;
                case SaturationFlavor::triode:      wet = sc.shapeTriode (x, physDrive, asymmetry); break;
                case SaturationFlavor::transistor:  wet = sc.shapeTransistor (x, physDrive, asymmetry); break;
                case SaturationFlavor::transformer: wet = sc.shapeTransformer (x, physDrive, asymmetry); break;
                case SaturationFlavor::fold:        wet = sc.shapeFold (x, physDrive, asymmetry); break;
                case SaturationFlavor::glass:       wet = sc.shapeGlass (x, physDrive, asymmetry); break;
                case SaturationFlavor::digital:     wet = sc.shapeDigital (x, physDrive, asymmetry); break;
            }

            if (! std::isfinite (wet))
                wet = x;

            float& lp = toneLpState[cIdx];
            lp += cachedToneAlpha * (wet - lp);
            if (! std::isfinite (lp) || std::abs (lp) < 1.0e-18f)
                lp = 0.0f;

            const float tClamped = std::clamp (tone, 0.0f, 1.0f);
            if (tClamped < 0.495f)
            {
                const float darkAmt = (0.5f - tClamped) * 2.0f;
                return wet + (lp - wet) * darkAmt;
            }
            if (tClamped > 0.505f)
            {
                const float brightAmt = (tClamped - 0.5f) * 0.70f;
                return wet + (wet - lp) * brightAmt;
            }
            return wet;
        }

        float updateStereoAutoGain (float inPow, float wetPow) noexcept
        {
            if (! autoGainEnabled)
                return 1.0f;
            inPower += agAlpha * (inPow - inPower);
            wetPower += agAlpha * (wetPow - wetPower);
            if (! std::isfinite (inPower) || inPower < 1.0e-18f) inPower = 0.0f;
            if (! std::isfinite (wetPower) || wetPower < 1.0e-18f) wetPower = 0.0f;
            if ((++autoGainCounter & 31) == 0)
                autoGainTarget = std::clamp (std::sqrt ((inPower + 1.0e-8f) / (wetPower + 1.0e-8f)), 0.25f, 4.0f);
            autoGainSmooth += 0.01f * (autoGainTarget - autoGainSmooth);
            return autoGainSmooth;
        }

        SaturationFlavor flavor;
        float sampleRate = 48000.0f;
        int preparedMaxBlock = 512;
        j37dsp::LinearPhaseOversampler::Factor osFactor = j37dsp::LinearPhaseOversampler::Factor::x1;
        std::array<SaturationCore, 2> core {};
        std::array<j37dsp::LinearPhaseOversampler, 2> oversamplers {};
        std::array<std::array<float, maxDryDelayRing>, 2> dryDelayRing {};
        int dryDelayWritePos = 0;
        std::array<float, 2> toneLpState { 0.0f, 0.0f };
        float cachedTone = -1.0f;
        float cachedToneAlpha = 0.25f;
        bool autoGainEnabled = false;
        float agAlpha = 0.00014f;
        float inPower = 0.0f;
        float wetPower = 0.0f;
        float autoGainSmooth = 1.0f;
        float autoGainTarget = 1.0f;
        int autoGainCounter = 0;
    };
}
