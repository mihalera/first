// =============================================================================
//  Self-contained planar ChainNode modules for TAPE, DELAY, SPACE, and VINYL
//  (Stage 4 decoupling from shared FirstAudioProcessor scratch buffers).
//
//  Every node owns all of its DSP state and delay memory, performs zero heap
//  allocations in process()/reset(), and passes dry audio bit-exact when idle
//  or bypassed. Ready to replace Stage 1 monolithic adapters in Stage 7.
// =============================================================================
#pragma once

#include "ChainNode.h"
#include "ModulationEngine.h"

#include "../DSP/DattorroRoom.h"
#include "../DSP/DelayTime.h"
#include "../DSP/Fx/FxPrimitives.h"
#include "../DSP/J37Math.h"
#include "../DSP/SaturationCore.h"
#include "../DSP/StereoDelayFeedback.h"
#include "../DSP/TapeHeadPoles.h"
#include "../DSP/VinylStage.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace mibox
{
    inline ModulationFrame makeModulationFrame (const ModulationEngine& engine) noexcept
    {
        ModulationFrame frame;
        frame.macros = engine.macros();
        frame.offsets = std::span<const float> (engine.offsets().data(), engine.offsets().size());
        frame.creativeIntensity = engine.getCreativeIntensity();
        return frame;
    }

    // =========================================================================
    //  TapeChainNode: self-contained magnetic saturation, head poles, and
    //  wow/flutter pitch wobble.
    // =========================================================================
    class TapeChainNode final : public ChainNode
    {
    public:
        void setDrive (float value01) noexcept { drive01 = std::clamp (value01, 0.0f, 1.0f); }
        void setBias (float value01) noexcept { bias01 = std::clamp (value01, 0.0f, 1.0f); }
        void setWow (float value01) noexcept { wow01 = std::clamp (value01, 0.0f, 1.0f); }
        void setFlutter (float value01) noexcept { flutter01 = std::clamp (value01, 0.0f, 1.0f); }
        void setTone (float value01) noexcept { tone01 = std::clamp (value01, 0.0f, 1.0f); }
        void setMix (float value01) noexcept { mix01 = std::clamp (value01, 0.0f, 1.0f); }
        void setModTargetDrive (int targetIdx) noexcept { modTargetDrive = targetIdx; }

        void prepare (double sampleRateIn, int, int) override
        {
            sampleRate = sampleRateIn > 1.0 ? sampleRateIn : 48000.0;
            const int maxDelay = static_cast<int> (std::ceil (sampleRate * 0.030)) + 16;
            for (std::size_t ch = 0; ch < 2; ++ch)
            {
                satCore[ch].prepare (static_cast<float> (sampleRate));
                wobbleDelay[ch].prepare (maxDelay);
                headGapLp[ch].setCutoff (14000.0f, sampleRate);
                hfDampLp[ch].setCutoff (16000.0f, sampleRate);
                dcBlockHp[ch].setCutoff (12.0f, sampleRate);
            }
            wowLfo.setRate (0.55f, sampleRate);
            flutterLfo.setRate (5.8f, sampleRate);
            baseDelaySamples = static_cast<float> (sampleRate * 0.008);
            reset();
        }

        void reset() noexcept override
        {
            for (std::size_t ch = 0; ch < 2; ++ch)
            {
                satCore[ch].reset();
                wobbleDelay[ch].reset();
                headGapLp[ch].reset();
                hfDampLp[ch].reset();
                dcBlockHp[ch].reset();
            }
            wowLfo.reset (0.0f);
            flutterLfo.reset (0.17f);
            cachedTone = -1.0f;
        }

        void process (ProcessContext& ctx) noexcept override
        {
            if (bypass.load (std::memory_order_relaxed))
                return;

            const float intensity = (ctx.mod != nullptr) ? std::clamp (ctx.mod->creativeIntensity, 0.0f, 1.0f) : 1.0f;
            const float driveOffset = (ctx.mod != nullptr && modTargetDrive >= 0)
                                          ? ctx.mod->offsetFor (static_cast<std::size_t> (modTargetDrive))
                                          : 0.0f;
            const float effDrive = std::clamp (drive01 + driveOffset, 0.0f, 1.0f);
            const float effMix = mix01 * intensity;

            const bool neutral = (effMix <= 1.0e-5f)
                              || (effDrive <= 1.0e-5f && wow01 <= 1.0e-5f && flutter01 <= 1.0e-5f
                                  && std::abs (tone01 - 0.5f) <= 1.0e-4f);
            if (neutral)
                return;

            if (std::abs (tone01 - cachedTone) > 1.0e-4f)
            {
                const float gapHz = 4300.0f + tone01 * 19700.0f;
                const auto poles = j37head::makeHeadPoles (gapHz, gapHz * 1.15f, 1.0f, 1.0f,
                                                           static_cast<float> (sampleRate));
                for (std::size_t ch = 0; ch < 2; ++ch)
                {
                    headGapLp[ch].setCutoff (poles.headGapHz, sampleRate);
                    hfDampLp[ch].setCutoff (poles.headDampingHz, sampleRate);
                }
                cachedTone = tone01;
            }

            const int numSamples = ctx.audio.getNumSamples();
            const int numCh = std::min (2, ctx.audio.getNumChannels());
            if (numSamples <= 0 || numCh <= 0)
                return;

            const float physDrive = effDrive * SaturationCore::shaperDriveRange;
            const float asym = (bias01 - 0.5f) * 0.45f;
            const float wowDepth = wow01 * static_cast<float> (sampleRate * 0.0022);
            const float flutterDepth = flutter01 * static_cast<float> (sampleRate * 0.00055);
            const bool wobbleActive = (wow01 > 1.0e-5f || flutter01 > 1.0e-5f);

            for (int i = 0; i < numSamples; ++i)
            {
                const float mod = (wowLfo.next() - 0.5f) * 2.0f * wowDepth
                                + (flutterLfo.next() - 0.5f) * 2.0f * flutterDepth;
                const float delayTap = std::max (4.0f, baseDelaySamples + mod);

                for (int c = 0; c < numCh; ++c)
                {
                    const auto ch = static_cast<std::size_t> (c);
                    float* data = ctx.audio.getWritePointer (c);
                    const float in = std::isfinite (data[i]) ? data[i] : 0.0f;
                    float wet = in;
                    if (wobbleActive)
                    {
                        wobbleDelay[ch].push (in);
                        wet = wobbleDelay[ch].read (delayTap);
                    }
                    if (effDrive > 1.0e-5f)
                        wet = satCore[ch].shapeTape (wet, physDrive, asym);
                    wet = headGapLp[ch].lowPass (wet);
                    wet = hfDampLp[ch].lowPass (wet);
                    wet = dcBlockHp[ch].highPass (wet);
                    if (! std::isfinite (wet))
                        wet = in;
                    data[i] = in + (wet - in) * effMix;
                }
            }
        }

    private:
        double sampleRate = 48000.0;
        float drive01 = 0.0f;
        float bias01 = 0.5f;
        float wow01 = 0.0f;
        float flutter01 = 0.0f;
        float tone01 = 0.5f;
        float mix01 = 1.0f;
        int modTargetDrive = -1;
        float cachedTone = -1.0f;
        float baseDelaySamples = 384.0f;
        std::array<SaturationCore, 2> satCore {};
        std::array<j37dsp::fx::DelayLine, 2> wobbleDelay {};
        std::array<j37dsp::fx::OnePole, 2> headGapLp {};
        std::array<j37dsp::fx::OnePole, 2> hfDampLp {};
        std::array<j37dsp::fx::OnePole, 2> dcBlockHp {};
        j37dsp::fx::Lfo wowLfo;
        j37dsp::fx::Lfo flutterLfo;
    };

    // =========================================================================
    //  DelayChainNode: self-contained stereo/ping-pong feedback delay.
    // =========================================================================
    class DelayChainNode final : public ChainNode
    {
    public:
        void setTimeMs (float ms) noexcept { timeMs = std::clamp (ms, 5.0f, 2000.0f); }
        void setSync (bool enabled) noexcept { syncOn = enabled; }
        void setRateIndex (int idx) noexcept { rateIndex = idx; }
        void setFeedback (float value01) noexcept { feedback01 = std::clamp (value01, 0.0f, 0.95f); }
        void setPingPong (float value01) noexcept { pingPong01 = std::clamp (value01, 0.0f, 1.0f); }
        void setDampingHz (float hz) noexcept { dampingHz = std::clamp (hz, 400.0f, 18000.0f); }
        void setMix (float value01) noexcept { mix01 = std::clamp (value01, 0.0f, 1.0f); }

        void prepare (double sampleRateIn, int, int) override
        {
            sampleRate = sampleRateIn > 1.0 ? sampleRateIn : 48000.0;
            const int maxSamples = static_cast<int> (std::ceil (sampleRate * 2.05)) + 16;
            for (std::size_t ch = 0; ch < 2; ++ch)
            {
                delayLines[ch].prepare (maxSamples);
                dampLp[ch].setCutoff (dampingHz, sampleRate);
                dcHp[ch].setCutoff (30.0f, sampleRate);
            }
            cachedDampHz = dampingHz;
            reset();
        }

        void reset() noexcept override
        {
            for (std::size_t ch = 0; ch < 2; ++ch)
            {
                delayLines[ch].reset();
                dampLp[ch].reset();
                dcHp[ch].reset();
            }
            feedbackState.fill (0.0f);
        }

        void process (ProcessContext& ctx) noexcept override
        {
            if (bypass.load (std::memory_order_relaxed))
                return;

            const float intensity = (ctx.mod != nullptr) ? std::clamp (ctx.mod->creativeIntensity, 0.0f, 1.0f) : 1.0f;
            const float effMix = mix01 * intensity;
            if (effMix <= 1.0e-5f)
                return;

            if (std::abs (dampingHz - cachedDampHz) > 1.0f)
            {
                for (std::size_t ch = 0; ch < 2; ++ch)
                    dampLp[ch].setCutoff (dampingHz, sampleRate);
                cachedDampHz = dampingHz;
            }

            const float effectiveMs = std::clamp (
                j37delay::effectiveDelayMs (timeMs, syncOn, rateIndex, ctx.hostTempoBpm),
                5.0f, 2000.0f);
            const float delaySamples = effectiveMs * 0.001f * static_cast<float> (sampleRate);

            const int numSamples = ctx.audio.getNumSamples();
            const int numCh = std::min (2, ctx.audio.getNumChannels());
            if (numSamples <= 0 || numCh <= 0)
                return;

            for (int i = 0; i < numSamples; ++i)
            {
                std::array<float, 2> fbWrite {};
                std::array<float, 2> wet {};
                std::array<float, 2> dry {};

                for (int c = 0; c < numCh; ++c)
                {
                    const auto ch = static_cast<std::size_t> (c);
                    const float in = ctx.audio.getSample (c, i);
                    dry[ch] = std::isfinite (in) ? in : 0.0f;
                    const float delayed = delayLines[ch].read (delaySamples);
                    wet[ch] = std::isfinite (delayed) ? delayed : 0.0f;
                    const float filtered = dcHp[ch].highPass (dampLp[ch].lowPass (wet[ch]));
                    const float fbSig = j37math::fastTanh (filtered);
                    const float scaledFb = fbSig * feedback01;
                    // Route direct vs cross-feed via StereoDelayFeedback.
                    StereoDelayFeedback::accumulate (fbWrite, c, numCh, scaledFb, pingPong01, true);
                }

                for (int c = 0; c < numCh; ++c)
                {
                    const auto ch = static_cast<std::size_t> (c);
                    const float pushSample = j37dsp::fx::flushDenormal (dry[ch] + fbWrite[ch]);
                    delayLines[ch].push (pushSample);
                    ctx.audio.setSample (c, i, dry[ch] + (wet[ch] - dry[ch]) * effMix);
                }
            }
        }

    private:
        double sampleRate = 48000.0;
        float timeMs = 250.0f;
        bool syncOn = false;
        int rateIndex = 2;
        float feedback01 = 0.35f;
        float pingPong01 = 0.0f;
        float dampingHz = 6000.0f;
        float cachedDampHz = 6000.0f;
        float mix01 = 0.0f;
        std::array<j37dsp::fx::DelayLine, 2> delayLines {};
        std::array<j37dsp::fx::OnePole, 2> dampLp {};
        std::array<j37dsp::fx::OnePole, 2> dcHp {};
        std::array<float, 2> feedbackState {};
    };

    // =========================================================================
    //  SpaceChainNode: self-contained Dattorro plate reverb with optional duck.
    // =========================================================================
    class SpaceChainNode final : public ChainNode
    {
    public:
        void setSize (float value01) noexcept { settings.size = std::clamp (value01, 0.0f, 1.0f); }
        void setDamping (float value01) noexcept { settings.damping = std::clamp (value01, 0.0f, 1.0f); }
        void setPreDelayMs (float ms) noexcept { settings.preDelayMs = std::clamp (ms, 0.0f, DattorroRoom::maxPreDelayMs); }
        void setWidth (float value01) noexcept { settings.width = std::clamp (value01, 0.0f, 1.0f); }
        void setLowCutHz (float hz) noexcept { settings.lowCutHz = std::clamp (hz, 20.0f, 600.0f); }
        void setMix (float value01) noexcept { settings.mix = std::clamp (value01, 0.0f, 1.0f); }
        void setDuckAmount (float value01) noexcept { settings.duckAmount01 = std::clamp (value01, 0.0f, 1.0f); }

        void prepare (double sampleRateIn, int, int) override
        {
            room.prepare (sampleRateIn > 1.0 ? sampleRateIn : 48000.0);
        }

        void reset() noexcept override
        {
            room.reset();
        }

        void process (ProcessContext& ctx) noexcept override
        {
            if (bypass.load (std::memory_order_relaxed))
                return;

            const float intensity = (ctx.mod != nullptr) ? std::clamp (ctx.mod->creativeIntensity, 0.0f, 1.0f) : 1.0f;
            auto activeSettings = settings;
            activeSettings.mix *= intensity;
            if (activeSettings.mix <= 1.0e-5f)
                return;

            const int numSamples = ctx.audio.getNumSamples();
            const int numCh = std::min (2, ctx.audio.getNumChannels());
            if (numSamples <= 0 || numCh <= 0)
                return;

            for (int i = 0; i < numSamples; ++i)
            {
                float frame[2] {
                    ctx.audio.getSample (0, i),
                    numCh > 1 ? ctx.audio.getSample (1, i) : ctx.audio.getSample (0, i)
                };
                room.processFrame (frame, numCh, activeSettings);
                ctx.audio.setSample (0, i, frame[0]);
                if (numCh > 1)
                    ctx.audio.setSample (1, i, frame[1]);
            }
        }

    private:
        DattorroRoom room;
        DattorroRoom::Settings settings {};
    };

    // =========================================================================
    //  VinylChainNode: self-contained turntable surface noise, faults, and RIAA
    //  warmth with deterministic PRNG seed control.
    // =========================================================================
    class VinylChainNode final : public ChainNode
    {
    public:
        void setSeed (std::uint32_t newSeed) noexcept
        {
            seed = newSeed != 0u ? newSeed : 0x51a7b3d1u;
            rngState = seed;
        }

        void setCrackle (float v) noexcept { crackle01 = std::clamp (v, 0.0f, 1.0f); }
        void setRumble (float v) noexcept { rumble01 = std::clamp (v, 0.0f, 1.0f); }
        void setWarmth (float v) noexcept { warmth01 = std::clamp (v, 0.0f, 1.0f); }
        void setDust (float v) noexcept { dust01 = std::clamp (v, 0.0f, 1.0f); }
        void setScratch (float v) noexcept { scratch01 = std::clamp (v, 0.0f, 1.0f); }
        void setWarp (float v) noexcept { warp01 = std::clamp (v, 0.0f, 1.0f); }
        void setElectrical (float v) noexcept { electrical01 = std::clamp (v, 0.0f, 1.0f); }
        void setClick (float v) noexcept { click01 = std::clamp (v, 0.0f, 1.0f); }
        void setMix (float v) noexcept { mix01 = std::clamp (v, 0.0f, 1.0f); }

        void prepare (double sampleRateIn, int, int) override
        {
            sampleRate = sampleRateIn > 1.0 ? sampleRateIn : 48000.0;
            const float sr = static_cast<float> (sampleRate);
            vinyl.rateScale = 48000.0f / sr;
            rumbleCoeff = 1.0f - std::exp (-6.28318530718f * 45.0f / sr);
            warmthCoeff = 1.0f - std::exp (-6.28318530718f * 650.0f / sr);
            vinyl.dustCoefficient = 1.0f - std::exp (-6.28318530718f * 2800.0f / sr);
            vinyl.cartridgeCoefficient = 1.0f - std::exp (-6.28318530718f * 1200.0f / sr);
            vinyl.humIncrement = 50.0f / sr;
            vinyl.humIncrement2 = 100.0f / sr;
            vinyl.scratchIncrement = (33.333f / 60.0f) / sr;
            vinyl.warpIncrement = (33.333f / 60.0f) / sr;
            vinyl.clickIncrement = (33.333f / 60.0f) / sr;
            reset();
        }

        void reset() noexcept override
        {
            vinyl.reset();
            rngState = seed;
        }

        void process (ProcessContext& ctx) noexcept override
        {
            if (bypass.load (std::memory_order_relaxed))
                return;

            const float intensity = (ctx.mod != nullptr) ? std::clamp (ctx.mod->creativeIntensity, 0.0f, 1.0f) : 1.0f;
            const float effMix = mix01 * intensity;
            const bool idle = (effMix <= 1.0e-5f)
                           || (crackle01 <= 1.0e-5f && rumble01 <= 1.0e-5f && warmth01 <= 1.0e-5f
                               && dust01 <= 1.0e-5f && scratch01 <= 1.0e-5f && warp01 <= 1.0e-5f
                               && electrical01 <= 1.0e-5f && click01 <= 1.0e-5f);
            if (idle)
                return;

            vinyl.dustAmount = dust01;
            vinyl.scratchAmount = scratch01;
            vinyl.warpAmount = warp01;
            vinyl.electricalAmount = electrical01;
            vinyl.clickAmount = click01;

            const int numSamples = ctx.audio.getNumSamples();
            const int numCh = std::min (2, ctx.audio.getNumChannels());
            if (numSamples <= 0 || numCh <= 0)
                return;

            for (int i = 0; i < numSamples; ++i)
            {
                for (int c = 0; c < numCh; ++c)
                {
                    float* data = ctx.audio.getWritePointer (c);
                    const float in = std::isfinite (data[i]) ? data[i] : 0.0f;
                    const float wet = vinyl.process (in, c, crackle01, rumble01, warmth01,
                                                     rumbleCoeff, warmthCoeff, rngState, 0.0f);
                    data[i] = in + ((std::isfinite (wet) ? wet : in) - in) * effMix;
                }
            }
        }

    private:
        double sampleRate = 48000.0;
        std::uint32_t seed = 0x51a7b3d1u;
        std::uint32_t rngState = 0x51a7b3d1u;
        float rumbleCoeff = 0.0059f;
        float warmthCoeff = 0.081f;
        float crackle01 = 0.0f;
        float rumble01 = 0.0f;
        float warmth01 = 0.0f;
        float dust01 = 0.0f;
        float scratch01 = 0.0f;
        float warp01 = 0.0f;
        float electrical01 = 0.0f;
        float click01 = 0.0f;
        float mix01 = 1.0f;
        VinylStage vinyl;
    };
} // namespace mibox
