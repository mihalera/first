// =============================================================================
//  Band-limited harmonic exciter (Stage 4).
//
//  Signal flow:
//    1. Double-precision LR4 crossover splits input into low and high bands.
//    2. High band passes through a local LinearPhaseOversampler (1x/2x/4x)
//       running a blendable even-order (warm tube-like asymmetric + DC blocker)
//       and odd-order (fastTanh) harmonic generator, followed by a sub-harmonic
//       high-pass to suppress low-end IM products.
//    3. Low band and dry signal pass through fixed pre-allocated delay rings
//       aligned to the exact integer oversampler latency.
//    4. Recombined signal is trimmed (outputTrimDb) and mixed with aligned dry
//       scaled by shared creativeIntensity01.
//
//  Header-only, zero JUCE dependency, zero heap allocation, zero hot-loop libm.
// =============================================================================
#pragma once

#include "J37Math.h"
#include "LinearPhaseOversampler.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace j37dsp
{
    class ExciterProcessor
    {
    public:
        static constexpr int maxDelayRing = 64;

        struct Settings
        {
            float freqHz = 3500.0f;          // crossover 1500..10000 Hz
            float drive01 = 0.0f;            // harmonic drive 0..1
            float harmonics01 = 0.5f;        // 0 = even (warm), 1 = odd (crisp)
            float mix01 = 1.0f;              // dry/wet 0..1
            float outputTrimDb = 0.0f;       // -12..+12 dB
            float creativeIntensity01 = 1.0f; // shared macro intensity scaler 0..1
        };

        void prepare (double sampleRateIn) noexcept
        {
            sampleRate = sampleRateIn > 1.0 ? sampleRateIn : 48000.0;
            cachedFreqHz = -1.0f;
            cachedTrimDb = -999.0f;
            cachedTrimGain = 1.0f;
            updateDcCoeff();
            reset();
        }

        void reset() noexcept
        {
            for (std::size_t ch = 0; ch < 2; ++ch)
            {
                for (std::size_t s = 0; s < 2; ++s)
                {
                    lpStages[ch][s].reset();
                    hpStages[ch][s].reset();
                }
                cleanHp[ch].reset();
                oversamplers[ch].reset();
                dryRing[ch].fill (0.0f);
                lowRing[ch].fill (0.0f);
                dcState[ch] = 0.0f;
            }
            ringWritePos = 0;
        }

        void setOversampleFactor (int factor) noexcept
        {
            const auto next = (factor >= 4) ? LinearPhaseOversampler::Factor::x4
                            : (factor >= 2) ? LinearPhaseOversampler::Factor::x2
                                            : LinearPhaseOversampler::Factor::x1;
            if (next == osFactor)
                return;
            osFactor = next;
            updateDcCoeff();
            reset();
        }

        int getOversampleFactor() const noexcept
        {
            return LinearPhaseOversampler::factorMultiplier (osFactor);
        }

        int getLatencySamples() const noexcept
        {
            return LinearPhaseOversampler::latencySamples (osFactor);
        }

        void processBlock (float* left, float* right, int numSamples, const Settings& s) noexcept
        {
            if (left == nullptr || numSamples <= 0)
                return;

            const float freq = std::clamp (s.freqHz, 1500.0f, 10000.0f);
            if (std::abs (freq - cachedFreqHz) > 0.5f)
            {
                updateCrossover (freq);
                cachedFreqHz = freq;
            }

            const float trimDb = std::clamp (s.outputTrimDb, -12.0f, 12.0f);
            if (std::abs (trimDb - cachedTrimDb) > 1.0e-3f)
            {
                cachedTrimGain = j37math::fastDbToGain (trimDb);
                cachedTrimDb = trimDb;
            }

            const float drive01 = std::clamp (s.drive01, 0.0f, 1.0f);
            const float harm01 = std::clamp (s.harmonics01, 0.0f, 1.0f);
            const float effMix = std::clamp (s.mix01, 0.0f, 1.0f)
                               * std::clamp (s.creativeIntensity01, 0.0f, 1.0f);
            const bool idle = (effMix <= 1.0e-5f || drive01 <= 1.0e-5f);
            const int lat = getLatencySamples();

            if (osFactor == LinearPhaseOversampler::Factor::x1 && idle)
                return;

            const float driveGain = 1.0f + drive01 * 7.0f;
            const float invDriveGain = 1.0f / driveGain;
            const float evenCoeff = drive01 * 0.65f;
            const float oddBlend = harm01;
            const float evenBlend = 1.0f - harm01;
            const float makeup = 1.0f + drive01 * 0.35f;
            const float engage = std::min (1.0f, drive01 * 10.0f);
            const float blend = effMix * engage;
            const float trim = cachedTrimGain;

            const int numCh = (right != nullptr) ? 2 : 1;
            for (int i = 0; i < numSamples; ++i)
            {
                const int readPos = (ringWritePos - lat + maxDelayRing) % maxDelayRing;
                for (int c = 0; c < numCh; ++c)
                {
                    float* chBuf = (c == 0) ? left : right;
                    const auto ch = static_cast<std::size_t> (c);
                    const float in = std::isfinite (chBuf[i]) ? chBuf[i] : 0.0f;

                    if (osFactor != LinearPhaseOversampler::Factor::x1)
                    {
                        dryRing[ch][static_cast<std::size_t> (ringWritePos)] = in;
                        const float alignedDry = dryRing[ch][static_cast<std::size_t> (readPos)];

                        if (idle)
                        {
                            chBuf[i] = alignedDry;
                            continue;
                        }

                        const float low = lpStages[ch][1].processLow (lpStages[ch][0].processLow (in));
                        const float high = hpStages[ch][1].processHigh (hpStages[ch][0].processHigh (in));

                        lowRing[ch][static_cast<std::size_t> (ringWritePos)] = low;
                        const float alignedLow = lowRing[ch][static_cast<std::size_t> (readPos)];

                        float excited = oversamplers[ch].processSample (high, osFactor,
                            [this, ch, driveGain, invDriveGain, evenCoeff, evenBlend, oddBlend] (float x) noexcept
                            {
                                return generateHarmonics (ch, x, driveGain, invDriveGain,
                                                          evenCoeff, evenBlend, oddBlend);
                            });
                        excited = cleanHp[ch].processHigh (excited) * makeup;
                        const float wet = (alignedLow + excited) * trim;
                        chBuf[i] = alignedDry + (wet - alignedDry) * blend;
                    }
                    else
                    {
                        const float low = lpStages[ch][1].processLow (lpStages[ch][0].processLow (in));
                        const float high = hpStages[ch][1].processHigh (hpStages[ch][0].processHigh (in));
                        float excited = generateHarmonics (ch, high, driveGain, invDriveGain,
                                                           evenCoeff, evenBlend, oddBlend);
                        excited = cleanHp[ch].processHigh (excited) * makeup;
                        const float wet = (low + excited) * trim;
                        chBuf[i] = in + (wet - in) * blend;
                    }
                }
                if (++ringWritePos >= maxDelayRing)
                    ringWritePos = 0;
            }
        }

    private:
        struct Bw2SvfDouble
        {
            double g = 0.1;
            double k = 1.4142135623730951;
            double a1 = 1.0;
            double a2 = 0.0;
            double a3 = 0.0;
            double s1 = 0.0;
            double s2 = 0.0;

            void setCutoff (double hz, double sr) noexcept
            {
                const double clamped = std::clamp (hz, 20.0, sr * 0.45);
                g = std::tan (3.14159265358979323846 * clamped / sr);
                a1 = 1.0 / (1.0 + g * (g + k));
                a2 = g * a1;
                a3 = g * a2;
            }

            void reset() noexcept { s1 = 0.0; s2 = 0.0; }

            float processLow (float x) noexcept
            {
                const double xd = static_cast<double> (x);
                const double v3 = xd - s2;
                const double v1 = a1 * s1 + a2 * v3;
                const double v2 = s2 + a2 * s1 + a3 * v3;
                s1 = flush (2.0 * v1 - s1);
                s2 = flush (2.0 * v2 - s2);
                return static_cast<float> (v2);
            }

            float processHigh (float x) noexcept
            {
                const double xd = static_cast<double> (x);
                const double v3 = xd - s2;
                const double v1 = a1 * s1 + a2 * v3;
                const double v2 = s2 + a2 * s1 + a3 * v3;
                s1 = flush (2.0 * v1 - s1);
                s2 = flush (2.0 * v2 - s2);
                return static_cast<float> (xd - k * v1 - v2);
            }

            static double flush (double v) noexcept
            {
                return (! std::isfinite (v) || std::abs (v) < 1.0e-24) ? 0.0 : v;
            }
        };

        void updateCrossover (float freqHz) noexcept
        {
            const double cleanHz = std::clamp (static_cast<double> (freqHz) * 0.5, 250.0, 5000.0);
            for (std::size_t ch = 0; ch < 2; ++ch)
            {
                for (std::size_t s = 0; s < 2; ++s)
                {
                    lpStages[ch][s].setCutoff (static_cast<double> (freqHz), sampleRate);
                    hpStages[ch][s].setCutoff (static_cast<double> (freqHz), sampleRate);
                }
                cleanHp[ch].setCutoff (cleanHz, sampleRate);
            }
        }

        void updateDcCoeff() noexcept
        {
            const double activeRate = sampleRate * static_cast<double> (getOversampleFactor());
            dcAlpha = static_cast<float> (1.0 - std::exp (-6.283185307179586 * 20.0 / activeRate));
        }

        float generateHarmonics (std::size_t ch, float x, float driveGain, float invDriveGain,
                                 float evenCoeff, float evenBlend, float oddBlend) noexcept
        {
            const float safeX = std::clamp (x, -4.0f, 4.0f);
            // Even-order warm asymmetric curve with oversampled DC blocker.
            const float evenRaw = safeX + evenCoeff * (safeX * safeX);
            float& dc = dcState[ch];
            dc += dcAlpha * (evenRaw - dc);
            if (! std::isfinite (dc) || std::abs (dc) < 1.0e-20f)
                dc = 0.0f;
            const float evenSig = j37math::fastTanh (evenRaw - dc);

            // Odd-order crisp symmetric curve.
            const float oddSig = j37math::fastTanh (safeX * driveGain) * invDriveGain;

            // Slight harmonic lift keeps audible air without blasting level.
            return evenSig * evenBlend + oddSig * oddBlend;
        }

        double sampleRate = 48000.0;
        LinearPhaseOversampler::Factor osFactor = LinearPhaseOversampler::Factor::x2;
        float cachedFreqHz = -1.0f;
        float cachedTrimDb = -999.0f;
        float cachedTrimGain = 1.0f;
        float dcAlpha = 0.0013f;

        std::array<std::array<Bw2SvfDouble, 2>, 2> lpStages {};
        std::array<std::array<Bw2SvfDouble, 2>, 2> hpStages {};
        std::array<Bw2SvfDouble, 2> cleanHp {};
        std::array<LinearPhaseOversampler, 2> oversamplers {};
        std::array<std::array<float, maxDelayRing>, 2> dryRing {};
        std::array<std::array<float, maxDelayRing>, 2> lowRing {};
        std::array<float, 2> dcState {};
        int ringWritePos = 0;
    };
} // namespace j37dsp
