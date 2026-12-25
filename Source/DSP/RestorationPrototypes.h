// =============================================================================
//  RestorationPrototypes: streaming DeReverbPrototype & DeClipPrototype
//  (Stage 5a).
//
//  Header-only, zero JUCE dependency, zero heap allocation, zero hot-loop libm.
// =============================================================================
#pragma once

#include "J37Math.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace j37dsp
{
    // =========================================================================
    //  DeReverbPrototype: 4-band exact-phase LR4 dual-envelope tail attenuator.
    //  Preserves direct onsets (fastEnv >= slowEnv) while attenuating decaying
    //  diffuse tails (fastEnv < slowEnv).
    // =========================================================================
    class DeReverbPrototype
    {
    public:
        static constexpr std::size_t numBands = 4;
        static constexpr std::size_t numXovers = numBands - 1;

        struct Settings
        {
            float amount01 = 0.0f;
            float maxReductionDb = 12.0f;
            float sensitivity01 = 0.5f;
            float mix01 = 1.0f;
            bool deltaListen = false;
        };

        void prepare (double sampleRateIn) noexcept
        {
            sampleRate = sampleRateIn > 1.0 ? sampleRateIn : 48000.0;
            static constexpr double xoverHz[numXovers] { 250.0, 1200.0, 4500.0 };
            for (std::size_t ch = 0; ch < 2; ++ch)
            {
                for (std::size_t k = 0; k < numXovers; ++k)
                {
                    lpA[ch][k].setCutoff (xoverHz[k], sampleRate);
                    lpB[ch][k].setCutoff (xoverHz[k], sampleRate);
                    hpA[ch][k].setCutoff (xoverHz[k], sampleRate);
                    hpB[ch][k].setCutoff (xoverHz[k], sampleRate);
                    for (std::size_t m = 0; m < numBands; ++m)
                        ap[ch][k][m].setCutoff (xoverHz[k], sampleRate);
                }
            }
            const float sr = static_cast<float> (sampleRate);
            fastAtt = 1.0f - std::exp (-1.0f / (sr * 0.002f));
            fastRel = 1.0f - std::exp (-1.0f / (sr * 0.025f));
            slowAtt = 1.0f - std::exp (-1.0f / (sr * 0.025f));
            slowRel = 1.0f - std::exp (-1.0f / (sr * 0.800f));
            gainAtt = 1.0f - std::exp (-1.0f / (sr * 0.008f));
            gainRel = 1.0f - std::exp (-1.0f / (sr * 0.003f));
            reset();
        }

        void reset() noexcept
        {
            for (std::size_t ch = 0; ch < 2; ++ch)
            {
                for (std::size_t k = 0; k < numXovers; ++k)
                {
                    lpA[ch][k].reset(); lpB[ch][k].reset();
                    hpA[ch][k].reset(); hpB[ch][k].reset();
                    for (std::size_t m = 0; m < numBands; ++m)
                        ap[ch][k][m].reset();
                }
            }
            fastEnv.fill (0.0f);
            slowEnv.fill (0.0f);
            bandGain.fill (1.0f);
        }

        void processBlock (float* left, float* right, int numSamples, const Settings& s) noexcept
        {
            if (left == nullptr || numSamples <= 0)
                return;

            const float amount = std::clamp (s.amount01, 0.0f, 1.0f);
            const float mix = std::clamp (s.mix01, 0.0f, 1.0f);
            if (amount <= 1.0e-5f || mix <= 1.0e-5f)
            {
                if (s.deltaListen)
                {
                    for (int i = 0; i < numSamples; ++i)
                    {
                        left[i] = 0.0f;
                        if (right != nullptr)
                            right[i] = 0.0f;
                    }
                }
                return;
            }

            const float maxRedDb = std::clamp (s.maxReductionDb, 0.0f, 18.0f) * amount;
            const float dirThresh = 0.55f + 0.35f * std::clamp (s.sensitivity01, 0.0f, 1.0f);
            const bool stereo = (right != nullptr);

            for (int i = 0; i < numSamples; ++i)
            {
                const float dryL = std::isfinite (left[i]) ? left[i] : 0.0f;
                const float dryR = stereo ? (std::isfinite (right[i]) ? right[i] : 0.0f) : dryL;

                std::array<double, numBands> bL {};
                std::array<double, numBands> bR {};
                split (0, static_cast<double> (dryL), bL);
                if (stereo)
                    split (1, static_cast<double> (dryR), bR);
                else
                    bR = bL;

                double sumL = 0.0;
                double sumR = 0.0;
                for (std::size_t b = 0; b < numBands; ++b)
                {
                    const float pk = static_cast<float> (std::max (std::abs (bL[b]), std::abs (bR[b])));
                    fastEnv[b] += (pk - fastEnv[b]) * (pk > fastEnv[b] ? fastAtt : fastRel);
                    slowEnv[b] += (pk - slowEnv[b]) * (pk > slowEnv[b] ? slowAtt : slowRel);
                    if (fastEnv[b] < 1.0e-18f) fastEnv[b] = 0.0f;
                    if (slowEnv[b] < 1.0e-18f) slowEnv[b] = 0.0f;

                    float targetG = 1.0f;
                    if (slowEnv[b] > 1.0e-5f)
                    {
                        const float directness = fastEnv[b] / std::max (slowEnv[b], 1.0e-7f);
                        if (directness < dirThresh)
                        {
                            const float tail01 = std::clamp ((dirThresh - directness) / 0.35f, 0.0f, 1.0f);
                            targetG = j37math::fastDbToGain (-maxRedDb * tail01);
                        }
                    }
                    bandGain[b] += (targetG - bandGain[b]) * (targetG < bandGain[b] ? gainAtt : gainRel);
                    sumL += bL[b] * static_cast<double> (bandGain[b]);
                    sumR += bR[b] * static_cast<double> (bandGain[b]);
                }

                const float wetL = static_cast<float> (sumL);
                left[i] = s.deltaListen ? (dryL - wetL) * mix : dryL + (wetL - dryL) * mix;
                if (stereo)
                {
                    const float wetR = static_cast<float> (sumR);
                    right[i] = s.deltaListen ? (dryR - wetR) * mix : dryR + (wetR - dryR) * mix;
                }
            }
        }

    private:
        struct Bw2SvfDouble
        {
            static constexpr double kButter = 1.4142135623730951;
            double a1 = 1.0, a2 = 0.0, a3 = 0.0;
            double s1 = 0.0, s2 = 0.0;

            void setCutoff (double hz, double sr) noexcept
            {
                const double g = std::tan (3.14159265358979323846 * std::clamp (hz, 20.0, sr * 0.45) / sr);
                a1 = 1.0 / (1.0 + g * (g + kButter));
                a2 = g * a1;
                a3 = g * a2;
            }
            void reset() noexcept { s1 = 0.0; s2 = 0.0; }
            double processLow (double x) noexcept
            {
                const double v3 = x - s2;
                const double v1 = a1 * s1 + a2 * v3;
                const double v2 = s2 + a2 * s1 + a3 * v3;
                s1 = flush (2.0 * v1 - s1);
                s2 = flush (2.0 * v2 - s2);
                return v2;
            }
            double processHigh (double x) noexcept
            {
                const double v3 = x - s2;
                const double v1 = a1 * s1 + a2 * v3;
                const double v2 = s2 + a2 * s1 + a3 * v3;
                s1 = flush (2.0 * v1 - s1);
                s2 = flush (2.0 * v2 - s2);
                return x - kButter * v1 - v2;
            }
            double processAllpass (double x) noexcept
            {
                const double v3 = x - s2;
                const double v1 = a1 * s1 + a2 * v3;
                const double v2 = s2 + a2 * s1 + a3 * v3;
                s1 = flush (2.0 * v1 - s1);
                s2 = flush (2.0 * v2 - s2);
                return x - 2.0 * kButter * v1;
            }
            static double flush (double v) noexcept
            {
                return (! std::isfinite (v) || std::abs (v) < 1.0e-24) ? 0.0 : v;
            }
        };

        void split (std::size_t ch, double x, std::array<double, numBands>& out) noexcept
        {
            double rem = x;
            for (std::size_t k = 0; k < numXovers; ++k)
            {
                const double low = lpB[ch][k].processLow (lpA[ch][k].processLow (rem));
                const double high = hpB[ch][k].processHigh (hpA[ch][k].processHigh (rem));
                for (std::size_t m = 0; m < k; ++m)
                    out[m] = ap[ch][k][m].processAllpass (out[m]);
                out[k] = low;
                rem = high;
            }
            out[numXovers] = rem;
        }

        double sampleRate = 48000.0;
        float fastAtt = 0.01f, fastRel = 0.0008f;
        float slowAtt = 0.0006f, slowRel = 0.00007f;
        float gainAtt = 0.0026f, gainRel = 0.007f;
        std::array<std::array<Bw2SvfDouble, numXovers>, 2> lpA {}, lpB {}, hpA {}, hpB {};
        std::array<std::array<std::array<Bw2SvfDouble, numBands>, numXovers>, 2> ap {};
        std::array<float, numBands> fastEnv {};
        std::array<float, numBands> slowEnv {};
        std::array<float, numBands> bandGain {};
    };

    // =========================================================================
    //  DeClipPrototype: lookahead cubic Hermite spline clip-run reconstructor.
    //  Detects consecutive clipped runs (|x| >= threshold) and smoothly bridges
    //  them from boundary slopes, clamped to +/- 2.5x threshold.
    // =========================================================================
    class DeClipPrototype
    {
    public:
        static constexpr std::size_t lookahead = 64;
        static constexpr std::size_t ringSize = 128;
        static constexpr std::size_t maxRun = 48;

        struct Settings
        {
            float threshold = 0.95f;
            float amount01 = 0.0f;
            float outputTrimDb = 0.0f;
            bool deltaListen = false;
        };

        void prepare (double) noexcept { reset(); }

        void reset() noexcept
        {
            for (std::size_t ch = 0; ch < 2; ++ch)
            {
                inRing[ch].fill (0.0f);
                workRing[ch].fill (0.0f);
                clipFlag[ch].fill (false);
            }
            writePos = 0;
        }

        int getLatencySamples() const noexcept { return static_cast<int> (lookahead); }

        void processBlock (float* left, float* right, int numSamples, const Settings& s) noexcept
        {
            if (left == nullptr || numSamples <= 0)
                return;

            const float thr = std::clamp (s.threshold, 0.1f, 1.0f);
            const float amount = std::clamp (s.amount01, 0.0f, 1.0f);
            const float trim = j37math::fastDbToGain (std::clamp (s.outputTrimDb, -12.0f, 12.0f));
            const bool stereo = (right != nullptr);

            for (int i = 0; i < numSamples; ++i)
            {
                const float inL = std::isfinite (left[i]) ? left[i] : 0.0f;
                const float inR = stereo ? (std::isfinite (right[i]) ? right[i] : 0.0f) : 0.0f;

                pushSample (0, inL, thr, amount);
                if (stereo)
                    pushSample (1, inR, thr, amount);

                const std::size_t readIdx = (writePos + ringSize - lookahead) % ringSize;
                const float dryL = inRing[0][readIdx];
                const float cleanL = (amount <= 1.0e-5f) ? dryL : workRing[0][readIdx] * trim;
                left[i] = s.deltaListen ? (dryL - cleanL) : cleanL;

                if (stereo)
                {
                    const float dryR = inRing[1][readIdx];
                    const float cleanR = (amount <= 1.0e-5f) ? dryR : workRing[1][readIdx] * trim;
                    right[i] = s.deltaListen ? (dryR - cleanR) : cleanR;
                }

                writePos = (writePos + 1u) % ringSize;
            }
        }

    private:
        void pushSample (std::size_t ch, float x, float thr, float amount) noexcept
        {
            inRing[ch][writePos] = x;
            workRing[ch][writePos] = x;
            const bool clipped = (std::abs (x) >= thr * 0.999f);
            clipFlag[ch][writePos] = clipped;

            if (amount <= 1.0e-5f || clipped)
                return;

            // Current sample is unclipped: check if it closes a clipped run ending at writePos - 1.
            const std::size_t lastIdx = (writePos + ringSize - 1u) % ringSize;
            if (! clipFlag[ch][lastIdx])
                return;

            std::size_t runLen = 0;
            while (runLen < maxRun)
            {
                const std::size_t idx = (lastIdx + ringSize - runLen) % ringSize;
                if (! clipFlag[ch][idx])
                    break;
                ++runLen;
            }

            if (runLen < 2 || runLen >= maxRun)
                return;

            const std::size_t startBefore = (lastIdx + ringSize - runLen) % ringSize;
            const std::size_t startBefore2 = (startBefore + ringSize - 1u) % ringSize;
            const std::size_t endAfter = writePos;
            const std::size_t endAfter2 = (writePos + 1u) % ringSize; // not yet filled; use x0 slope

            const float y0 = inRing[ch][startBefore];
            const float yPrev = inRing[ch][startBefore2];
            const float y1 = x;
            const float span = static_cast<float> (runLen + 1u);
            const float m0 = (y0 - yPrev) * span;
            // Mirror boundary slope smoothly for trailing edge inside single-sample arrival.
            const float yLastClip = inRing[ch][lastIdx];
            const float m1 = (y1 - yLastClip) * span;
            (void) endAfter;
            (void) endAfter2;

            const float maxAmp = thr * 2.5f;
            for (std::size_t k = 1; k <= runLen; ++k)
            {
                const float t = static_cast<float> (k) / span;
                const float t2 = t * t;
                const float t3 = t2 * t;
                const float h00 = 2.0f * t3 - 3.0f * t2 + 1.0f;
                const float h10 = t3 - 2.0f * t2 + t;
                const float h01 = -2.0f * t3 + 3.0f * t2;
                const float h11 = t3 - t2;
                const float interp = std::clamp (h00 * y0 + h10 * m0 + h01 * y1 + h11 * m1, -maxAmp, maxAmp);
                const std::size_t dst = (startBefore + k) % ringSize;
                workRing[ch][dst] = inRing[ch][dst] + (interp - inRing[ch][dst]) * amount;
            }
        }

        std::array<std::array<float, ringSize>, 2> inRing {};
        std::array<std::array<float, ringSize>, 2> workRing {};
        std::array<std::array<bool, ringSize>, 2> clipFlag {};
        std::size_t writePos = 0;
    };
} // namespace j37dsp
