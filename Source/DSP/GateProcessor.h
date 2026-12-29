// =============================================================================
//  GateProcessor — standalone studio Noise Gate / Expander / Ducker module.
//
//  Real-time safe: pre-allocated circular lookahead delay rings (0..10 ms) in
//  prepare(), zero heap allocations, zero locks, zero per-sample exp/pow/log10
//  calls (block-rate coefficients via computeBlockCoeffs(), per-block dB meters
//  via finishBlockMeters()).
//
//  Modes:
//    0 = Gate     : classic hysteresis gate with hold & range floor
//    1 = Expander : smooth downward expansion below threshold (~3.5:1)
//    2 = Duck     : inverted gate (attenuates signal above threshold)
// =============================================================================
#pragma once

#include "J37Math.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

namespace j37dsp
{

class GateProcessor
{
public:
    enum class Mode : int
    {
        gate = 0,
        expander = 1,
        duck = 2
    };

    enum class GateState : int
    {
        closed = 0,
        hold = 1,
        open = 2
    };

    struct Settings
    {
        float thresholdDb = -80.0f;   // -80 .. 0 dB (-80 = fully open / bypassed)
        float rangeDb = -60.0f;       // -90 .. 0 dB (<= -89.5 -> hard mute)
        float hysteresisDb = 4.0f;    // 0 .. 24 dB
        float attackMs = 0.5f;        // 0.05 .. 100 ms
        float holdMs = 20.0f;         // 0 .. 500 ms
        float releaseMs = 80.0f;      // 5 .. 2000 ms
        float scHpfHz = 20.0f;        // 20 .. 2000 Hz (<= 20.5 = off)
        float scLpfHz = 20000.0f;     // 500 .. 20000 Hz (>= 19950 = off)
        float lookaheadMs = 0.0f;     // 0 .. 10 ms (0 = zero latency)
        float stereoLink01 = 1.0f;    // 0 = dual-mono L/R, 1 = stereo-linked
        Mode mode = Mode::gate;
        bool flipListen = false;      // true = audition removed signal (dry - wet)
    };

    struct BlockCoeffs
    {
        float openAlpha = 0.04f;
        float closeAlpha = 0.0005f;
        float detAttackAlpha = 0.1f;
        float detReleaseAlpha = 0.001f;
        float threshLin = 0.0001f;
        float closeThreshLin = 0.00006f;
        float floorGain = 0.001f;
        float scHpfG = 0.0f;
        float scLpfG = 1.0f;
        bool scHpfOn = false;
        bool scLpfOn = false;
        int holdSamples = 0;
        int lookaheadSamples = 0;
    };

    static constexpr float maxLookaheadMs = 10.0f;

    static int lookaheadSamplesFor (double sr, float lookaheadMs) noexcept
    {
        const double rate = std::max (8000.0, sr);
        const float ms = std::clamp (lookaheadMs, 0.0f, maxLookaheadMs);
        if (ms <= 0.01f)
            return 0;
        return std::max (0, static_cast<int> (std::lround (static_cast<double> (ms) * 0.001 * rate)));
    }

    GateProcessor()
    {
        prepare (48000.0);
    }

    void prepare (double sr)
    {
        sampleRate = std::max (8000.0, sr);
        const std::size_t maxLag = static_cast<std::size_t> (
            std::ceil (static_cast<double> (maxLookaheadMs) * 0.001 * sampleRate)) + 16u;
        delayL.assign (std::max<std::size_t> (maxLag, 32u), 0.0f);
        delayR.assign (std::max<std::size_t> (maxLag, 32u), 0.0f);
        // Page-touch both rings outside the audio callback.
        for (std::size_t i = 0; i < delayL.size(); i += 64u)
        {
            delayL[i] = 0.0f;
            delayR[i] = 0.0f;
        }
        reset();
    }

    void reset() noexcept
    {
        std::fill (delayL.begin(), delayL.end(), 0.0f);
        std::fill (delayR.begin(), delayR.end(), 0.0f);
        writeIdx = 0;
        env = 0.0f;
        gain = 1.0f;
        holdRemaining = 0;
        gateOpen = true;
        envCh = { 0.0f, 0.0f };
        gainCh = { 1.0f, 1.0f };
        holdRemainingCh = { 0, 0 };
        gateOpenCh = { true, true };
        scHpfState = { 0.0f, 0.0f };
        scLpfState = { 0.0f, 0.0f };
        blockPeakEnv = 0.0f;
        blockMinGain = 1.0f;
        lastGrDb = 0.0f;
        lastInputDb = -120.0f;
        lastState = GateState::open;
    }

    static BlockCoeffs computeBlockCoeffs (double sr, const Settings& s) noexcept
    {
        constexpr double pi = 3.14159265358979323846;
        const double rate = std::max (8000.0, sr);
        const float rateF = static_cast<float> (rate);

        const float attMs = std::clamp (s.attackMs, 0.05f, 100.0f);
        const float relMs = std::clamp (s.releaseMs, 5.0f, 2000.0f);
        const float holdMs = std::clamp (s.holdMs, 0.0f, 500.0f);
        const float threshDb = std::clamp (s.thresholdDb, -80.0f, 0.0f);
        const float hystDb = std::clamp (s.hysteresisDb, 0.0f, 24.0f);
        const float rangeDb = std::clamp (s.rangeDb, -90.0f, 0.0f);

        BlockCoeffs c;
        c.openAlpha = onePoleAlpha (rateF, attMs * 0.001f);
        c.closeAlpha = onePoleAlpha (rateF, relMs * 0.001f);
        c.detAttackAlpha = onePoleAlpha (rateF, 0.0002f);
        c.detReleaseAlpha = onePoleAlpha (rateF, 0.025f);
        c.threshLin = j37math::fastDbToGain (threshDb);
        c.closeThreshLin = j37math::fastDbToGain (std::clamp (threshDb - hystDb, -104.0f, 0.0f));
        c.floorGain = (rangeDb <= -89.5f) ? 0.0f : j37math::fastDbToGain (rangeDb);
        c.holdSamples = std::max (0, static_cast<int> (std::lround (static_cast<double> (holdMs) * 0.001 * rate)));
        c.lookaheadSamples = lookaheadSamplesFor (rate, s.lookaheadMs);

        if (s.scHpfHz > 20.5f)
        {
            const double fc = std::min (static_cast<double> (std::clamp (s.scHpfHz, 20.0f, 2000.0f)),
                                        rate * 0.40);
            c.scHpfG = static_cast<float> (std::tan (pi * fc / rate));
            c.scHpfOn = true;
        }
        if (s.scLpfHz < 19950.0f)
        {
            const double fc = std::min (static_cast<double> (std::clamp (s.scLpfHz, 500.0f, 20000.0f)),
                                        rate * 0.42);
            c.scLpfG = static_cast<float> (std::tan (pi * fc / rate));
            c.scLpfOn = true;
        }
        return c;
    }

    void processFrame (float& left, float& right, int numChannels,
                       const Settings& s, float slotMix, const BlockCoeffs& c) noexcept
    {
        const float mix = std::clamp (slotMix, 0.0f, 1.0f);
        const bool stereo = (numChannels >= 2);
        const float inL = std::isfinite (left) ? left : 0.0f;
        const float inR = stereo ? (std::isfinite (right) ? right : 0.0f) : inL;

        // Bit-exact zero-latency passthrough when bypassed or neutral with no lookahead.
        if (mix <= 1.0e-5f
            || (s.thresholdDb <= -79.9f && ! s.flipListen && c.lookaheadSamples == 0)
            || (s.rangeDb >= -0.05f && ! s.flipListen && c.lookaheadSamples == 0))
        {
            gain = 1.0f;
            gateOpen = true;
            holdRemaining = 0;
            return;
        }

        const std::size_t cap = delayL.size();
        if (cap < 4u)
            return;

        // Circular lookahead delay on the audio path (lag == 0 reads current frame).
        float dryL = inL;
        float dryR = inR;
        if (c.lookaheadSamples > 0)
        {
            delayL[writeIdx] = inL;
            delayR[writeIdx] = inR;
            const std::size_t lag = static_cast<std::size_t> (
                std::clamp (c.lookaheadSamples, 0, static_cast<int> (cap) - 2));
            const std::size_t readIdx = (writeIdx + cap - lag) % cap;
            dryL = delayL[readIdx];
            dryR = delayR[readIdx];
            writeIdx = (writeIdx + 1u) % cap;
        }

        // Stereo-linked detector key path with optional 1-pole TPT HPF / LPF.
        float keyL = inL;
        float keyR = inR;
        if (c.scHpfOn)
        {
            keyL = processOnePoleHpf (keyL, c.scHpfG, scHpfState[0]);
            keyR = stereo ? processOnePoleHpf (keyR, c.scHpfG, scHpfState[1]) : keyL;
        }
        if (c.scLpfOn)
        {
            keyL = processOnePoleLpf (keyL, c.scLpfG, scLpfState[0]);
            keyR = stereo ? processOnePoleLpf (keyR, c.scLpfG, scLpfState[1]) : keyL;
        }

        const float peak = std::max (std::abs (keyL), std::abs (keyR));
        const float detAlpha = (peak > env) ? c.detAttackAlpha : c.detReleaseAlpha;
        env += (peak - env) * detAlpha;
        if (! std::isfinite (env) || env < 1.0e-12f)
            env = 0.0f;

        if (env > blockPeakEnv)
            blockPeakEnv = env;

        float targetGain = 1.0f;
        switch (s.mode)
        {
            case Mode::gate:
            {
                if (env > c.threshLin)
                {
                    gateOpen = true;
                    holdRemaining = c.holdSamples;
                    lastState = GateState::open;
                }
                else if (gateOpen)
                {
                    if (holdRemaining > 0)
                    {
                        --holdRemaining;
                        lastState = GateState::hold;
                    }
                    else if (env <= c.closeThreshLin)
                    {
                        gateOpen = false;
                        lastState = GateState::closed;
                    }
                    else
                    {
                        lastState = GateState::open;
                    }
                }
                else
                {
                    lastState = GateState::closed;
                }
                targetGain = gateOpen ? 1.0f : c.floorGain;
                break;
            }
            case Mode::expander:
            {
                if (env > c.threshLin)
                {
                    gateOpen = true;
                    holdRemaining = c.holdSamples;
                    targetGain = 1.0f;
                    lastState = GateState::open;
                }
                else if (gateOpen && holdRemaining > 0)
                {
                    --holdRemaining;
                    targetGain = 1.0f;
                    lastState = GateState::hold;
                }
                else
                {
                    gateOpen = false;
                    const float envDb = j37math::fastGainToDb (std::max (env, 1.0e-6f), -120.0f);
                    const float threshDb = std::clamp (s.thresholdDb, -80.0f, 0.0f);
                    const float underDb = std::max (0.0f, threshDb - envDb);
                    // Smooth downward expansion (~3.5:1 -> 2.5 dB attenuation per dB below threshold).
                    const float cutDb = underDb * 2.5f;
                    targetGain = std::max (c.floorGain, j37math::fastDbToGain (-cutDb));
                    lastState = (targetGain < 0.98f) ? GateState::closed : GateState::open;
                }
                break;
            }
            case Mode::duck:
            {
                if (env > c.threshLin)
                {
                    gateOpen = false; // Ducked (attenuated) while key signal exceeds threshold.
                    holdRemaining = c.holdSamples;
                    lastState = GateState::closed;
                }
                else if (! gateOpen)
                {
                    if (holdRemaining > 0)
                    {
                        --holdRemaining;
                        lastState = GateState::hold;
                    }
                    else if (env <= c.closeThreshLin)
                    {
                        gateOpen = true;
                        lastState = GateState::open;
                    }
                    else
                    {
                        lastState = GateState::closed;
                    }
                }
                else
                {
                    lastState = GateState::open;
                }
                targetGain = gateOpen ? 1.0f : c.floorGain;
                break;
            }
        }

        const float smoothAlpha = (targetGain > gain) ? c.openAlpha : c.closeAlpha;
        gain += (targetGain - gain) * smoothAlpha;
        if (! std::isfinite (gain) || std::abs (gain) < 1.0e-12f)
            gain = 0.0f;
        gain = std::clamp (gain, 0.0f, 1.0f);

        if (gain < blockMinGain)
            blockMinGain = gain;

        float gL = gain;
        float gR = gain;
        if (stereo && s.stereoLink01 < 0.999f)
        {
            const float link = std::clamp (s.stereoLink01, 0.0f, 1.0f);
            const float keyCh[2] { std::abs (keyL), std::abs (keyR) };
            for (std::size_t ch = 0; ch < 2; ++ch)
            {
                const float pk = keyCh[ch];
                const float dAlpha = (pk > envCh[ch]) ? c.detAttackAlpha : c.detReleaseAlpha;
                envCh[ch] += (pk - envCh[ch]) * dAlpha;
                if (! std::isfinite (envCh[ch]) || envCh[ch] < 1.0e-12f)
                    envCh[ch] = 0.0f;

                float tgtCh = 1.0f;
                switch (s.mode)
                {
                    case Mode::gate:
                        if (envCh[ch] > c.threshLin) { gateOpenCh[ch] = true; holdRemainingCh[ch] = c.holdSamples; }
                        else if (gateOpenCh[ch])
                        {
                            if (holdRemainingCh[ch] > 0) --holdRemainingCh[ch];
                            else if (envCh[ch] <= c.closeThreshLin) gateOpenCh[ch] = false;
                        }
                        tgtCh = gateOpenCh[ch] ? 1.0f : c.floorGain;
                        break;
                    case Mode::expander:
                        if (envCh[ch] > c.threshLin) { gateOpenCh[ch] = true; holdRemainingCh[ch] = c.holdSamples; tgtCh = 1.0f; }
                        else if (gateOpenCh[ch] && holdRemainingCh[ch] > 0) { --holdRemainingCh[ch]; tgtCh = 1.0f; }
                        else
                        {
                            gateOpenCh[ch] = false;
                            const float envDb = j37math::fastGainToDb (std::max (envCh[ch], 1.0e-6f), -120.0f);
                            const float threshDb = std::clamp (s.thresholdDb, -80.0f, 0.0f);
                            const float underDb = std::max (0.0f, threshDb - envDb);
                            tgtCh = std::max (c.floorGain, j37math::fastDbToGain (-underDb * 2.5f));
                        }
                        break;
                    case Mode::duck:
                        if (envCh[ch] > c.threshLin) { gateOpenCh[ch] = false; holdRemainingCh[ch] = c.holdSamples; }
                        else if (! gateOpenCh[ch])
                        {
                            if (holdRemainingCh[ch] > 0) --holdRemainingCh[ch];
                            else if (envCh[ch] <= c.closeThreshLin) gateOpenCh[ch] = true;
                        }
                        tgtCh = gateOpenCh[ch] ? 1.0f : c.floorGain;
                        break;
                }
                const float smAlpha = (tgtCh > gainCh[ch]) ? c.openAlpha : c.closeAlpha;
                gainCh[ch] += (tgtCh - gainCh[ch]) * smAlpha;
                if (! std::isfinite (gainCh[ch]) || std::abs (gainCh[ch]) < 1.0e-12f)
                    gainCh[ch] = 0.0f;
                gainCh[ch] = std::clamp (gainCh[ch], 0.0f, 1.0f);
            }
            gL = gainCh[0] + link * (gain - gainCh[0]);
            gR = gainCh[1] + link * (gain - gainCh[1]);
        }

        const float wetL = dryL * gL;
        const float wetR = dryR * gR;
        if (s.flipListen)
        {
            left = (dryL - wetL) * mix;
            if (stereo)
                right = (dryR - wetR) * mix;
        }
        else
        {
            left = dryL + (wetL - dryL) * mix;
            if (stereo)
                right = dryR + (wetR - dryR) * mix;
        }
    }

    void finishBlockMeters() noexcept
    {
        lastInputDb = j37math::fastGainToDb (std::max (blockPeakEnv, 1.0e-6f), -120.0f);
        lastGrDb = j37math::fastGainToDb (std::max (blockMinGain, 1.0e-6f), -90.0f);
        blockPeakEnv = 0.0f;
        blockMinGain = 1.0f;
    }

    float getLastGainReductionDb() const noexcept { return lastGrDb; }
    float getLastInputPeakDb() const noexcept { return lastInputDb; }
    GateState getLastGateState() const noexcept { return lastState; }

private:
    static float onePoleAlpha (float sr, float timeSec) noexcept
    {
        const float t = std::max (0.00002f, timeSec);
        return 1.0f - std::exp (-1.0f / (t * sr));
    }

    static float processOnePoleLpf (float x, float g, float& s) noexcept
    {
        const float v = (x - s) * g / (1.0f + g);
        const float y = v + s;
        s = y + v;
        if (! std::isfinite (s) || std::abs (s) < 1.0e-20f)
            s = 0.0f;
        return y;
    }

    static float processOnePoleHpf (float x, float g, float& s) noexcept
    {
        return x - processOnePoleLpf (x, g, s);
    }

    double sampleRate = 48000.0;
    std::vector<float> delayL;
    std::vector<float> delayR;
    std::size_t writeIdx = 0;

    float env = 0.0f;
    float gain = 1.0f;
    int holdRemaining = 0;
    bool gateOpen = true;
    std::array<float, 2> envCh { 0.0f, 0.0f };
    std::array<float, 2> gainCh { 1.0f, 1.0f };
    std::array<int, 2> holdRemainingCh { 0, 0 };
    std::array<bool, 2> gateOpenCh { true, true };
    std::array<float, 2> scHpfState { 0.0f, 0.0f };
    std::array<float, 2> scLpfState { 0.0f, 0.0f };

    float blockPeakEnv = 0.0f;
    float blockMinGain = 1.0f;
    float lastGrDb = 0.0f;
    float lastInputDb = -120.0f;
    GateState lastState = GateState::open;
};

} // namespace j37dsp
