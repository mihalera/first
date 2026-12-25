// =============================================================================
//  UnmaskProcessor: 8-band external-sidechain dynamic spectral unmasker (Stage 5).
//
//  Carves space only in frequency bands where the external sidechain carries
//  energy above sensitivityDb, using double-precision Cytomic TPT/ZDF SVF
//  detectors and peaking cut filters. Bit-exact bypass when sidechain is
//  disconnected or amount/mix is zero. Supports DELTA removed-signal audition.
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
    class UnmaskProcessor
    {
    public:
        static constexpr std::size_t numBands = 8;

        struct Settings
        {
            float amount01 = 0.0f;
            float maxCutDb = 12.0f;
            float sensitivityDb = -24.0f;
            float attackMs = 5.0f;
            float releaseMs = 120.0f;
            float lowFreqHz = 80.0f;
            float highFreqHz = 12000.0f;
            float mix01 = 1.0f;
            bool deltaListen = false;
        };

        void prepare (double sampleRateIn) noexcept
        {
            sampleRate = sampleRateIn > 1.0 ? sampleRateIn : 48000.0;
            static constexpr double defaultFreqs[numBands] {
                120.0, 250.0, 500.0, 1000.0, 2000.0, 3500.0, 6000.0, 9500.0
            };
            constexpr double pi = 3.14159265358979323846;
            for (std::size_t b = 0; b < numBands; ++b)
            {
                bandFreqs[b] = defaultFreqs[b];
                const double fc = std::clamp (bandFreqs[b], 20.0, sampleRate * 0.45);
                bandG[b] = std::tan (pi * fc / sampleRate);
                detCoeffs[b].setBandpass (bandG[b], 3.0);
                cutCoeffs[b].setBell (bandG[b], 1.4, 1.0);
            }
            cachedAttackMs = -1.0f;
            cachedReleaseMs = -1.0f;
            reset();
        }

        void reset() noexcept
        {
            for (std::size_t b = 0; b < numBands; ++b)
            {
                detStates[0][b].reset();
                detStates[1][b].reset();
                audioStates[0][b].reset();
                audioStates[1][b].reset();
                detEnv[b] = 0.0;
                cutDbSmooth[b] = 0.0f;
                cutCoeffs[b].setBell (bandG[b], 1.4, 1.0);
            }
            hopCounter = 0;
            sidechainActive = false;
        }

        bool isSidechainActive() const noexcept { return sidechainActive; }

        float getBandCutDb (std::size_t band) const noexcept
        {
            return band < numBands ? cutDbSmooth[band] : 0.0f;
        }

        void processBlock (float* left, float* right, int numSamples,
                           const float* scLeft, const float* scRight,
                           const Settings& s) noexcept
        {
            if (left == nullptr || numSamples <= 0)
                return;

            const float amount = std::clamp (s.amount01, 0.0f, 1.0f);
            const float mix = std::clamp (s.mix01, 0.0f, 1.0f);
            if (scLeft == nullptr || amount <= 1.0e-5f || mix <= 1.0e-5f)
            {
                sidechainActive = false;
                return;
            }
            sidechainActive = true;

            if (std::abs (s.attackMs - cachedAttackMs) > 1.0e-2f
                || std::abs (s.releaseMs - cachedReleaseMs) > 1.0e-2f)
            {
                cachedAttackMs = std::clamp (s.attackMs, 0.5f, 250.0f);
                cachedReleaseMs = std::clamp (s.releaseMs, 5.0f, 1000.0f);
                attackAlpha = 1.0 - std::exp (-1.0 / (sampleRate * static_cast<double> (cachedAttackMs) * 0.001));
                releaseAlpha = 1.0 - std::exp (-1.0 / (sampleRate * static_cast<double> (cachedReleaseMs) * 0.001));
                hopSmoothAlpha = 1.0f - std::exp (-16.0f / (static_cast<float> (sampleRate) * 0.008f));
            }

            const float maxCut = std::clamp (s.maxCutDb, 0.0f, 24.0f);
            const float sensDb = std::clamp (s.sensitivityDb, -60.0f, 0.0f);
            const bool stereo = (right != nullptr);

            for (int i = 0; i < numSamples; ++i)
            {
                const double dryL = std::isfinite (left[i]) ? static_cast<double> (left[i]) : 0.0;
                const double dryR = stereo ? (std::isfinite (right[i]) ? static_cast<double> (right[i]) : 0.0) : dryL;
                const double sL = std::isfinite (scLeft[i]) ? static_cast<double> (scLeft[i]) : 0.0;
                const double sR = (scRight != nullptr && std::isfinite (scRight[i])) ? static_cast<double> (scRight[i]) : sL;

                for (std::size_t b = 0; b < numBands; ++b)
                {
                    if (bandFreqs[b] < static_cast<double> (s.lowFreqHz)
                        || bandFreqs[b] > static_cast<double> (s.highFreqHz))
                        continue;

                    const double bpL = detStates[0][b].process (sL, detCoeffs[b]);
                    const double bpR = detStates[1][b].process (sR, detCoeffs[b]);
                    const double pk = std::max (std::abs (bpL), std::abs (bpR));
                    const double a = pk > detEnv[b] ? attackAlpha : releaseAlpha;
                    detEnv[b] += a * (pk - detEnv[b]);
                    if (! std::isfinite (detEnv[b]) || detEnv[b] < 1.0e-20)
                        detEnv[b] = 0.0;
                }

                if (++hopCounter >= 16)
                {
                    hopCounter = 0;
                    for (std::size_t b = 0; b < numBands; ++b)
                    {
                        float targetCut = 0.0f;
                        if (bandFreqs[b] >= static_cast<double> (s.lowFreqHz)
                            && bandFreqs[b] <= static_cast<double> (s.highFreqHz))
                        {
                            const float envDb = j37math::fastGainToDb (
                                static_cast<float> (std::max (detEnv[b], 1.0e-6)), -100.0f);
                            const float over = std::clamp (envDb - sensDb, 0.0f, 24.0f);
                            targetCut = -std::min (maxCut, (over / 18.0f) * maxCut * amount);
                        }
                        cutDbSmooth[b] += (targetCut - cutDbSmooth[b]) * hopSmoothAlpha;
                        const double linA = static_cast<double> (j37math::fastDbToGain (0.5f * cutDbSmooth[b]));
                        cutCoeffs[b].setBell (bandG[b], 1.4, linA);
                    }
                }

                double wetL = dryL;
                double wetR = dryR;
                for (std::size_t b = 0; b < numBands; ++b)
                {
                    if (cutDbSmooth[b] >= -0.02f)
                        continue;
                    wetL = audioStates[0][b].process (wetL, cutCoeffs[b]);
                    if (stereo)
                        wetR = audioStates[1][b].process (wetR, cutCoeffs[b]);
                }

                const double outL = s.deltaListen ? (dryL - wetL) * static_cast<double> (mix)
                                                  : dryL + (wetL - dryL) * static_cast<double> (mix);
                left[i] = static_cast<float> (std::isfinite (outL) ? outL : dryL);
                if (stereo)
                {
                    const double outR = s.deltaListen ? (dryR - wetR) * static_cast<double> (mix)
                                                      : dryR + (wetR - dryR) * static_cast<double> (mix);
                    right[i] = static_cast<float> (std::isfinite (outR) ? outR : dryR);
                }
            }
        }

    private:
        struct SvfCoeffs
        {
            double k = 1.0;
            double a1 = 1.0;
            double a2 = 0.0;
            double a3 = 0.0;
            double m0 = 1.0;
            double m1 = 0.0;
            double m2 = 0.0;

            void setBandpass (double g, double q) noexcept
            {
                k = 1.0 / std::max (0.1, q);
                a1 = 1.0 / (1.0 + g * (g + k));
                a2 = g * a1;
                a3 = g * a2;
                m0 = 0.0;
                m1 = k; // Unity peak gain (0 dB) at center frequency
                m2 = 0.0;
            }

            void setBell (double g, double q, double A) noexcept
            {
                const double safeA = std::max (0.05, A);
                k = 1.0 / (std::max (0.1, q) * safeA);
                a1 = 1.0 / (1.0 + g * (g + k));
                a2 = g * a1;
                a3 = g * a2;
                m0 = 1.0;
                m1 = k * (safeA * safeA - 1.0);
                m2 = 0.0;
            }
        };

        struct SvfState
        {
            double s1 = 0.0;
            double s2 = 0.0;

            void reset() noexcept { s1 = 0.0; s2 = 0.0; }

            double process (double x, const SvfCoeffs& c) noexcept
            {
                const double v3 = x - s2;
                const double v1 = c.a1 * s1 + c.a2 * v3;
                const double v2 = s2 + c.a2 * s1 + c.a3 * v3;
                s1 = 2.0 * v1 - s1;
                s2 = 2.0 * v2 - s2;
                if (! std::isfinite (s1) || std::abs (s1) < 1.0e-24) s1 = 0.0;
                if (! std::isfinite (s2) || std::abs (s2) < 1.0e-24) s2 = 0.0;
                return c.m0 * x + c.m1 * v1 + c.m2 * v2;
            }
        };

        double sampleRate = 48000.0;
        double attackAlpha = 0.004;
        double releaseAlpha = 0.0002;
        float hopSmoothAlpha = 0.04f;
        float cachedAttackMs = -1.0f;
        float cachedReleaseMs = -1.0f;
        int hopCounter = 0;
        bool sidechainActive = false;

        std::array<double, numBands> bandFreqs {};
        std::array<double, numBands> bandG {};
        std::array<SvfCoeffs, numBands> detCoeffs {};
        std::array<SvfCoeffs, numBands> cutCoeffs {};
        std::array<std::array<SvfState, numBands>, 2> detStates {};
        std::array<std::array<SvfState, numBands>, 2> audioStates {};
        std::array<double, numBands> detEnv {};
        std::array<float, numBands> cutDbSmooth {};
    };
} // namespace j37dsp
