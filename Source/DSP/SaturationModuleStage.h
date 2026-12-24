// =============================================================================
//  Dedicated single-flavor saturation stage for modular Mix Box saturation slots
//  (VALVE, PENTODE, TRIODE, TRANSISTOR, TRANSFORMER, FOLD, GLASS, DIGITAL).
//
//  Real-time safe: zero heap allocations, zero locks, NaN-safe, and bit-exact
//  zero-CPU bypass when mix or drive is idle.
// =============================================================================
#pragma once

#include "SaturationCore.h"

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
        explicit SaturationModuleStage (SaturationFlavor flavorIn = SaturationFlavor::valve) noexcept
            : flavor (flavorIn)
        {
        }

        void prepare (float sampleRateIn) noexcept
        {
            sampleRate = sampleRateIn > 1.0f ? sampleRateIn : 48000.0f;
            for (auto& c : core)
                c.prepare (sampleRate);
            reset();
        }

        void reset() noexcept
        {
            for (auto& c : core)
                c.reset();
            toneLpState.fill (0.0f);
            cachedTone = -1.0f;
            cachedToneAlpha = 0.25f;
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

        /** Processes a single sample for channel `ch` (0 or 1).
            `drive` in 0..1, `bias` in 0..1 (0.5 = symmetric), `tone` in 0..1 (0.5 = flat),
            `mix` in 0..1 (0 = dry bypass). */
        float processSample (int ch, float x, float drive, float bias, float tone, float mix) noexcept
        {
            if (mix <= 1.0e-5f || drive <= 1.0e-5f)
                return x;
            if (! std::isfinite (x))
                return 0.0f;

            const auto cIdx = static_cast<std::size_t> (ch == 0 ? 0 : 1);
            auto& sc = core[cIdx];

            switch (flavor)
            {
                case SaturationFlavor::valve:       if (sc.valveOff)       return x; break;
                case SaturationFlavor::pentode:     if (sc.pentodeOff)     return x; break;
                case SaturationFlavor::triode:      if (sc.triodeOff)      return x; break;
                case SaturationFlavor::transistor:  if (sc.transistorOff)  return x; break;
                case SaturationFlavor::transformer: if (sc.transformerOff) return x; break;
                case SaturationFlavor::digital:     if (sc.digitalOff)     return x; break;
                case SaturationFlavor::fold:
                case SaturationFlavor::glass:
                    break;
            }

            // Map normalized 0..1 drive & bias into SaturationCore's physical range
            const float clampedDrive = juce::jlimit (0.0f, 1.0f, drive);
            const float physDrive = clampedDrive * SaturationCore::shaperDriveRange;
            const float asymmetry = (juce::jlimit (0.0f, 1.0f, bias) - 0.5f) * 0.55f;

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

            // Gentle musical tone tilt centered at 0.5 (below 0.5 warms highs; above 0.5 lifts upper harmonics)
            const float tClamped = juce::jlimit (0.0f, 1.0f, tone);
            if (std::abs (tClamped - cachedTone) > 1.0e-4f)
            {
                const float lpCutHz = 1800.0f + tClamped * 14000.0f;
                cachedToneAlpha = 1.0f - std::exp (-6.283185307179586f * lpCutHz / sampleRate);
                cachedTone = tClamped;
            }
            float& lp = toneLpState[cIdx];
            lp += cachedToneAlpha * (wet - lp);
            if (! std::isfinite (lp) || std::abs (lp) < 1.0e-18f)
                lp = 0.0f;

            float toned = wet;
            if (tClamped < 0.495f)
            {
                const float darkAmt = (0.5f - tClamped) * 2.0f;
                toned = wet + (lp - wet) * darkAmt;
            }
            else if (tClamped > 0.505f)
            {
                const float brightAmt = (tClamped - 0.5f) * 0.70f;
                toned = wet + (wet - lp) * brightAmt;
            }

            // Smooth low-drive engage ramp avoids a step click crossing drive = 1e-5.
            const float driveRamp = std::min (1.0f, clampedDrive * 20.0f);
            return x + (toned - x) * juce::jlimit (0.0f, 1.0f, mix) * driveRamp;
        }

    private:
        SaturationFlavor flavor;
        float sampleRate = 48000.0f;
        std::array<SaturationCore, 2> core {};
        std::array<float, 2> toneLpState { 0.0f, 0.0f };
        float cachedTone = -1.0f;
        float cachedToneAlpha = 0.25f;
    };
}
