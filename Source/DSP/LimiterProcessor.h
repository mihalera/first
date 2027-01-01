// =============================================================================
//  LIMITER — lookahead brickwall peak / ITU-R BS.1770-4 True-Peak limiter.
//
//  Real-time safe: dynamically sized circular delay & monotonic sliding-window
//  maximum deques (O(1) amortized per frame) pre-allocated and page-touched in
//  prepare(), zero heap allocations, zero locks, zero per-sample exp/pow/log10
//  calls (block-rate coefficients via computeBlockCoeffs(), per-block dB meters
//  via finishBlockMeters()).
//
//  Modes:
//    0 = Transparent : clean lookahead gain reduction + dual program release
//    1 = Punch       : faster dual release + gentle fastTanh pre-knee (96%)
//    2 = True Peak   : 4x/8x BS.1770-4 FIR ISP detector + -0.1 dB safety margin
//    3 = Modern      : tight attack, snappy release + pre-knee (94%)
//    4 = Dynamic     : gentle attack, wide program release preserving dynamics
//    5 = Safe        : 4x/8x BS.1770-4 FIR ISP detector + -0.3 dB margin
// =============================================================================
#pragma once

#include "J37Math.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace j37dsp
{

class Bs1770TruePeakDetector
{
public:
    static constexpr std::size_t tapsPerPhase = 12;

    Bs1770TruePeakDetector() noexcept
    {
        initExtra8xCoeffs();
        reset();
    }

    void reset() noexcept
    {
        hist.fill (0.0f);
    }

    float pushAndMeasure (float sample, bool mode8x = false) noexcept
    {
        for (std::size_t i = tapsPerPhase - 1; i > 0; --i)
            hist[i] = hist[i - 1];
        hist[0] = std::isfinite (sample) ? sample : 0.0f;

        float peak = std::abs (hist[5]);
        peak = std::max (peak, std::abs (hist[6]));

        const auto& phases4 = bs1770Phases4x();
        for (std::size_t p = 0; p < 4; ++p)
        {
            float acc = 0.0f;
            const auto& coeffs = phases4[p];
            for (std::size_t k = 0; k < tapsPerPhase; ++k)
                acc += coeffs[k] * hist[k];
            peak = std::max (peak, std::abs (acc));
        }

        if (mode8x)
        {
            for (std::size_t p = 0; p < 4; ++p)
            {
                float acc = 0.0f;
                const auto& coeffs = extraPhases8x[p];
                for (std::size_t k = 0; k < tapsPerPhase; ++k)
                    acc += coeffs[k] * hist[k];
                peak = std::max (peak, std::abs (acc));
            }
        }

        return peak;
    }

    static float measureBuffer4x (const float* samples, std::size_t count) noexcept
    {
        Bs1770TruePeakDetector det;
        float peak = 0.0f;
        for (std::size_t i = 0; i < count; ++i)
            peak = std::max (peak, det.pushAndMeasure (samples[i], false));
        // Flush filter tail for exact end-of-buffer ISP measurement.
        for (std::size_t i = 0; i < tapsPerPhase; ++i)
            peak = std::max (peak, det.pushAndMeasure (0.0f, false));
        return peak;
    }

    static float measureBuffer8x (const float* samples, std::size_t count) noexcept
    {
        Bs1770TruePeakDetector det;
        float peak = 0.0f;
        for (std::size_t i = 0; i < count; ++i)
            peak = std::max (peak, det.pushAndMeasure (samples[i], true));
        for (std::size_t i = 0; i < tapsPerPhase; ++i)
            peak = std::max (peak, det.pushAndMeasure (0.0f, true));
        return peak;
    }

private:
    static const std::array<std::array<float, tapsPerPhase>, 4>& bs1770Phases4x() noexcept
    {
        // Normative ITU-R BS.1770-4 Annex 2 Table 3 48-tap (4 phases x 12 taps),
        // normalized so each phase sums to exact 1.0 (zero DC gain error).
        static const std::array<std::array<float, tapsPerPhase>, 4> table = [] () noexcept
        {
            constexpr double raw[4][tapsPerPhase] = {
                {  0.0017089843750,  0.0109863281250, -0.0196533203125,  0.0332031250000,
                  -0.0594482421875,  0.1373291015625,  0.9721679687500, -0.1022949218750,
                   0.0476074218750, -0.0266113281250,  0.0148925781250, -0.0083007812500 },
                { -0.0291748046875,  0.0292968750000, -0.0517578125000,  0.0891113281250,
                  -0.1665039062500,  0.4650878906250,  0.7797851562500, -0.2003173828125,
                   0.1015625000000, -0.0582275390625,  0.0330810546875, -0.0189208984375 },
                { -0.0189208984375,  0.0330810546875, -0.0582275390625,  0.1015625000000,
                  -0.2003173828125,  0.7797851562500,  0.4650878906250, -0.1665039062500,
                   0.0891113281250, -0.0517578125000,  0.0292968750000, -0.0291748046875 },
                { -0.0083007812500,  0.0148925781250, -0.0266113281250,  0.0476074218750,
                  -0.1022949218750,  0.9721679687500,  0.1373291015625, -0.0594482421875,
                   0.0332031250000, -0.0196533203125,  0.0109863281250,  0.0017089843750 }
            };
            std::array<std::array<float, tapsPerPhase>, 4> out {};
            for (std::size_t p = 0; p < 4; ++p)
            {
                double sum = 0.0;
                for (std::size_t k = 0; k < tapsPerPhase; ++k)
                    sum += raw[p][k];
                const double inv = (std::abs (sum) > 1.0e-15) ? (1.0 / sum) : 1.0;
                for (std::size_t k = 0; k < tapsPerPhase; ++k)
                    out[p][k] = static_cast<float> (raw[p][k] * inv);
            }
            return out;
        }();
        return table;
    }

    static double besselI0 (double x) noexcept
    {
        const double halfX = 0.5 * std::abs (x);
        const double halfXSq = halfX * halfX;
        double sum = 1.0;
        double term = 1.0;
        for (int k = 1; k <= 25; ++k)
        {
            term *= halfXSq / static_cast<double> (k * k);
            sum += term;
            if (term < 1.0e-15 * sum)
                break;
        }
        return sum;
    }

    void initExtra8xCoeffs() noexcept
    {
        constexpr double pi = 3.14159265358979323846;
        constexpr double beta = 7.5;
        constexpr double centers[4] = { 5.0, 5.25, 5.5, 5.75 };
        const double i0Beta = besselI0 (beta);
        const double halfSpan = 0.5 * static_cast<double> (tapsPerPhase);

        for (std::size_t p = 0; p < 4; ++p)
        {
            double raw[tapsPerPhase] {};
            double sum = 0.0;
            for (std::size_t k = 0; k < tapsPerPhase; ++k)
            {
                const double d = static_cast<double> (k) - centers[p];
                const double sinc = (std::abs (d) < 1.0e-12) ? 1.0 : (std::sin (pi * d) / (pi * d));
                const double r = d / halfSpan;
                const double arg = std::max (0.0, 1.0 - r * r);
                const double win = besselI0 (beta * std::sqrt (arg)) / i0Beta;
                raw[k] = sinc * win;
                sum += raw[k];
            }
            const double inv = (std::abs (sum) > 1.0e-15) ? (1.0 / sum) : 1.0;
            for (std::size_t k = 0; k < tapsPerPhase; ++k)
                extraPhases8x[p][k] = static_cast<float> (raw[k] * inv);
        }
    }

    std::array<std::array<float, tapsPerPhase>, 4> extraPhases8x {};
    std::array<float, tapsPerPhase> hist {};
};

class LimiterProcessor
{
public:
    enum class Mode : int
    {
        transparent = 0,
        punch = 1,
        truePeak = 2,
        modern = 3,
        dynamic = 4,
        safe = 5
    };

    struct Settings
    {
        float inputGainDb = 0.0f;
        float ceilingDb = -0.3f;
        float releaseMs = 80.0f;
        float lookaheadMs = 1.5f;
        Mode mode = Mode::transparent;
        float channelLink01 = 1.0f;
        bool gainMatch = false;
        bool truePeak8x = false;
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

    static constexpr double maxLookaheadSeconds = 0.005;
    static constexpr std::size_t minLookaheadCapacity = 2048;
    static constexpr std::size_t grTraceCapacity = 128;

    static std::size_t requiredCapacityFor (double sr) noexcept
    {
        const double rate = std::max (8000.0, sr);
        return std::max (minLookaheadCapacity,
                         static_cast<std::size_t> (std::ceil (rate * 0.0055)) + 16u);
    }

    static int lookaheadSamplesFor (double sr, float lookaheadMs) noexcept
    {
        const double rate = std::max (8000.0, sr);
        const double lookSec = static_cast<double> (clampVal (lookaheadMs, 0.0f, 5.0f)) * 0.001;
        const int maxLag = static_cast<int> (requiredCapacityFor (rate)) - 2;
        return clampInt (static_cast<int> (std::lround (lookSec * rate)), 0, maxLag);
    }

    static float measureTruePeak4x (const float* samples, std::size_t count) noexcept
    {
        return Bs1770TruePeakDetector::measureBuffer4x (samples, count);
    }

    static float measureTruePeak8x (const float* samples, std::size_t count) noexcept
    {
        return Bs1770TruePeakDetector::measureBuffer8x (samples, count);
    }

    LimiterProcessor()
    {
        prepare (48000.0);
    }

    LimiterProcessor (const LimiterProcessor& other)
        : sampleRate (other.sampleRate),
          delayL (other.delayL),
          delayR (other.delayR),
          detTpL (other.detTpL),
          detTpR (other.detTpR),
          outTpL (other.outTpL),
          outTpR (other.outTpR),
          dequePeakL (other.dequePeakL),
          dequeSampleL (other.dequeSampleL),
          dequePeakR (other.dequePeakR),
          dequeSampleR (other.dequeSampleR),
          writeIdx (other.writeIdx),
          dequeHeadL (other.dequeHeadL),
          dequeTailL (other.dequeTailL),
          dequeHeadR (other.dequeHeadR),
          dequeTailR (other.dequeTailR),
          sampleCounter (other.sampleCounter),
          envGainL (other.envGainL),
          envGainR (other.envGainR),
          progEnvL (other.progEnvL),
          progEnvR (other.progEnvR),
          curInputGainLin (other.curInputGainLin),
          curCeilingLin (other.curCeilingLin),
          curMatchGainLin (other.curMatchGainLin),
          primed (other.primed),
          lastGainLin (other.lastGainLin),
          lastOutPeakLin (other.lastOutPeakLin),
          blockMinGainLin (other.blockMinGainLin),
          blockMaxOutPeakLin (other.blockMaxOutPeakLin),
          grTraceRing (other.grTraceRing),
          grTraceWriteIdx (other.grTraceWriteIdx.load (std::memory_order_relaxed))
    {
    }

    LimiterProcessor& operator= (const LimiterProcessor& other)
    {
        if (this == &other)
            return *this;
        sampleRate = other.sampleRate;
        delayL = other.delayL;
        delayR = other.delayR;
        detTpL = other.detTpL;
        detTpR = other.detTpR;
        outTpL = other.outTpL;
        outTpR = other.outTpR;
        dequePeakL = other.dequePeakL;
        dequeSampleL = other.dequeSampleL;
        dequePeakR = other.dequePeakR;
        dequeSampleR = other.dequeSampleR;
        writeIdx = other.writeIdx;
        dequeHeadL = other.dequeHeadL;
        dequeTailL = other.dequeTailL;
        dequeHeadR = other.dequeHeadR;
        dequeTailR = other.dequeTailR;
        sampleCounter = other.sampleCounter;
        envGainL = other.envGainL;
        envGainR = other.envGainR;
        progEnvL = other.progEnvL;
        progEnvR = other.progEnvR;
        curInputGainLin = other.curInputGainLin;
        curCeilingLin = other.curCeilingLin;
        curMatchGainLin = other.curMatchGainLin;
        primed = other.primed;
        lastGainLin = other.lastGainLin;
        lastOutPeakLin = other.lastOutPeakLin;
        blockMinGainLin = other.blockMinGainLin;
        blockMaxOutPeakLin = other.blockMaxOutPeakLin;
        grTraceRing = other.grTraceRing;
        grTraceWriteIdx.store (other.grTraceWriteIdx.load (std::memory_order_relaxed),
                               std::memory_order_relaxed);
        return *this;
    }

    void prepare (double sr)
    {
        sampleRate = std::max (8000.0, sr);
        const std::size_t cap = requiredCapacityFor (sampleRate);
        // assign() pre-touches all allocated pages outside the audio callback.
        delayL.assign (cap, 0.0f);
        delayR.assign (cap, 0.0f);
        dequePeakL.assign (cap, 0.0f);
        dequeSampleL.assign (cap, 0u);
        dequePeakR.assign (cap, 0.0f);
        dequeSampleR.assign (cap, 0u);
        reset();
    }

    std::size_t getBufferCapacity() const noexcept { return delayL.size(); }

    void reset() noexcept
    {
        std::fill (delayL.begin(), delayL.end(), 0.0f);
        std::fill (delayR.begin(), delayR.end(), 0.0f);
        detTpL.reset();
        detTpR.reset();
        outTpL.reset();
        outTpR.reset();
        std::fill (dequePeakL.begin(), dequePeakL.end(), 0.0f);
        std::fill (dequeSampleL.begin(), dequeSampleL.end(), 0u);
        std::fill (dequePeakR.begin(), dequePeakR.end(), 0.0f);
        std::fill (dequeSampleR.begin(), dequeSampleR.end(), 0u);
        writeIdx = 0;
        dequeHeadL = 0;
        dequeTailL = 0;
        dequeHeadR = 0;
        dequeTailR = 0;
        sampleCounter = 0;
        envGainL = 1.0f;
        envGainR = 1.0f;
        progEnvL = 0.0f;
        progEnvR = 0.0f;
        curInputGainLin = 1.0f;
        curCeilingLin = 0.9660509f;
        curMatchGainLin = 1.0f;
        primed = false;
        lastGainLin = 1.0f;
        lastOutPeakLin = 0.0f;
        blockMinGainLin = 1.0f;
        blockMaxOutPeakLin = 0.0f;
        grTraceRing.fill (0.0f);
        grTraceWriteIdx.store (0u, std::memory_order_relaxed);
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
        c.lookaheadSamples = lookaheadSamplesFor (rate, lookMs);

        float attackScale = 0.65f;
        float fastRelScale = 1.0f;
        float slowRelScale = 1.0f;
        switch (s.mode)
        {
            case Mode::transparent: break;
            case Mode::punch:       fastRelScale = 0.55f; slowRelScale = 0.55f; break;
            case Mode::truePeak:    break;
            case Mode::modern:      attackScale = 0.45f; fastRelScale = 0.70f; slowRelScale = 0.90f; break;
            case Mode::dynamic:     attackScale = 0.85f; fastRelScale = 0.65f; slowRelScale = 1.80f; break;
            case Mode::safe:        slowRelScale = 1.35f; break;
        }

        const float attackSec = std::max (0.00010f, static_cast<float> (lookSec) * attackScale);
        const float fastRelSec = std::max (0.004f, relMs * 0.00035f * fastRelScale);
        const float slowRelSec = std::max (0.012f, relMs * 0.0015f * slowRelScale);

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
            curMatchGainLin = s.gainMatch ? (1.0f / std::max (1.0f, curInputGainLin)) : 1.0f;
            primed = true;
        }
        else
        {
            curInputGainLin += c.paramSmoothAlpha * (c.targetInputGainLin - curInputGainLin);
            curCeilingLin += c.paramSmoothAlpha * (c.targetCeilingLin - curCeilingLin);
            const float targetMatch = s.gainMatch ? (1.0f / std::max (1.0f, curInputGainLin)) : 1.0f;
            curMatchGainLin += c.paramSmoothAlpha * (targetMatch - curMatchGainLin);
        }

        const std::size_t cap = delayL.size();
        if (cap < 4u)
            return;

        // Push un-driven dry frame so parallel mix is 100% phase-aligned.
        delayL[writeIdx] = dryL;
        delayR[writeIdx] = dryR;
        const std::size_t lag = static_cast<std::size_t> (
            clampInt (c.lookaheadSamples, 0, static_cast<int> (cap) - 2));
        const std::size_t readIdx = (writeIdx + cap - lag) % cap;
        const float delDryL = delayL[readIdx];
        const float delDryR = delayR[readIdx];
        writeIdx = (writeIdx + 1) % cap;

        // Detector on incoming driven frame.
        const float inDrvL = dryL * curInputGainLin;
        const float inDrvR = dryR * curInputGainLin;

        // Keep BS.1770-4 True Peak histories warm across mode switches.
        const float detTpPeakL = detTpL.pushAndMeasure (inDrvL, s.truePeak8x);
        const float detTpPeakR = (numChannels >= 2)
                                     ? detTpR.pushAndMeasure (inDrvR, s.truePeak8x)
                                     : detTpPeakL;

        const bool isTruePeakMode = (s.mode == Mode::truePeak || s.mode == Mode::safe);
        const float detPeakL = isTruePeakMode ? std::max (std::abs (inDrvL), detTpPeakL)
                                              : std::abs (inDrvL);
        const float detPeakR = isTruePeakMode ? std::max (std::abs (inDrvR), detTpPeakR)
                                              : std::abs (inDrvR);

        const float windowPeakL = pushDequeMax (dequePeakL, dequeSampleL, dequeHeadL, dequeTailL,
                                                cap, detPeakL, lag);
        const float windowPeakR = (numChannels >= 2)
                                      ? pushDequeMax (dequePeakR, dequeSampleR, dequeHeadR, dequeTailR,
                                                      cap, detPeakR, lag)
                                      : windowPeakL;
        ++sampleCounter;

        // Safety margins: True Peak = -0.1 dB, Safe = -0.3 dB.
        const float margin = (s.mode == Mode::safe)
                                 ? 0.9660509f
                                 : ((s.mode == Mode::truePeak) ? 0.9885531f : 1.0f);
        const float safeCeiling = std::max (1.0e-5f, curCeilingLin * margin);

        updateEnvelope (windowPeakL, safeCeiling, c, envGainL, progEnvL);
        if (numChannels >= 2)
            updateEnvelope (windowPeakR, safeCeiling, c, envGainR, progEnvR);
        else
            envGainR = envGainL;

        const float link = clampVal (s.channelLink01, 0.0f, 1.0f);
        const float linkedGain = std::min (envGainL, envGainR);
        float gainL = envGainL + link * (linkedGain - envGainL);
        float gainR = envGainR + link * (linkedGain - envGainR);

        float wetL = delDryL * curInputGainLin;
        float wetR = delDryR * curInputGainLin;

        // Keep post-delay true-peak detector warm and catch residual ISP peaks
        // even when lookahead is set to 0 ms.
        const float outTpPeakL = outTpL.pushAndMeasure (wetL, s.truePeak8x);
        const float outTpPeakR = (numChannels >= 2)
                                     ? outTpR.pushAndMeasure (wetR, s.truePeak8x)
                                     : outTpPeakL;

        const float catchPeakL = isTruePeakMode ? std::max (std::abs (wetL), outTpPeakL)
                                                : std::abs (wetL);
        const float catchPeakR = isTruePeakMode ? std::max (std::abs (wetR), outTpPeakR)
                                                : std::abs (wetR);

        if (catchPeakL * gainL > safeCeiling && catchPeakL > 1.0e-9f)
        {
            const float cGain = safeCeiling / catchPeakL;
            gainL = std::min (gainL, cGain);
            envGainL = std::min (envGainL, cGain);
        }
        if (numChannels >= 2 && catchPeakR * gainR > safeCeiling && catchPeakR > 1.0e-9f)
        {
            const float cGain = safeCeiling / catchPeakR;
            gainR = std::min (gainR, cGain);
            envGainR = std::min (envGainR, cGain);
        }
        if (link > 0.0f)
        {
            const float minCatch = std::min (gainL, gainR);
            gainL = gainL + link * (minCatch - gainL);
            gainR = gainR + link * (minCatch - gainR);
        }

        // Apply gain reduction BEFORE soft pre-knee so Punch/Modern never
        // double-attenuate or distort loud signals down below ceiling.
        float outL = wetL * gainL;
        float outR = wetR * gainR;
        if (s.mode == Mode::punch)
        {
            outL = softPreKnee (outL, safeCeiling, 0.96f);
            outR = softPreKnee (outR, safeCeiling, 0.96f);
        }
        else if (s.mode == Mode::modern)
        {
            outL = softPreKnee (outL, safeCeiling, 0.94f);
            outR = softPreKnee (outR, safeCeiling, 0.94f);
        }

        wetL = clampVal (outL, -safeCeiling, safeCeiling) * curMatchGainLin;
        wetR = clampVal (outR, -safeCeiling, safeCeiling) * curMatchGainLin;

        left = delDryL + (wetL - delDryL) * clampedMix;
        if (numChannels >= 2)
            right = delDryR + (wetR - delDryR) * clampedMix;

        // Track linear peaks per sample (zero log10 in audio loop).
        lastGainLin = clampVal (std::min (gainL, gainR), 1.0e-6f, 1.0f);
        lastOutPeakLin = std::max (std::abs (wetL), std::abs (wetR));
        blockMinGainLin = std::min (blockMinGainLin, lastGainLin);
        blockMaxOutPeakLin = std::max (blockMaxOutPeakLin, lastOutPeakLin);
    }

    /** Converts accumulated linear block extrema into dB once per block and
        appends a point to the lock-free scrolling GR trace ring. */
    void finishBlockMeters() noexcept
    {
        const float clampedMin = clampVal (blockMinGainLin, 1.0e-6f, 1.0f);
        const float blockGrDb = (clampedMin < 0.9999f)
                                    ? (-j37math::fastGainToDb (clampedMin, -120.0f))
                                    : 0.0f;
        const std::size_t idx = grTraceWriteIdx.load (std::memory_order_relaxed);
        grTraceRing[idx % grTraceCapacity] = blockGrDb;
        grTraceWriteIdx.store ((idx + 1u) % grTraceCapacity, std::memory_order_release);
        blockMinGainLin = 1.0f;
        blockMaxOutPeakLin = 0.0f;
    }

    /** Copies up to maxCount scrolling GR trace values ordered oldest -> newest. */
    std::size_t copyGrTrace (float* dst, std::size_t maxCount) const noexcept
    {
        if (dst == nullptr || maxCount == 0u)
            return 0u;
        const std::size_t count = std::min (maxCount, grTraceCapacity);
        const std::size_t head = grTraceWriteIdx.load (std::memory_order_acquire) % grTraceCapacity;
        const std::size_t start = (head + grTraceCapacity - count) % grTraceCapacity;
        for (std::size_t i = 0; i < count; ++i)
            dst[i] = grTraceRing[(start + i) % grTraceCapacity];
        return count;
    }

    float getLastGainReductionDb() const noexcept
    {
        const float g = clampVal (lastGainLin, 1.0e-6f, 1.0f);
        return (g < 0.9999f) ? (-j37math::fastGainToDb (g, -120.0f)) : 0.0f;
    }

    float getLastOutputPeakDb() const noexcept
    {
        return j37math::fastGainToDb (std::max (1.0e-6f, lastOutPeakLin), -70.0f);
    }

    float getLastGainLin() const noexcept { return lastGainLin; }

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

    static float softPreKnee (float x, float ceiling, float kneeFrac) noexcept
    {
        const float a = std::abs (x);
        const float knee = kneeFrac * ceiling;
        if (a <= knee)
            return x;
        const float span = std::max (1.0e-5f, ceiling - knee);
        const float d = (a - knee) / span;
        const float shaped = knee + span * j37math::fastTanh (d);
        return (x < 0.0f ? -1.0f : 1.0f) * std::min (ceiling, shaped);
    }

    float pushDequeMax (std::vector<float>& peaks, std::vector<std::uint64_t>& samples,
                        std::size_t& head, std::size_t& tail,
                        std::size_t cap, float detPeak, std::size_t lag) const noexcept
    {
        while (head != tail)
        {
            const std::size_t back = (tail + cap - 1u) % cap;
            if (peaks[back] <= detPeak)
                tail = back;
            else
                break;
        }
        peaks[tail] = detPeak;
        samples[tail] = sampleCounter;
        tail = (tail + 1u) % cap;
        if (tail == head)
            head = (head + 1u) % cap;

        while (head != tail && samples[head] + static_cast<std::uint64_t> (lag) < sampleCounter)
            head = (head + 1u) % cap;

        return peaks[head];
    }

    static void updateEnvelope (float windowPeak, float safeCeiling,
                                const BlockCoeffs& c,
                                float& envGain, float& progEnv) noexcept
    {
        const float reqGain = (windowPeak > safeCeiling && windowPeak > 1.0e-9f)
                                  ? (safeCeiling / windowPeak)
                                  : 1.0f;

        progEnv += c.progAlpha * ((1.0f - reqGain) - progEnv);
        if (! std::isfinite (progEnv) || std::abs (progEnv) < 1.0e-18f)
            progEnv = 0.0f;

        const float relAlpha = c.fastReleaseAlpha
                               + clampVal (progEnv, 0.0f, 1.0f)
                                     * (c.slowReleaseAlpha - c.fastReleaseAlpha);
        envGain += (reqGain - envGain) * (reqGain < envGain ? c.attackAlpha : relAlpha);
        if (! std::isfinite (envGain))
            envGain = 1.0f;
        if (envGain > 0.999999f && reqGain >= 1.0f)
            envGain = 1.0f;
    }

    double sampleRate = 48000.0;
    std::vector<float> delayL;
    std::vector<float> delayR;
    Bs1770TruePeakDetector detTpL;
    Bs1770TruePeakDetector detTpR;
    Bs1770TruePeakDetector outTpL;
    Bs1770TruePeakDetector outTpR;
    std::vector<float> dequePeakL;
    std::vector<std::uint64_t> dequeSampleL;
    std::vector<float> dequePeakR;
    std::vector<std::uint64_t> dequeSampleR;

    std::size_t writeIdx = 0;
    std::size_t dequeHeadL = 0;
    std::size_t dequeTailL = 0;
    std::size_t dequeHeadR = 0;
    std::size_t dequeTailR = 0;
    std::uint64_t sampleCounter = 0;

    float envGainL = 1.0f;
    float envGainR = 1.0f;
    float progEnvL = 0.0f;
    float progEnvR = 0.0f;
    float curInputGainLin = 1.0f;
    float curCeilingLin = 0.9660509f;
    float curMatchGainLin = 1.0f;
    bool primed = false;

    float lastGainLin = 1.0f;
    float lastOutPeakLin = 0.0f;
    float blockMinGainLin = 1.0f;
    float blockMaxOutPeakLin = 0.0f;

    std::array<float, grTraceCapacity> grTraceRing {};
    std::atomic<std::size_t> grTraceWriteIdx { 0u };
};

} // namespace j37dsp
