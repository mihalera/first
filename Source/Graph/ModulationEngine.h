// =============================================================================
//  Block-rate ModulationEngine for Mix Box (Stage 4).
//
//  Provides:
//    * 8-macro bank (macros[0..7]), normalized [0, 1]
//    * 4 block-rate LFOs (sine, triangle, saw, deterministic S&H), [-1, 1]
//    * 2 block-rate envelope followers (env0, env1), [0, 1]
//    * Up to 32 bounded modulation routes summing into 64 target offsets
//    * Shared creativeIntensity scaler (0.0 -> strictly zero offsets)
//
//  Header-only, zero JUCE dependency, zero heap allocation, zero locks,
//  zero libm transcendentals inside processBlock() (uses fastSin01 and
//  j37math::fastExp2).
// =============================================================================
#pragma once

#include "../DSP/Fx/FxPrimitives.h"
#include "../DSP/J37Math.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace mibox
{
    inline constexpr std::size_t modMacroCount = 8;
    inline constexpr std::size_t modLfoCount = 4;
    inline constexpr std::size_t modEnvCount = 2;
    inline constexpr std::size_t modMaxTargets = 64;
    inline constexpr std::size_t modMaxRoutes = 32;

    enum class ModSource : std::uint8_t
    {
        macro0 = 0,
        macro1 = 1,
        macro2 = 2,
        macro3 = 3,
        macro4 = 4,
        macro5 = 5,
        macro6 = 6,
        macro7 = 7,
        lfo0 = 8,
        lfo1 = 9,
        lfo2 = 10,
        lfo3 = 11,
        env0 = 12,
        env1 = 13
    };

    enum class ModLfoShape : std::uint8_t
    {
        sine = 0,
        triangle = 1,
        saw = 2,
        sampleAndHold = 3
    };

    struct ModLfoConfig
    {
        float rateHz = 0.5f;
        bool tempoSync = false;
        float syncCyclesPerBeat = 0.25f;
        ModLfoShape shape = ModLfoShape::sine;
    };

    struct ModEnvConfig
    {
        float attackMs = 10.0f;
        float releaseMs = 150.0f;
        float gain = 1.0f;
    };

    struct ModRoute
    {
        bool enabled = false;
        ModSource source = ModSource::macro0;
        std::uint16_t targetIndex = 0;
        float depth = 0.0f;
        float minBound = -1.0f;
        float maxBound = 1.0f;
    };

    class ModulationEngine
    {
    public:
        ModulationEngine() noexcept
        {
            targetMinBounds.fill (-1.0f);
            targetMaxBounds.fill (1.0f);
            reset();
        }

        void prepare (double sampleRateIn) noexcept
        {
            sampleRate = sampleRateIn > 1.0 ? sampleRateIn : 48000.0;
            (void) j37dsp::fx::fastSin01 (0.0f);
            reset();
        }

        void reset() noexcept
        {
            targetOffsets.fill (0.0f);
            for (std::size_t i = 0; i < modLfoCount; ++i)
            {
                lfoState[i].phase = 0.0f;
                lfoState[i].shValue = 0.0f;
                lfoState[i].rngState = lfoState[i].seed;
                lfoValues[i] = 0.0f;
            }
            for (std::size_t i = 0; i < modEnvCount; ++i)
                envValues[i] = 0.0f;
        }

        void setSeed (std::uint32_t baseSeed) noexcept
        {
            const std::uint32_t safe = baseSeed != 0u ? baseSeed : 0x6d2b79f5u;
            for (std::size_t i = 0; i < modLfoCount; ++i)
            {
                lfoState[i].seed = safe ^ (0x9e3779b9u * static_cast<std::uint32_t> (i + 1));
                if (lfoState[i].seed == 0u)
                    lfoState[i].seed = 0x6d2b79f5u;
                lfoState[i].rngState = lfoState[i].seed;
            }
        }

        void setMacro (std::size_t index, float value01) noexcept
        {
            if (index < modMacroCount)
                macroValues[index] = std::clamp (value01, 0.0f, 1.0f);
        }

        float getMacro (std::size_t index) const noexcept
        {
            return index < modMacroCount ? macroValues[index] : 0.0f;
        }

        void setLfoConfig (std::size_t index, const ModLfoConfig& cfg) noexcept
        {
            if (index < modLfoCount)
                lfoConfigs[index] = cfg;
        }

        void setEnvConfig (std::size_t index, const ModEnvConfig& cfg) noexcept
        {
            if (index < modEnvCount)
                envConfigs[index] = cfg;
        }

        void setRoute (std::size_t index, const ModRoute& route) noexcept
        {
            if (index < modMaxRoutes)
                routes[index] = route;
        }

        void clearRoutes() noexcept
        {
            for (auto& r : routes)
                r.enabled = false;
            targetOffsets.fill (0.0f);
        }

        void setTargetBounds (std::size_t targetIndex, float minVal, float maxVal) noexcept
        {
            if (targetIndex < modMaxTargets)
            {
                targetMinBounds[targetIndex] = std::min (minVal, maxVal);
                targetMaxBounds[targetIndex] = std::max (minVal, maxVal);
            }
        }

        void setCreativeIntensity (float intensity01) noexcept
        {
            creativeIntensity = std::clamp (intensity01, 0.0f, 1.0f);
        }

        float getCreativeIntensity() const noexcept { return creativeIntensity; }

        void processBlock (const float* left, const float* right, int numSamples,
                           double sampleRateIn, double hostTempoBpm) noexcept
        {
            const double sr = sampleRateIn > 1.0 ? sampleRateIn : sampleRate;
            const double dt = (numSamples > 0) ? (static_cast<double> (numSamples) / sr) : 0.0;
            const double safeBpm = std::clamp (hostTempoBpm, 20.0, 300.0);

            // 1. Advance 4 block-rate LFOs.
            for (std::size_t i = 0; i < modLfoCount; ++i)
            {
                const auto& cfg = lfoConfigs[i];
                auto& st = lfoState[i];
                const double hz = cfg.tempoSync
                                      ? (safeBpm / 60.0) * static_cast<double> (std::max (0.01f, cfg.syncCyclesPerBeat))
                                      : static_cast<double> (std::clamp (cfg.rateHz, 0.0f, 50.0f));
                const double advance = hz * dt;
                const double prevPhase = static_cast<double> (st.phase);
                double nextPhase = prevPhase + advance;
                const bool wrapped = (nextPhase >= 1.0);
                while (nextPhase >= 1.0)
                    nextPhase -= 1.0;
                st.phase = static_cast<float> (nextPhase);

                switch (cfg.shape)
                {
                    case ModLfoShape::sine:
                        lfoValues[i] = j37dsp::fx::fastSin01 (st.phase);
                        break;
                    case ModLfoShape::triangle:
                        lfoValues[i] = (st.phase < 0.5f)
                                           ? (4.0f * st.phase - 1.0f)
                                           : (3.0f - 4.0f * st.phase);
                        break;
                    case ModLfoShape::saw:
                        lfoValues[i] = 2.0f * st.phase - 1.0f;
                        break;
                    case ModLfoShape::sampleAndHold:
                        if (wrapped || (prevPhase < 1.0e-7 && advance <= 1.0e-7))
                            st.shValue = nextBipolarRandom (st.rngState);
                        lfoValues[i] = st.shValue;
                        break;
                }
            }

            // 2. Measure block peak for envelope followers (zero heap, zero libm pow/exp).
            float blockPeak = 0.0f;
            if (left != nullptr && numSamples > 0)
            {
                for (int n = 0; n < numSamples; ++n)
                {
                    const float aL = std::isfinite (left[n]) ? std::abs (left[n]) : 0.0f;
                    const float aR = (right != nullptr && std::isfinite (right[n])) ? std::abs (right[n]) : aL;
                    blockPeak = std::max (blockPeak, std::max (aL, aR));
                }
            }

            const float dtMs = static_cast<float> (dt * 1000.0);
            for (std::size_t i = 0; i < modEnvCount; ++i)
            {
                const auto& cfg = envConfigs[i];
                const float target = std::clamp (blockPeak * std::max (0.0f, cfg.gain), 0.0f, 1.0f);
                const float tauMs = target > envValues[i]
                                        ? std::max (0.1f, cfg.attackMs)
                                        : std::max (0.5f, cfg.releaseMs);
                // exp(-dt / tau) == 2^(-dt / (tau * ln(2)))
                const float alpha = dtMs > 0.0f
                                        ? (1.0f - j37math::fastExp2 (-1.4426950408889634f * dtMs / tauMs))
                                        : 0.0f;
                envValues[i] += alpha * (target - envValues[i]);
                if (! std::isfinite (envValues[i]) || envValues[i] < 1.0e-18f)
                    envValues[i] = 0.0f;
                envValues[i] = std::clamp (envValues[i], 0.0f, 1.0f);
            }

            // 3. Accumulate bounded routes into targetOffsets.
            targetOffsets.fill (0.0f);
            if (creativeIntensity <= 1.0e-6f)
                return;

            std::array<bool, modMaxTargets> touched {};
            std::array<float, modMaxTargets> routeMin {};
            std::array<float, modMaxTargets> routeMax {};

            for (const auto& r : routes)
            {
                if (! r.enabled || r.targetIndex >= modMaxTargets)
                    continue;
                const auto t = static_cast<std::size_t> (r.targetIndex);
                const float srcVal = readSource (r.source);
                const float contrib = std::clamp (srcVal * r.depth * creativeIntensity,
                                                  std::min (r.minBound, r.maxBound),
                                                  std::max (r.minBound, r.maxBound));
                targetOffsets[t] += contrib;
                if (! touched[t])
                {
                    touched[t] = true;
                    routeMin[t] = std::min (r.minBound, r.maxBound);
                    routeMax[t] = std::max (r.minBound, r.maxBound);
                }
                else
                {
                    routeMin[t] = std::min (routeMin[t], std::min (r.minBound, r.maxBound));
                    routeMax[t] = std::max (routeMax[t], std::max (r.minBound, r.maxBound));
                }
            }

            for (std::size_t t = 0; t < modMaxTargets; ++t)
            {
                if (! touched[t])
                    continue;
                const float lo = std::max (targetMinBounds[t], routeMin[t]);
                const float hi = std::min (targetMaxBounds[t], routeMax[t]);
                targetOffsets[t] = std::clamp (targetOffsets[t], std::min (lo, hi), std::max (lo, hi));
            }
        }

        const std::array<float, modMacroCount>& macros() const noexcept { return macroValues; }
        const std::array<float, modLfoCount>& lfos() const noexcept { return lfoValues; }
        const std::array<float, modEnvCount>& envelopes() const noexcept { return envValues; }
        const std::array<float, modMaxTargets>& offsets() const noexcept { return targetOffsets; }
        float getOffset (std::size_t targetIndex) const noexcept
        {
            return targetIndex < modMaxTargets ? targetOffsets[targetIndex] : 0.0f;
        }

    private:
        static float nextBipolarRandom (std::uint32_t& state) noexcept
        {
            if (state == 0u)
                state = 0x6d2b79f5u;
            state ^= state << 13;
            state ^= state >> 17;
            state ^= state << 5;
            return static_cast<float> (state & 0x00ffffffu) * (1.0f / 8388608.0f) - 1.0f;
        }

        float readSource (ModSource src) const noexcept
        {
            const auto idx = static_cast<std::size_t> (src);
            if (idx < modMacroCount)
                return macroValues[idx];
            if (idx < modMacroCount + modLfoCount)
                return lfoValues[idx - modMacroCount];
            if (idx < modMacroCount + modLfoCount + modEnvCount)
                return envValues[idx - modMacroCount - modLfoCount];
            return 0.0f;
        }

        double sampleRate = 48000.0;
        float creativeIntensity = 1.0f;
        std::array<float, modMacroCount> macroValues {};
        std::array<ModLfoConfig, modLfoCount> lfoConfigs {};
        struct LfoRuntime
        {
            float phase = 0.0f;
            float shValue = 0.0f;
            std::uint32_t seed = 0x6d2b79f5u;
            std::uint32_t rngState = 0x6d2b79f5u;
        };
        std::array<LfoRuntime, modLfoCount> lfoState {
            LfoRuntime { 0.0f, 0.0f, 0x6d2b79f5u, 0x6d2b79f5u },
            LfoRuntime { 0.0f, 0.0f, 0x12345678u, 0x12345678u },
            LfoRuntime { 0.0f, 0.0f, 0x9e3779b9u, 0x9e3779b9u },
            LfoRuntime { 0.0f, 0.0f, 0xa5a5a5a5u, 0xa5a5a5a5u }
        };
        std::array<float, modLfoCount> lfoValues {};
        std::array<ModEnvConfig, modEnvCount> envConfigs {};
        std::array<float, modEnvCount> envValues {};
        std::array<ModRoute, modMaxRoutes> routes {};
        std::array<float, modMaxTargets> targetMinBounds {};
        std::array<float, modMaxTargets> targetMaxBounds {};
        std::array<float, modMaxTargets> targetOffsets {};
    };
} // namespace mibox
