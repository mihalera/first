// =============================================================================
//  LIMITER — lookahead brickwall peak / True-Peak mastering limiter.
//
//  Real-time safe: fixed-capacity circular delay & monotonic sliding-window
//  maximum deque (O(1) amortized per frame), zero heap allocations, zero locks,
//  zero per-sample exp/pow calls (block-rate coefficients computed via
//  computeBlockCoeffs()).
//
//  Modes:
//    0 = Transparent : clean lookahead gain reduction + dual program release
//    1 = Punch       : faster dual release + gentle pre-knee above 96% ceiling
//    2 = True Peak   : 4x Catmull-Rom ISP detector + -0.1 dB safety margin
// =============================================================================
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace j37dsp
{

class LimiterProcessor
{
public:
    enum class Mode : int
    {
        transparent = 0,
        punch = 1,
        truePeak = 2
    };

    struct Settings
    {
        float inputGainDb = 0.0f;
        float ceilingDb = -0.3f;
        float releaseMs = 80.0f;
        float lookaheadMs = 1.5f;
        Mode mode = Mode::transparent;
    };

    struct BlockCoeffs
    {
        float targetInputGainLin = 1.0f;
        float targetCeilingLin = 0.9660509f;
        float attackAlpha = 0.05f;
        float fastReleaseAlpha = 0.001f;
        float slowReleaseAlpha = 0.0002f;
        float progAlpha = 0.0002f;
        float paramSmoothAlpha = 0.005f;
        int lookaheadSamples = 0;
    };

    // Covers 5.0 ms lookahead up to 384 kHz with margin.
    static constexpr std::size_t maxLookaheadSamples = 2048;

    void prepare (double sr) noexcept
    {
        sampleRate = std::max (8000.0, sr);
        reset();
    }

    void reset() noexcept
    {
        delayL.fill (0.0f);
        delayR.fill (0.0f);
        histL.fill (0.0f);
        histR.fill (0.0f);
        dequePeak.fill (0.0f);
        dequeSample.fill (0);
        writeIdx = 0;
        dequeHead = 0;
        dequeTail = 0;
        sampleCounter = 0;
        envGain = 1.0f;
        progEnv = 0.0f;
        curInputGainLin = 1.0f;
        curCeilingLin = 0.9660509f;
        primed = false;
        lastGrDb = 0.0f;
        lastOutPeakDb = -70.0f;
    }

    static BlockCoeffs computeBlockCoeffs (double sr, const Settings& s) noexcept
    {
        const double rate = std::max (8000.0, sr);
        const float rateF = static_cast<float> (rate);

        const float inDb = clampVal (s.inputGainDb, 0.0f, 24.0f);
        const float ceilDb = clampVal (s.ceilingDb, -12.0f, 0.0f);
        const float lookMs = clampVal (s.lookaheadMs, 0.0f, 5.0f);
        const float relMs = clampVal (s.releaseMs, 10.0f, 500.0f);

        BlockCoeffs c;
        c.targetInputGainLin = std::pow (10.0f, inDb * 0.05f);
        c.targetCeilingLin = std::pow (10.0f, ceilDb * 0.05f);

        const double lookSec = static_cast<double> (lookMs) * 0.001;
        const int maxLag = static_cast<int> (maxLookaheadSamples) - 2;
        c.lookaheadSamples = clampInt (static_cast<int> (std::lround (lookSec * rate)), 0, maxLag);

        const float attackSec = std::max (0.00015f, static_cast<float> (lookSec) * 0.65f);
        const float relMul = (s.mode == Mode::punch) ? 0.55f : 1.0f;
        const float fastRelSec = std::max (0.004f, relMs * 0.00035f * relMul);
        const float slowRelSec = std::max (0.012f, relMs * 0.0015f * relMul);

        c.attackAlpha = onePoleAlpha (rateF, attackSec);
        c.fastReleaseAlpha = onePoleAlpha (rateF, fastRelSec);
        c.slowReleaseAlpha = onePoleAlpha (rateF, slowRelSec);
        c.progAlpha = onePoleAlpha (rateF, 0.150f);
        c.paramSmoothAlpha = onePoleAlpha (rateF, 0.010f);
        return c;
    }

    void processFrame (float& left, float& right, int numChannels,
                       const Settings& s, float mix01, const BlockCoeffs& c) noexcept
    {
        float dryL = std::isfinite (left) ? left : 0.0f;
        float dryR = (numChannels >= 2) ? (std::isfinite (right) ? right : 0.0f) : dryL;

        const float clampedMix = clampVal (mix01, 0.0f, 1.0f);
        if (clampedMix <= 1.0e-5f)
            return;

        if (! primed)
        {
            curInputGainLin = c.targetInputGainLin;
            curCeilingLin = c.targetCeilingLin;
            primed = true;
        }
        else
        {
            curInputGainLin += c.paramSmoothAlpha * (c.targetInputGainLin - curInputGainLin);
            curCeilingLin += c.paramSmoothAlpha * (c.targetCeilingLin - curCeilingLin);
        }

        // Push un-driven dry frame so parallel mix is 100% phase-aligned.
        delayL[writeIdx] = dryL;
        delayR[writeIdx] = dryR;
        const std::size_t lag = static_cast<std::size_t> (
            clampInt (c.lookaheadSamples, 0, static_cast<int> (maxLookaheadSamples) - 2));
        const std::size_t readIdx = (writeIdx + maxLookaheadSamples - lag) % maxLookaheadSamples;
        const float delDryL = delayL[readIdx];
        const float delDryR = delayR[readIdx];
        writeIdx = (writeIdx + 1) % maxLookaheadSamples;

        // Detector on incoming driven frame.
        const float inDrvL = dryL * curInputGainLin;
        const float inDrvR = dryR * curInputGainLin;
        float detPeak = std::max (std::abs (inDrvL), std::abs (inDrvR));

        // Keep 4-sample ISP histories warm across mode switches.
        histL[0] = histL[1];
        histL[1] = histL[2];
        histL[2] = histL[3];
        histL[3] = inDrvL;
        histR[0] = histR[1];
        histR[1] = histR[2];
        histR[2] = histR[3];
        histR[3] = inDrvR;

        if (s.mode == Mode::truePeak)
        {
            detPeak = std::max (detPeak, interSamplePeak (histL));
            if (numChannels >= 2)
                detPeak = std::max (detPeak, interSamplePeak (histR));
        }

        // Fixed-capacity monotonic sliding-window max deque.
        while (dequeHead != dequeTail)
        {
            const std::size_t back = (dequeTail + maxLookaheadSamples - 1) % maxLookaheadSamples;
            if (dequePeak[back] <= detPeak)
                dequeTail = back;
            else
                break;
        }
        dequePeak[dequeTail] = detPeak;
        dequeSample[dequeTail] = sampleCounter;
        dequeTail = (dequeTail + 1) % maxLookaheadSamples;
        if (dequeTail == dequeHead)
            dequeHead = (dequeHead + 1) % maxLookaheadSamples;

        while (dequeHead != dequeTail
               && dequeSample[dequeHead] + static_cast<std::uint64_t> (lag) < sampleCounter)
        {
            dequeHead = (dequeHead + 1) % maxLookaheadSamples;
        }
        const float windowPeak = dequePeak[dequeHead];
        ++sampleCounter;

        // True Peak applies a -0.1 dB safety margin for ISP containment.
        const float effCeiling = (s.mode == Mode::truePeak)
                                     ? (curCeilingLin * 0.9885531f)
                                     : curCeilingLin;
        const float safeCeiling = std::max (1.0e-5f, effCeiling);

        const float reqGain = (windowPeak > safeCeiling && windowPeak > 1.0e-9f)
                                  ? (safeCeiling / windowPeak)
                                  : 1.0f;

        // Program-dependent dual release: sustained limiting relaxes more slowly.
        progEnv += c.progAlpha * ((1.0f - reqGain) - progEnv);
        if (! std::isfinite (progEnv))
            progEnv = 0.0f;
        const float relAlpha = c.fastReleaseAlpha
                               + clampVal (progEnv, 0.0f, 1.0f) * (c.slowReleaseAlpha - c.fastReleaseAlpha);

        envGain += (reqGain - envGain) * (reqGain < envGain ? c.attackAlpha : relAlpha);
        if (! std::isfinite (envGain))
            envGain = 1.0f;
        if (envGain > 0.999999f && reqGain >= 1.0f)
            envGain = 1.0f;

        float wetL = delDryL * curInputGainLin;
        float wetR = delDryR * curInputGainLin;

        // Subtle soft pre-knee above 96% ceiling in Punch mode (remains bounded).
        if (s.mode == Mode::punch)
        {
            wetL = punchPreKnee (wetL, safeCeiling);
            wetR = punchPreKnee (wetR, safeCeiling);
        }

        // Guaranteed brickwall catch on delayed frame.
        const float delPeak = std::max (std::abs (wetL), std::abs (wetR));
        if (delPeak * envGain > safeCeiling && delPeak > 1.0e-9f)
            envGain = std::min (envGain, safeCeiling / delPeak);

        wetL = clampVal (wetL * envGain, -safeCeiling, safeCeiling);
        wetR = clampVal (wetR * envGain, -safeCeiling, safeCeiling);

        left = delDryL + (wetL - delDryL) * clampedMix;
        if (numChannels >= 2)
            right = delDryR + (wetR - delDryR) * clampedMix;

        const float clampedGain = clampVal (envGain, 1.0e-6f, 1.0f);
        lastGrDb = (clampedGain < 0.9999f) ? (-20.0f * std::log10 (clampedGain)) : 0.0f;
        const float outPeak = std::max (std::abs (wetL), std::abs (wetR));
        lastOutPeakDb = std::max (-70.0f, 20.0f * std::log10 (std::max (1.0e-6f, outPeak)));
    }

    float getLastGainReductionDb() const noexcept { return lastGrDb; }
    float getLastOutputPeakDb() const noexcept { return lastOutPeakDb; }

private:
    static float clampVal (float v, float lo, float hi) noexcept
    {
        return std::max (lo, std::min (hi, v));
    }

    static int clampInt (int v, int lo, int hi) noexcept
    {
        return std::max (lo, std::min (hi, v));
    }

    static float onePoleAlpha (float sr, float seconds) noexcept
    {
        const float s = std::max (1.0e-5f, seconds);
        return clampVal (1.0f - std::exp (-1.0f / (sr * s)), 0.0f, 1.0f);
    }

    static float catmullRom (float y0, float y1, float y2, float y3, float t) noexcept
    {
        const float a = -0.5f * y0 + 1.5f * y1 - 1.5f * y2 + 0.5f * y3;
        const float b = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float c = -0.5f * y0 + 0.5f * y2;
        return ((a * t + b) * t + c) * t + y1;
    }

    static float interSamplePeak (const std::array<float, 4>& h) noexcept
    {
        const float p1 = std::abs (catmullRom (h[0], h[1], h[2], h[3], 0.25f));
        const float p2 = std::abs (catmullRom (h[0], h[1], h[2], h[3], 0.50f));
        const float p3 = std::abs (catmullRom (h[0], h[1], h[2], h[3], 0.75f));
        return std::max (p1, std::max (p2, p3));
    }

    static float punchPreKnee (float x, float ceiling) noexcept
    {
        const float a = std::abs (x);
        const float knee = 0.96f * ceiling;
        if (a <= knee)
            return x;
        const float span = std::max (1.0e-5f, ceiling - knee);
        const float d = (a - knee) / span;
        const float shaped = knee + span * std::tanh (d);
        return (x < 0.0f ? -1.0f : 1.0f) * std::min (ceiling, shaped);
    }

    double sampleRate = 48000.0;
    std::array<float, maxLookaheadSamples> delayL {};
    std::array<float, maxLookaheadSamples> delayR {};
    std::array<float, 4> histL {};
    std::array<float, 4> histR {};
    std::array<float, maxLookaheadSamples> dequePeak {};
    std::array<std::uint64_t, maxLookaheadSamples> dequeSample {};

    std::size_t writeIdx = 0;
    std::size_t dequeHead = 0;
    std::size_t dequeTail = 0;
    std::uint64_t sampleCounter = 0;

    float envGain = 1.0f;
    float progEnv = 0.0f;
    float curInputGainLin = 1.0f;
    float curCeilingLin = 0.9660509f;
    bool primed = false;
    float lastGrDb = 0.0f;
    float lastOutPeakDb = -70.0f;
};

} // namespace j37dsp
